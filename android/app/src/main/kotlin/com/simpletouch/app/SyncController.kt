package com.simpletouch.app

import android.content.Context
import android.net.Uri
import android.os.Handler
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import com.simpletouch.protocol.ProtocolConsts
import com.simpletouch.protocol.StMessage
import com.simpletouch.storage.SyncConflictEntity
import com.simpletouch.storage.SyncDatabase
import com.simpletouch.storage.SyncEntryEntity
import com.simpletouch.storage.SyncProfileEntity
import com.simpletouch.storage.SyncRunEntity
import com.simpletouch.sync.SyncBaselineEntry
import com.simpletouch.sync.SyncConflictWinner
import com.simpletouch.sync.SyncInventoryEntry
import com.simpletouch.sync.SyncOperation
import com.simpletouch.sync.SyncPlan
import com.simpletouch.sync.SyncPlanner
import com.simpletouch.sync.SyncPlanOptions
import com.simpletouch.sync.syncPathKey
import com.simpletouch.transport.LinkKind
import java.io.InputStream
import java.io.OutputStream
import java.security.MessageDigest
import java.util.concurrent.Executors
import java.util.concurrent.atomic.AtomicBoolean
import kotlinx.coroutines.runBlocking

/**
 * 文件夹自动同步控制器（0.41.0，协议 v2.1 SYNC_*）。
 *
 * - 手机是唯一计划方：PC manifest + 本地 SAF 全量 SHA 扫描 + Room baseline → SyncPlanner
 * - 一个进程同时只允许一个 sync session；多 profile 排队
 * - 帧入口在链路读线程；SAF/Room/发送都在单线程 sync worker
 * - 自动触发：HELLO/SYNC_CHANGED；手动「立即同步」忽略防抖但遵守链路允许
 */
class SyncController(
    context: Context,
    private val mainHandler: Handler,
    private val log: (String) -> Unit,
    private val send: (StMessage) -> Boolean,
    /** 当前链路类型；null=未连接。 */
    private val linkKind: () -> LinkKind?,
) {
    companion object {
        private const val BEGIN_TIMEOUT_MS = 10_000L
        private const val MANIFEST_TIMEOUT_MS = 30_000L
        private const val TRANSFER_TIMEOUT_MS = 120_000L
        private const val DEBOUNCE_MS = 3_000L

        /** 兜底轮询间隔：SYNC_CHANGED 丢失/手机侧自身变化时定期对账（方案 §PC watcher）。 */
        private const val POLL_INTERVAL_MS = 10 * 60_000L
        const val RESULT_OK = 0
        const val RESULT_CANCELLED = 1
        const val RESULT_ERROR = 2
        const val RESULT_WAITING_CONFIRM = 3
    }

    data class SyncProfileUi(
        val id: String,
        val rootId: String,
        val rootName: String,
        val treeUri: String,
        val lanAuto: Boolean,
        val btSync: Boolean,
        val deleteGuard: Boolean,
        val deleteThreshold: Int,
        val keepConflictCopy: Boolean,
        val lastSyncAt: Long,
        val lastResult: Int,
        val lastError: String,
    )

    data class SyncStatusUi(
        val profileId: String,
        val phase: String,
        val message: String,
        val done: Int = 0,
        val total: Int = 0,
        val deleteCount: Int = 0,
        val waitingConfirm: Boolean = false,
    )

    data class SyncConflictUi(
        val id: Long,
        val profileId: String,
        val path: String,
        val kind: Int,
        val winner: Int,
        val detail: String,
        val copyPath: String,
        val at: Long,
    )

    val profiles = mutableStateOf<List<SyncProfileUi>>(emptyList())
    val status = mutableStateOf<SyncStatusUi?>(null)
    val conflicts = mutableStateOf<List<SyncConflictUi>>(emptyList())

    private val appContext = context.applicationContext
    private val database = SyncDatabase.create(appContext)
    private val dao = database.syncDao()
    private val worker = Executors.newSingleThreadExecutor { Thread(it, "simpletouch-sync") }
    private val running = AtomicBoolean(false)
    private val cancelled = AtomicBoolean(false)

    /** 停滞看门狗：单线程调度器，按阶段阈值检查 lastProgressAt（不占用 sync worker）。 */
    private val watchdog = Executors.newSingleThreadScheduledExecutor { Thread(it, "simpletouch-sync-wd") }
    @Volatile
    private var lastProgressAt = System.currentTimeMillis()

    private var currentSessionId = 0
    private var currentProfileId: String? = null
    private var currentRootId: String? = null
    private var currentTreeUri: Uri? = null
    private var currentPhase = "IDLE"
    private var currentMessage = ""
    private var currentDone = 0
    private var currentTotal = 0

    private val pollRunnable = object : Runnable {
        override fun run() {
            val kind = linkKind() ?: return
            for (profile in profiles.value) {
                if (!autoAllowed(profile, kind)) continue
                startSync(profile.id, "auto-poll", debounce = true)
                return
            }
        }
    }

    /** onConnected 时 profile 尚未加载 → 加载完成后补触发一次自动同步。 */
    private var pendingAutoSync: LinkKind? = null

    private val manifestPages = mutableListOf<StMessage.SyncManifest>()
    private var manifestSessionId = 0
    private val pendingHashes = linkedSetOf<String>()
    private val pcHashes = linkedMapOf<String, String>()
    private val pendingHashRequests = mutableMapOf<Int, Long>() // reqId -> sentAt
    private var hashReqId = 1
    private var waitingHashes = false

    /** 本次会话失败操作数：>0 时收尾不写 baseline（避免"下载失败仍记为已同步"→下轮误删）。 */
    private var failedOps = 0

    private var pendingPlan: SyncPlan? = null
    private var pendingDeleteCount = 0
    private var currentPlan: SyncPlan? = null

    private var pullState: PullState? = null
    private var pushState: PushState? = null
    private var transferQueue = ArrayDeque<SyncOperation>()

    private data class PullState(
        val xferId: Int,
        val path: String,
        val expectedSize: Long,
        val expectedSha: String,
        var output: OutputStream? = null,
        var tempDoc: androidx.documentfile.provider.DocumentFile? = null,
        var written: Long = 0,
        val startedAt: Long = System.currentTimeMillis(),
    )

    private data class PushState(
        val xferId: Int,
        val path: String,
        val size: Long,
        val mtimeMs: Long,
        val shaHex: String,
        var input: InputStream? = null,
        var sent: Long = 0,
        val startedAt: Long = System.currentTimeMillis(),
    )

    init {
        refreshProfiles()
        watchdog.scheduleWithFixedDelay({ checkStall() }, 2, 2, java.util.concurrent.TimeUnit.SECONDS)
    }

    /** 当前阶段允许的最长无进展时间（方案 §216：PC 30s 无帧 / 手机 60s 无 manifest·传输完成）。 */
    private fun stallTimeoutMs(): Long = when (currentPhase) {
        "BEGIN" -> BEGIN_TIMEOUT_MS
        "MANIFEST" -> MANIFEST_TIMEOUT_MS
        else -> TRANSFER_TIMEOUT_MS
    }

    private fun checkStall() {
        if (!running.get()) return
        // 等待用户确认删除是"有意暂停"，不能按停滞处理（否则确认时会话已被回收）
        if (currentPhase == "WAITING_CONFIRM") return
        val idle = System.currentTimeMillis() - lastProgressAt
        if (idle < stallTimeoutMs()) return
        val phase = currentPhase
        worker.execute {
            if (!running.get() || currentPhase != phase) return@execute
            log("SYNC 停滞超时（phase=$phase, ${idle}ms 无进展）")
            runCatching { send(StMessage.SyncCancel(currentSessionId)) }
            finishRun(RESULT_ERROR, "同步停滞超时")
            clearRuntime()
        }
    }

    fun refreshProfiles() {
        val list = runCatching {
            runBlockingWorker {
                dao.profiles().map { it.toUi() }
            }
        }.getOrDefault(emptyList())
        mainHandler.post { profiles.value = list }
        val pending = pendingAutoSync
        if (pending != null && list.isNotEmpty() && !running.get()) {
            pendingAutoSync = null
            val candidate = list.firstOrNull {
                autoAllowed(it, pending) && System.currentTimeMillis() - it.lastSyncAt >= 5000
            }
            if (candidate != null) startSync(candidate.id, "auto-connect", debounce = true)
        }
    }

    fun refreshConflicts(profileId: String) {
        val list = runCatching {
            runBlockingWorker {
                dao.conflicts(profileId).map { it.toUi() }
            }
        }.getOrDefault(emptyList())
        mainHandler.post { conflicts.value = list }
    }

    fun addProfile(
        rootId: String,
        rootName: String,
        treeUri: Uri,
        lanAuto: Boolean = true,
        btSync: Boolean = false,
        deleteGuard: Boolean = false,
        deleteThreshold: Int = 1000,
        keepConflictCopy: Boolean = false,
    ): Boolean {
        val id = java.util.UUID.randomUUID().toString().replace("-", "")
        val ok = runCatching {
            runBlockingWorker {
                if (dao.profileForRoot(rootId) != null) return@runBlockingWorker false
                dao.upsertProfile(
                    SyncProfileEntity(
                        id = id,
                        rootId = rootId,
                        rootName = rootName,
                        treeUri = treeUri.toString(),
                        lanAuto = lanAuto,
                        btSync = btSync,
                        deleteGuard = deleteGuard,
                        deleteThreshold = deleteThreshold,
                        keepConflictCopy = keepConflictCopy,
                        createdAt = System.currentTimeMillis(),
                    ),
                )
                true
            }
        }.getOrDefault(false)
        refreshProfiles()
        return ok
    }

    fun updateProfile(profile: SyncProfileUi) {
        runBlockingWorker {
            val existing = dao.profile(profile.id) ?: return@runBlockingWorker
            dao.upsertProfile(
                existing.copy(
                    lanAuto = profile.lanAuto,
                    btSync = profile.btSync,
                    deleteGuard = profile.deleteGuard,
                    deleteThreshold = profile.deleteThreshold,
                    keepConflictCopy = profile.keepConflictCopy,
                ),
            )
        }
        refreshProfiles()
    }

    fun removeProfile(profileId: String) {
        runBlockingWorker {
            dao.deleteProfile(profileId)
            dao.deleteAllEntries(profileId)
            dao.deleteConflicts(profileId)
        }
        refreshProfiles()
    }

    fun clearConflicts(profileId: String) {
        runBlockingWorker { dao.deleteConflicts(profileId) }
        refreshConflicts(profileId)
    }

    fun syncNow(profileId: String, reason: String = "manual") {
        startSync(profileId, reason, debounce = false)
    }

    fun onConnected(kind: LinkKind) {
        schedulePoll()
        if (tryAutoSync(kind)) return
        // 连接可能早于 Room profile 加载完成：记下待触发，loadProfiles 后补一次。
        pendingAutoSync = kind
        refreshProfiles()
    }

    private fun tryAutoSync(kind: LinkKind): Boolean {
        for (profile in profiles.value) {
            if (!autoAllowed(profile, kind)) continue
            if (System.currentTimeMillis() - profile.lastSyncAt < 5000) continue
            startSync(profile.id, "auto-connect", debounce = true)
            return true
        }
        return false
    }

    fun onSyncChanged(rootId: String, kind: LinkKind?) {
        val profile = profiles.value.firstOrNull { it.rootId == rootId } ?: return
        if (!autoAllowed(profile, kind ?: linkKind())) return
        schedulePoll()
        startSync(profile.id, "pc-changed", debounce = true)
    }

    fun onDisconnected() {
        mainHandler.removeCallbacks(pollRunnable)
        mainHandler.post { status.value = null }
        worker.execute {
            cancelled.set(true)
            clearRuntime()
        }
    }

    /** 10min 兜底轮询：连接期间自循环，断开时移除。 */
    private fun schedulePoll() {
        mainHandler.removeCallbacks(pollRunnable)
        mainHandler.postDelayed(pollRunnable, POLL_INTERVAL_MS)
    }

    fun confirmDeletes() {
        worker.execute {
            val plan = pendingPlan
            if (plan != null) {
                pendingPlan = null
                executePlan(plan)
            }
        }
    }

    fun skipDeletes() {
        worker.execute {
            val plan = pendingPlan
            pendingPlan = null
            if (plan != null) {
                val filtered = plan.copy(
                    operations = plan.operations.filterNot {
                        it is SyncOperation.DeletePc || it is SyncOperation.DeletePhone
                    },
                    // 跳过的删除不能清基线：否则下一轮把"保留的文件"当成新增再上传
                    // （0.41.0 真机 E2E 修复：跳过删除后 121 项被反向上传）
                    baselineDeletes = emptyList(),
                )
                executePlan(filtered)
            }
        }
    }

    fun cancel() {
        cancelled.set(true)
        worker.execute {
            val sessionId = currentSessionId
            if (sessionId != 0) send(StMessage.SyncCancel(sessionId))
            clearRuntime()
            finishRun(RESULT_CANCELLED, "用户取消")
        }
    }

    // ---------- 帧入口（链路读线程） ----------

    fun handleFrame(message: StMessage) {
        when (message) {
            is StMessage.SyncManifest -> worker.execute {
                lastProgressAt = System.currentTimeMillis()
                if (message.sessionId != manifestSessionId) {
                    manifestPages.clear()
                    manifestSessionId = message.sessionId
                }
                manifestPages.add(message)
                if (message.fin) {
                    val pages = manifestPages.toList()
                    manifestPages.clear()
                    onManifestComplete(pages)
                }
            }
            is StMessage.SyncHash -> worker.execute { onHashResponse(message) }
            is StMessage.SyncPullBegin -> worker.execute { onPullBegin(message) }
            is StMessage.SyncFileData -> worker.execute { onFileData(message) }
            is StMessage.SyncFileAccept -> worker.execute { onFileAccept(message) }
            is StMessage.SyncFileResult -> worker.execute { onFileResult(message) }
            is StMessage.SyncOpResult -> worker.execute { onOpResult(message) }
            is StMessage.SyncBeginAck -> worker.execute { onBeginAck(message) }
            is StMessage.SyncChanged -> {
                val kind = linkKind()
                worker.execute { onSyncChangedInternal(message, kind) }
            }
            is StMessage.SyncEnd -> worker.execute { onSyncEnd(message) }
            is StMessage.SyncCancel -> worker.execute { onSyncCancelled() }
            else -> Unit
        }
    }

    // ---------- 会话/规划 ----------

    private fun autoAllowed(profile: SyncProfileUi, kind: LinkKind?): Boolean = when (kind) {
        LinkKind.LAN -> profile.lanAuto
        LinkKind.BLUETOOTH -> profile.btSync
        null -> false
    }

    private fun manualAllowed(profile: SyncProfileUi, kind: LinkKind?): Boolean = when (kind) {
        LinkKind.LAN -> true
        LinkKind.BLUETOOTH -> profile.btSync
        null -> false
    }

    private fun startSync(profileId: String, reason: String, debounce: Boolean) {
        if (!running.compareAndSet(false, true)) {
            log("SYNC 已有会话进行中，忽略 $reason")
            return
        }
        cancelled.set(false)
        worker.execute {
            val profile = runCatching { runBlockingWorker { dao.profile(profileId) } }.getOrNull()
            if (profile == null) {
                running.set(false)
                return@execute
            }
            val kind = linkKind()
            if (!manualAllowed(profile.toUi(), kind)) {
                running.set(false)
                log("SYNC 链路不允许: ${kind?.name ?: "未连接"}")
                return@execute
            }
            if (debounce) Thread.sleep(DEBOUNCE_MS)
            if (cancelled.get()) {
                running.set(false)
                return@execute
            }
            beginProfile(profile, reason)
        }
    }

    private fun beginProfile(profile: SyncProfileEntity, reason: String) {
        val treeUri = Uri.parse(profile.treeUri)
        val store = SyncTreeStore(appContext, treeUri)
        if (!store.isAvailable()) {
            running.set(false)
            log("SYNC 目标目录不可用或授权丢失: ${profile.rootName}")
            finishProfile(profile.id, RESULT_ERROR, "目标目录不可用")
            return
        }
        currentSessionId = (System.currentTimeMillis() and 0x7FFFFFFF).toInt()
        currentProfileId = profile.id
        currentRootId = profile.rootId
        currentTreeUri = treeUri
        currentPhase = "BEGIN"
        currentMessage = reason
        currentDone = 0
        currentTotal = 0
        pendingPlan = null
        pendingDeleteCount = 0
        failedOps = 0
        pcHashes.clear()
        pendingHashes.clear()
        pendingHashRequests.clear()
        waitingHashes = false
        manifestPages.clear()
        manifestSessionId = 0
        updateStatus(profile.id, "BEGIN", "等待 PC 清单", reason)
        val sessionId = currentSessionId
        runBlockingWorker { dao.insertRun(SyncRunEntity(profileId = profile.id, startedAt = System.currentTimeMillis())) }
        val ok = send(
            StMessage.SyncBegin(sessionId, profile.rootId, 0),
        )
        if (!ok) {
            running.set(false)
            finishProfile(profile.id, RESULT_ERROR, "SYNC_BEGIN 发送失败")
            return
        }
        lastProgressAt = System.currentTimeMillis()
    }

    private fun onBeginAck(message: StMessage.SyncBeginAck) {
        lastProgressAt = System.currentTimeMillis()
        if (message.sessionId != currentSessionId) return
        when (message.result) {
            ProtocolConsts.Sync.BeginResult.OK -> {
                currentPhase = "MANIFEST"
                updateStatus(currentProfileId ?: return, "MANIFEST", "接收 PC 清单", "")
                manifestSessionId = message.sessionId
            }
            ProtocolConsts.Sync.BeginResult.BUSY -> {
                log("SYNC PC 会话忙，稍后重试")
                finishRun(RESULT_ERROR, "PC 会话忙")
                running.set(false)
            }
            ProtocolConsts.Sync.BeginResult.DENIED -> {
                log("SYNC PC 未开放该目录写入")
                finishRun(RESULT_ERROR, "PC 未开放写入")
                running.set(false)
            }
            else -> {
                log("SYNC BEGIN_ACK result=${message.result}")
                finishRun(RESULT_ERROR, "PC 拒绝同步")
                running.set(false)
            }
        }
    }

    private fun onManifestComplete(pages: List<StMessage.SyncManifest>) {
        lastProgressAt = System.currentTimeMillis()
        if (pages.isEmpty() || currentPhase != "MANIFEST") return
        currentPhase = "PLANNING"
        updateStatus(currentProfileId ?: return, "PLANNING", "本地校验/规划", "")
        val pcEntries = pages.flatMap { page ->
            page.entries.map {
                SyncInventoryEntry(it.path, it.isDir, it.size, it.mtimeMs, null)
            }
        }
        if (pages.last().truncated || pages.last().caseCollision) {
            log("SYNC PC 目录超限/大小写冲突，中止本次同步")
            finishRun(RESULT_ERROR, "PC 目录超限")
            send(StMessage.SyncEnd(currentSessionId, ProtocolConsts.Sync.EndResult.ABORTED, 0, 0, 0, 0, 0))
            running.set(false)
            return
        }
        val profileId = currentProfileId ?: return
        val profileEntity = runCatching { runBlockingWorker { dao.profile(profileId) } }.getOrNull() ?: return
        val store = SyncTreeStore(appContext, Uri.parse(profileEntity.treeUri))
        val scan = store.scan()
        if (scan.truncated) {
            finishRun(RESULT_ERROR, "手机目录超限")
            running.set(false)
            return
        }
        val baseline = runBlockingWorker { dao.entries(profileId) }.map { it.toBaseline() }
        val plan = SyncPlanner.plan(
            pc = pcEntries,
            phone = scan.entries,
            baseline = baseline,
            pcShas = pcHashes,
            options = SyncPlanOptions(phoneMtimeReliable = true),
        )
        lastPcEntries = pcEntries
        if (plan.pendingPcHashPaths.isNotEmpty()) {
            pendingHashes.clear()
            pendingHashes.addAll(plan.pendingPcHashPaths)
            requestHashes()
            return
        }
        startExecution(profileEntity, plan, scan)
    }

    private fun requestHashes() {
        waitingHashes = true
        currentPhase = "HASH"
        updateStatus(currentProfileId ?: return, "HASH", "请求 PC 内容指纹", "${pendingHashes.size} 项")
        val sessionId = currentSessionId
        val paths = pendingHashes.toList()
        val batch = mutableListOf<String>()
        // 分批上限按「PC 响应帧」估算：响应每条 = pathLen(2) + path + sha256(32)，
        // 请求按请求尺寸分批会让响应超出单帧上限，PC 编码失败且静默不回（0.41.0 E2E 修复）。
        val headerBytes = 8
        val perItemExtra = 2 + ProtocolConsts.Sync.SHA256_BYTES
        var batchBytes = headerBytes
        fun flush() {
            if (batch.isEmpty()) return
            val reqId = hashReqId++
            pendingHashRequests[reqId] = System.currentTimeMillis()
            send(StMessage.SyncHashRequest(sessionId, reqId, batch.toList()))
            batch.clear()
            batchBytes = headerBytes
        }
        for (path in paths) {
            val cost = perItemExtra + path.toByteArray(Charsets.UTF_8).size
            if (batchBytes + cost > ProtocolConsts.MAX_PAYLOAD) flush()
            batch.add(path)
            batchBytes += cost
        }
        flush()
    }

    private fun onHashResponse(message: StMessage.SyncHash) {
        lastProgressAt = System.currentTimeMillis()
        if (message.sessionId != currentSessionId) return
        pendingHashRequests.remove(message.reqId)
        for (item in message.items) {
            val sha = item.sha256.joinToString("") { "%02x".format(it) }
            pcHashes[syncPathKey(item.path)] = sha
            pendingHashes.remove(item.path)
        }
        if (pendingHashes.isEmpty()) {
            waitingHashes = false
            replanWithHashes()
        }
    }

    private fun replanWithHashes() {
        val profileId = currentProfileId ?: return
        val profileEntity = runCatching { runBlockingWorker { dao.profile(profileId) } }.getOrNull() ?: return
        val store = SyncTreeStore(appContext, Uri.parse(profileEntity.treeUri))
        val scan = store.scan()
        val baseline = runBlockingWorker { dao.entries(profileId) }.map { it.toBaseline() }
        val plan = SyncPlanner.plan(
            pc = lastPcEntries ?: emptyList(),
            phone = scan.entries,
            baseline = baseline,
            pcShas = pcHashes,
            options = SyncPlanOptions(phoneMtimeReliable = true),
        )
        startExecution(profileEntity, plan, scan)
    }

    private var lastPcEntries: List<SyncInventoryEntry>? = null

    private fun startExecution(profile: SyncProfileEntity, plan: SyncPlan, scan: SyncTreeStore.ScanResult) {
        lastProgressAt = System.currentTimeMillis()
        val deleteCount = plan.operations.count {
            it is SyncOperation.DeletePc || it is SyncOperation.DeletePhone
        }
        if (profile.deleteGuard && deleteCount >= profile.deleteThreshold) {
            pendingPlan = plan
            pendingDeleteCount = deleteCount
            currentPhase = "WAITING_CONFIRM"
            updateStatus(profile.id, "WAITING_CONFIRM", "等待删除确认", "将删除 $deleteCount 项")
            mainHandler.post {
                status.value = status.value?.copy(waitingConfirm = true, deleteCount = deleteCount)
            }
            return
        }
        executePlan(plan)
    }

    private fun executePlan(plan: SyncPlan) {
        val profileId = currentProfileId ?: return
        currentPlan = plan
        recordConflicts(profileId, plan)
        currentPhase = "TRANSFERRING"
        currentTotal = plan.operations.size
        currentDone = 0
        updateStatus(profileId, "TRANSFERRING", "同步中", "0/${plan.operations.size}")
        transferQueue = ArrayDeque(
            plan.operations.sortedWith(
                compareBy(
                    { op -> when (op) {
                        is SyncOperation.MkdirPc -> 0
                        is SyncOperation.CreatePhoneDir -> 1
                        is SyncOperation.PullFile -> 2
                        is SyncOperation.PushFile -> 2
                        is SyncOperation.DeletePc -> 3
                        is SyncOperation.DeletePhone -> 3
                    } },
                    { op -> when (op) {
                        is SyncOperation.DeletePc -> -syncPathSegmentsDepth(op.path)
                        is SyncOperation.DeletePhone -> -syncPathSegmentsDepth(op.path)
                        else -> 0
                    } },
                ),
            ),
        )
        // baseline 清理先行（不影响本地文件）
        runBlockingWorker { dao.deleteEntries(profileId, plan.baselineDeletes) }
        executeNext()
    }

    private fun executeNext() {
        lastProgressAt = System.currentTimeMillis()
        val profileId = currentProfileId ?: return
        if (cancelled.get()) {
            finishRun(RESULT_CANCELLED, "用户取消")
            running.set(false)
            return
        }
        val op = transferQueue.removeFirstOrNull()
        if (op == null) {
            finalizeRun()
            return
        }
        currentDone++
        updateStatus(profileId, "TRANSFERRING", "同步中", "$currentDone/$currentTotal ${describe(op)}")
        when (op) {
            is SyncOperation.MkdirPc -> {
                send(StMessage.SyncMkdir(currentSessionId, allocReqId(), listOf(op.path)))
                executeNext()
            }
            is SyncOperation.CreatePhoneDir -> {
                val ok = currentTreeUri?.let { SyncTreeStore(appContext, it).mkdir(op.path) } ?: false
                if (!ok) {
                    failedOps++
                    log("SYNC 手机建目录失败: ${op.path}")
                }
                executeNext()
            }
            is SyncOperation.PullFile -> {
                send(
                    StMessage.SyncPullRequest(
                        currentSessionId, allocXferId(), op.path, op.expectedSize, op.expectedMtimeMs,
                    ),
                )
                pullState = PullState(0, op.path, 0, "")
            }
            is SyncOperation.PushFile -> {
                val store = currentTreeUri?.let { SyncTreeStore(appContext, it) }
                val input = store?.openInput(op.path)
                if (input == null) {
                    log("SYNC 上传读取失败: ${op.path}")
                    executeNext()
                    return
                }
                val xferId = allocXferId()
                pushState = PushState(xferId, op.path, op.size, op.mtimeMs, op.sha256, input)
                send(StMessage.SyncPushBegin(currentSessionId, xferId, op.path, op.size, op.mtimeMs, op.sha256.hexBytes(), 0))
            }
            is SyncOperation.DeletePc -> {
                send(StMessage.SyncDelete(currentSessionId, allocReqId(), listOf(op.path)))
                executeNext()
            }
            is SyncOperation.DeletePhone -> {
                val ok = currentTreeUri?.let { SyncTreeStore(appContext, it).delete(op.path) } ?: false
                if (!ok) {
                    failedOps++
                    log("SYNC 手机删除失败: ${op.path}")
                }
                executeNext()
            }
        }
    }

    private fun onPullBegin(message: StMessage.SyncPullBegin) {
        lastProgressAt = System.currentTimeMillis()
        val state = pullState ?: return
        val store = currentTreeUri?.let { SyncTreeStore(appContext, it) } ?: return
        val temp = store.createTempDocument(currentProfileId ?: return, state.path)
        if (temp == null) {
            log("SYNC 下载临时文件创建失败: ${state.path}")
            pullState = null
            executeNext()
            return
        }
        val output = store.openOutput(temp)
        if (output == null) {
            log("SYNC 下载临时文件打开失败: ${state.path}")
            pullState = null
            executeNext()
            return
        }
        pullState = state.copy(
            xferId = message.xferId,
            expectedSize = message.size,
            expectedSha = message.sha256.joinToString("") { "%02x".format(it) },
            output = output,
            tempDoc = temp,
        )
    }

    private fun onFileData(message: StMessage.SyncFileData) {
        lastProgressAt = System.currentTimeMillis()
        val pull = pullState
        if (pull != null && message.xferId == pull.xferId) {
            val output = pull.output
            if (output == null) return
            output.write(message.data)
            pull.written += message.data.size
            if (message.fin) {
                output.close()
                val store = currentTreeUri?.let { SyncTreeStore(appContext, it) }
                val ok = store?.replaceFromTemp(pull.tempDoc!!, pull.path, pull.expectedSize, pull.expectedSha) == true
                if (!ok) {
                    failedOps++
                    log("SYNC 下载落盘失败: ${pull.path}")
                }
                pullState = null
                executeNext()
            }
            return
        }
        val push = pushState ?: return
        if (message.xferId != push.xferId) return
        // PC→手机方向不会发 DATA 给上传；此处仅忽略
    }

    private fun onFileResult(message: StMessage.SyncFileResult) {
        lastProgressAt = System.currentTimeMillis()
        val push = pushState
        if (push != null && message.xferId == push.xferId) {
            if (message.result != ProtocolConsts.Sync.FileResult.OK) {
                failedOps++
                log("SYNC 上传失败 ${push.path}: ${message.detail}")
            }
            runCatching { push.input?.close() }
            pushState = null
            executeNext()
        }
    }

    private fun onFileAccept(message: StMessage.SyncFileAccept) {
        lastProgressAt = System.currentTimeMillis()
        val push = pushState ?: return
        if (message.xferId != push.xferId) return
        if (message.result != ProtocolConsts.Sync.FileAccept.OK) {
            failedOps++
            log("SYNC 上传被拒绝 ${push.path}: ${message.result}")
            runCatching { push.input?.close() }
            pushState = null
            executeNext()
            return
        }
        sendPushChunks(push)
    }

    private fun sendPushChunks(push: PushState) {
        val input = push.input ?: return
        val buffer = ByteArray(ProtocolConsts.Sync.MAX_FILE_CHUNK_BYTES)
        while (true) {
            if (cancelled.get()) {
                runCatching { input.close() }
                pushState = null
                executeNext()
                return
            }
            val read = input.read(buffer)
            val fin = read <= 0
            val data = if (read > 0) buffer.copyOf(read) else ByteArray(0)
            val sent = send(
                StMessage.SyncFileData(currentSessionId, push.xferId, push.sent, fin, data),
            )
            if (!sent) {
                runCatching { input.close() }
                pushState = null
                executeNext()
                return
            }
            push.sent += read
            if (fin) break
        }
    }

    private fun onOpResult(message: StMessage.SyncOpResult) {
        lastProgressAt = System.currentTimeMillis()
        if (message.result != ProtocolConsts.Sync.OpResult.OK) failedOps++
        if (message.result == ProtocolConsts.Sync.OpResult.CHANGED) {
            log("SYNC PC 快照校验失败，中止并重扫")
            send(StMessage.SyncEnd(currentSessionId, ProtocolConsts.Sync.EndResult.ABORTED, 0, 0, 0, 0, 0))
            finishRun(RESULT_ERROR, "PC 并发修改")
            running.set(false)
            return
        }
        if (message.result != ProtocolConsts.Sync.OpResult.OK) {
            log("SYNC PC 批量操作失败 op=${message.op} failed=${message.failed}")
        }
    }

    private fun onSyncEnd(message: StMessage.SyncEnd) {
        if (message.sessionId != currentSessionId) return
        log(
            "SYNC END added=${message.added} updated=${message.updated} deleted=${message.deleted} " +
                "conflicts=${message.conflicts} failed=${message.failed}",
        )
    }

    private fun onSyncCancelled() {
        clearRuntime()
        finishRun(RESULT_CANCELLED, "PC 取消")
        running.set(false)
    }

    private fun onSyncChangedInternal(message: StMessage.SyncChanged, kind: LinkKind?) {
        val profile = profiles.value.firstOrNull { it.rootId == message.rootId } ?: return
        if (!autoAllowed(profile, kind)) return
        if (running.get()) return
        startSync(profile.id, "pc-changed", debounce = true)
    }

    private fun finalizeRun() {
        val profileId = currentProfileId ?: return
        val plan = currentPlan
        val store = currentTreeUri?.let { SyncTreeStore(appContext, it) }
        store?.cleanupTemp(profileId)
        val failures = failedOps
        // 必须给 PC 发 SYNC_END，否则 PC 侧会话不会释放，下一轮 BEGIN 会一直 Busy。
        if (failures > 0) {
            send(
                StMessage.SyncEnd(
                    currentSessionId, ProtocolConsts.Sync.EndResult.ABORTED,
                    0L, 0L, 0L, 0L, failures.toLong(),
                ),
            )
            // 失败会话不落 baseline：保留旧基线，下一轮按"未同步"重新规划（重试而非误判删除）
            currentPlan = null
            finishProfile(profileId, RESULT_ERROR, "$failures 项操作失败")
            running.set(false)
            return
        }
        send(
            StMessage.SyncEnd(
                currentSessionId, ProtocolConsts.Sync.EndResult.DONE,
                (plan?.stats?.pulled ?: 0).toLong(),
                (plan?.stats?.pushed ?: 0).toLong(),
                ((plan?.stats?.deletedPc ?: 0) + (plan?.stats?.deletedPhone ?: 0)).toLong(),
                (plan?.stats?.conflicts ?: 0).toLong(),
                0L,
            ),
        )
        if (plan != null) {
            val now = System.currentTimeMillis()
            // 用收尾扫描回填手机侧 size/mtime/sha：拉取写入后手机 mtime 由 SAF 决定、
            // 规划时还未知；若不回填，下一轮会因 base.phoneSha 为空把"手机已修改"
            // 误判为真（PC 删除 → 反向上传，0.41.0 真机 E2E 修复）。
            val scan = store?.scan()
            val phoneByPath = scan?.entries?.associateBy { it.path }.orEmpty()
            runBlockingWorker {
                dao.upsertEntries(
                    plan.baselineUpserts.map { base ->
                        val phone = phoneByPath[base.path]
                        val merged = if (base.isDir || phone == null) {
                            base
                        } else {
                            base.copy(
                                phoneSize = phone.size,
                                phoneMtimeMs = phone.mtimeMs,
                                phoneSha256 = phone.sha256 ?: base.phoneSha256,
                            )
                        }
                        merged.toEntity(profileId, now, scan?.docUris?.get(base.path).orEmpty())
                    },
                )
                dao.trimConflicts(profileId)
            }
        }
        currentPlan = null
        finishProfile(profileId, RESULT_OK, "")
        running.set(false)
    }

    private fun recordConflicts(profileId: String, plan: SyncPlan) {
        if (plan.conflicts.isEmpty()) return
        val keepCopy = runBlockingWorker { dao.profile(profileId) }?.keepConflictCopy == true
        val store = currentTreeUri?.let { SyncTreeStore(appContext, it) }
        val now = System.currentTimeMillis()
        runBlockingWorker {
            for (conflict in plan.conflicts) {
                var copyPath = ""
                // PC 胜 → 保留手机（败方）的旧内容副本，文件名前缀用败方标识
                if (keepCopy && store != null && conflict.winner == SyncConflictWinner.PC) {
                    copyPath = store.copyToConflict(conflict.path, "phone", now) ?: ""
                }
                dao.insertConflict(
                    SyncConflictEntity(
                        profileId = profileId,
                        path = conflict.path,
                        kind = conflict.kind.ordinal,
                        winner = conflict.winner.ordinal,
                        detail = conflict.detail,
                        copyPath = copyPath,
                        at = now,
                    ),
                )
            }
            dao.trimConflicts(profileId)
        }
    }

    private fun SyncBaselineEntry.toEntity(
        profileId: String,
        now: Long,
        docUri: String,
    ) = SyncEntryEntity(
        profileId = profileId,
        path = path,
        isDir = isDir,
        pcSize = pcSize,
        pcMtimeMs = pcMtimeMs,
        pcSha256 = pcSha256.orEmpty(),
        phoneSize = phoneSize,
        phoneMtimeMs = phoneMtimeMs,
        phoneSha256 = phoneSha256.orEmpty(),
        docUri = docUri,
        updatedAt = now,
    )

    private fun finishProfile(profileId: String, result: Int, error: String) {
        finishRun(result, error)
    }

    private fun finishRun(result: Int, error: String) {
        val profileId = currentProfileId ?: return
        val now = System.currentTimeMillis()
        runCatching {
            runBlockingWorker {
                dao.updateLastRun(profileId, now, result, error)
                val runs = dao.runs(profileId, 1)
                if (runs.isNotEmpty()) {
                    dao.finishRun(runs.first().id, now, result, currentDone, 0, 0, 0, 0, error)
                }
                dao.trimRuns(profileId)
            }
        }
        mainHandler.post {
            updateStatus(profileId, if (result == RESULT_OK) "DONE" else "FAILED", if (result == RESULT_OK) "已完成" else "失败", error)
            refreshProfiles()
        }
    }

    private fun clearRuntime() {
        pullState?.output?.close()
        pushState?.input?.close()
        pullState = null
        pushState = null
        transferQueue.clear()
        manifestPages.clear()
        pendingPlan = null
        currentSessionId = 0
        currentProfileId = null
        currentRootId = null
        currentTreeUri = null
        currentPhase = "IDLE"
        running.set(false)
    }

    /**
     * 状态出口：[phase] 是状态机 token（BEGIN/MANIFEST/…，供超时与守卫比较），
     * [display] 是给用户看的 headline；早期实现把中文文案塞进 phase，导致
     * onManifestComplete 的 "MANIFEST" 判断永远不成立（0.41.0 真机 E2E 修复）。
     */
    private fun updateStatus(
        profileId: String,
        phase: String,
        display: String,
        message: String,
    ) {
        currentPhase = phase
        currentMessage = message
        val ui = SyncStatusUi(
            profileId = profileId,
            phase = display,
            message = message,
            done = currentDone,
            total = currentTotal,
            deleteCount = pendingDeleteCount,
            waitingConfirm = phase == "WAITING_CONFIRM",
        )
        mainHandler.post { status.value = ui }
    }

    private fun describe(op: SyncOperation): String = when (op) {
        is SyncOperation.PullFile -> "↓ ${op.path}"
        is SyncOperation.PushFile -> "↑ ${op.path}"
        is SyncOperation.MkdirPc -> "PC 建目录 ${op.path}"
        is SyncOperation.CreatePhoneDir -> "建目录 ${op.path}"
        is SyncOperation.DeletePc -> "删除 PC ${op.path}"
        is SyncOperation.DeletePhone -> "删除 ${op.path}"
    }

    private fun allocXferId(): Int {
        val id = nextXferId
        nextXferId = if (nextXferId >= 0xFFFFFFFE) 1 else nextXferId + 1
        return id
    }

    private var nextXferId = 1

    private fun allocReqId(): Int {
        val id = hashReqId
        hashReqId = if (hashReqId >= 0xFFFF) 1 else hashReqId + 1
        return id
    }

    private fun syncPathSegmentsDepth(path: String): Int = path.split('/').size

    private fun String.hexBytes(): ByteArray =
        chunked(2).map { it.toInt(16).toByte() }.toByteArray()

    private inline fun <T> runBlockingWorker(crossinline block: suspend () -> T): T = runBlocking { block() }

    private fun SyncProfileEntity.toUi() = SyncProfileUi(
        id = id,
        rootId = rootId,
        rootName = rootName,
        treeUri = treeUri,
        lanAuto = lanAuto,
        btSync = btSync,
        deleteGuard = deleteGuard,
        deleteThreshold = deleteThreshold,
        keepConflictCopy = keepConflictCopy,
        lastSyncAt = lastSyncAt,
        lastResult = lastResult,
        lastError = lastError,
    )

    private fun SyncEntryEntity.toBaseline() = SyncBaselineEntry(
        path = path,
        isDir = isDir,
        pcSize = pcSize,
        pcMtimeMs = pcMtimeMs,
        pcSha256 = pcSha256.ifEmpty { null },
        phoneSize = phoneSize,
        phoneMtimeMs = phoneMtimeMs,
        phoneSha256 = phoneSha256.ifEmpty { null },
    )

    private fun SyncConflictEntity.toUi() = SyncConflictUi(
        id = id,
        profileId = profileId,
        path = path,
        kind = kind,
        winner = winner,
        detail = detail,
        copyPath = copyPath,
        at = at,
    )
}

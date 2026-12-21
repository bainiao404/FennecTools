package com.fennectools.core.sync

import android.content.Context
import android.net.Uri
import android.os.Handler
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import com.fennectools.core.protocol.ProtocolConsts
import com.fennectools.core.protocol.FtMessage
import com.fennectools.core.sync.SyncBaselineMerger
import com.fennectools.core.sync.SyncConflictRecord
import com.fennectools.core.sync.SyncConflictWinner
import com.fennectools.core.sync.SyncHashBatcher
import com.fennectools.core.sync.SyncInventoryEntry
import com.fennectools.core.sync.SyncBeginOutcome
import com.fennectools.core.sync.SyncBeginResult
import com.fennectools.core.sync.SyncEngine
import com.fennectools.core.sync.SyncHashItem
import com.fennectools.core.sync.SyncHashOutcome
import com.fennectools.core.sync.SyncManifestOutcome
import com.fennectools.core.sync.SyncManifestPage
import com.fennectools.core.sync.SyncOperation
import com.fennectools.core.sync.SyncPhase
import com.fennectools.core.sync.SyncPlan
import com.fennectools.core.sync.SyncPlanDecision
import com.fennectools.core.sync.SyncPlanOptions
import com.fennectools.core.sync.SyncProfile
import com.fennectools.core.sync.SyncRepository
import com.fennectools.core.sync.SyncTransferQueue
import com.fennectools.core.sync.SyncTransferTracker
import com.fennectools.core.transport.LinkKind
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
    private val send: (FtMessage) -> Boolean,
    /** 当前链路类型；null=未连接。 */
    private val linkKind: () -> LinkKind?,
    /** S2：持久化端口；默认 Room 实现，测试可注入 fake。 */
    private val repository: SyncRepository = RoomSyncRepository.create(context.applicationContext),
    /** S2：SAF 目标目录端口工厂；测试可注入 fake。 */
    private val treeFactory: SyncTreePortFactory = SafSyncTreePortFactory(context.applicationContext),
) {
    companion object {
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
    private var currentTree: SyncTreePort? = null
    private var currentPhase = SyncPhase.IDLE
    private var currentMessage = ""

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

    // S2：会话/清单/哈希/规划决策由纯 SyncEngine 持有（core:sync，可 JVM 测试）
    private val engine = SyncEngine()
    private var hashReqId = 1

    /** 删除确认弹层展示用（engine 决策时写入）。 */
    private var pendingDeleteCount = 0
    private var currentPlan: SyncPlan? = null

    // S2：队列/进度/失败/pull/push 状态由纯 tracker 持有；I/O 句柄作为 payload。
    private val transfer = SyncTransferTracker<PullIo, PushIo>()
    private var pendingPullPath: String? = null

    private data class PullIo(val output: OutputStream, val temp: SyncTempHandle)
    private data class PushIo(val input: InputStream)

    init {
        refreshProfiles()
        watchdog.scheduleWithFixedDelay({ checkStall() }, 2, 2, java.util.concurrent.TimeUnit.SECONDS)
    }

    private fun checkStall() {
        if (!running.get()) return
        // 等待用户确认删除是"有意暂停"，不能按停滞处理（否则确认时会话已被回收）
        if (currentPhase == SyncPhase.WAITING_CONFIRM) return
        val idle = System.currentTimeMillis() - lastProgressAt
        if (idle < currentPhase.stallTimeoutMs) return
        val phase = currentPhase
        worker.execute {
            if (!running.get() || currentPhase != phase) return@execute
            log("SYNC 停滞超时（phase=${phase.token}, ${idle}ms 无进展）")
            runCatching { send(FtMessage.SyncCancel(currentSessionId)) }
            finishRun(RESULT_ERROR, "同步停滞超时")
            clearRuntime()
        }
    }

    fun refreshProfiles() {
        val list = runCatching {
            runBlockingWorker {
                repository.profiles().map { it.toUi() }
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
                repository.conflicts(profileId).map { it.toUi(profileId) }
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
                if (repository.profileForRoot(rootId) != null) return@runBlockingWorker false
                repository.upsertProfile(
                    SyncProfile(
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
            val existing = repository.profile(profile.id) ?: return@runBlockingWorker
            repository.upsertProfile(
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
            repository.deleteProfile(profileId)
            repository.deleteAllBaseline(profileId)
            repository.deleteConflicts(profileId)
        }
        refreshProfiles()
    }

    fun clearConflicts(profileId: String) {
        runBlockingWorker { repository.deleteConflicts(profileId) }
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
            engine.confirmDeletes()?.let { plan ->
                pendingDeleteCount = 0
                executePlan(plan)
            }
        }
    }

    fun skipDeletes() {
        worker.execute {
            // 过滤删除 + 保留基线的语义在 SyncEngine.skipDeletes（含 0.41.0 E2E 修复注释）。
            engine.skipDeletes()?.let { plan ->
                pendingDeleteCount = 0
                executePlan(plan)
            }
        }
    }

    fun cancel() {
        cancelled.set(true)
        worker.execute {
            val sessionId = currentSessionId
            if (sessionId != 0) send(FtMessage.SyncCancel(sessionId))
            // 先落 run 记录再清 runtime：clearRuntime 会清空 currentProfileId，
            // 旧顺序导致取消/PC 取消时 finishRun 直接 return，运行历史与状态丢失。
            finishRun(RESULT_CANCELLED, "用户取消")
            clearRuntime()
        }
    }

    // ---------- 帧入口（链路读线程） ----------

    fun handleFrame(message: FtMessage) {
        when (message) {
            is FtMessage.SyncManifest -> worker.execute {
                lastProgressAt = System.currentTimeMillis()
                val page = SyncManifestPage(
                    sessionId = message.sessionId,
                    entries = message.entries.map {
                        SyncInventoryEntry(it.path, it.isDir, it.size, it.mtimeMs, null)
                    },
                    truncated = message.truncated,
                    caseCollision = message.caseCollision,
                    fin = message.fin,
                )
                when (val outcome = engine.onManifest(page)) {
                    SyncManifestOutcome.Ignored, SyncManifestOutcome.Pending -> Unit
                    is SyncManifestOutcome.Aborted -> {
                        log("SYNC PC 目录超限/大小写冲突，中止本次同步")
                        finishRun(RESULT_ERROR, outcome.error)
                        send(
                            FtMessage.SyncEnd(
                                currentSessionId, ProtocolConsts.Sync.EndResult.ABORTED,
                                0, 0, 0, 0, 0,
                            ),
                        )
                        running.set(false)
                    }
                    is SyncManifestOutcome.Ready -> onManifestReady(outcome.entries)
                }
            }
            is FtMessage.SyncHash -> worker.execute { onHashResponse(message) }
            is FtMessage.SyncPullBegin -> worker.execute { onPullBegin(message) }
            is FtMessage.SyncFileData -> worker.execute { onFileData(message) }
            is FtMessage.SyncFileAccept -> worker.execute { onFileAccept(message) }
            is FtMessage.SyncFileResult -> worker.execute { onFileResult(message) }
            is FtMessage.SyncOpResult -> worker.execute { onOpResult(message) }
            is FtMessage.SyncBeginAck -> worker.execute { onBeginAck(message) }
            is FtMessage.SyncChanged -> {
                val kind = linkKind()
                worker.execute { onSyncChangedInternal(message, kind) }
            }
            is FtMessage.SyncEnd -> worker.execute { onSyncEnd(message) }
            is FtMessage.SyncCancel -> worker.execute { onSyncCancelled() }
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
            val profile = runCatching { runBlockingWorker { repository.profile(profileId) } }.getOrNull()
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

    private fun beginProfile(profile: SyncProfile, reason: String) {
        val treeUri = Uri.parse(profile.treeUri)
        val store = treeFactory.create(treeUri)
        if (!store.isAvailable()) {
            running.set(false)
            log("SYNC 目标目录不可用或授权丢失: ${profile.rootName}")
            finishProfile(profile.id, RESULT_ERROR, "目标目录不可用")
            return
        }
        currentSessionId = (System.currentTimeMillis() and 0x7FFFFFFF).toInt()
        currentProfileId = profile.id
        currentRootId = profile.rootId
        currentTree = store
        engine.begin(currentSessionId)
        currentPhase = engine.phase
        currentMessage = reason
        transfer.reset()
        pendingDeleteCount = 0
        updateStatus(profile.id, SyncPhase.BEGIN, reason)
        val sessionId = currentSessionId
        runBlockingWorker { repository.startRun(profile.id, System.currentTimeMillis()) }
        val ok = send(
            FtMessage.SyncBegin(sessionId, profile.rootId, 0),
        )
        if (!ok) {
            running.set(false)
            finishProfile(profile.id, RESULT_ERROR, "SYNC_BEGIN 发送失败")
            return
        }
        lastProgressAt = System.currentTimeMillis()
    }

    private fun onBeginAck(message: FtMessage.SyncBeginAck) {
        lastProgressAt = System.currentTimeMillis()
        val result = when (message.result) {
            ProtocolConsts.Sync.BeginResult.OK -> SyncBeginResult.OK
            ProtocolConsts.Sync.BeginResult.BUSY -> SyncBeginResult.BUSY
            ProtocolConsts.Sync.BeginResult.DENIED -> SyncBeginResult.DENIED
            else -> SyncBeginResult.OTHER
        }
        val outcome = engine.onBeginAck(message.sessionId, result)
        currentPhase = engine.phase
        when (outcome) {
            SyncBeginOutcome.Ignored -> Unit
            is SyncBeginOutcome.Manifest ->
                updateStatus(currentProfileId ?: return, SyncPhase.MANIFEST, "")
            is SyncBeginOutcome.Failed -> {
                log("SYNC ${outcome.error}")
                finishRun(RESULT_ERROR, outcome.error)
                running.set(false)
            }
        }
    }

    private fun onManifestReady(pcEntries: List<SyncInventoryEntry>) {
        lastProgressAt = System.currentTimeMillis()
        currentPhase = SyncPhase.PLANNING
        updateStatus(currentProfileId ?: return, SyncPhase.PLANNING, "")
        val profileId = currentProfileId ?: return
        val profileEntity = runCatching { runBlockingWorker { repository.profile(profileId) } }.getOrNull() ?: return
        val store = currentTree ?: return
        val scan = store.scan()
        if (scan.truncated) {
            finishRun(RESULT_ERROR, "手机目录超限")
            running.set(false)
            return
        }
        val baseline = runBlockingWorker { repository.baseline(profileId) }
        val decision = engine.plan(
            phone = scan.entries,
            baseline = baseline,
            options = SyncPlanOptions(phoneMtimeReliable = true),
            deleteGuard = profileEntity.deleteGuard,
            deleteThreshold = profileEntity.deleteThreshold,
        )
        handlePlanDecision(decision)
    }

    private fun handlePlanDecision(decision: SyncPlanDecision) {
        currentPhase = engine.phase
        when (decision) {
            is SyncPlanDecision.RequestHashes -> {
                val paths = decision.plan.pendingPcHashPaths
                updateStatus(currentProfileId ?: return, SyncPhase.HASH, "${paths.size} 项")
                // 分批上限按「PC 响应帧」估算（S2 抽出 SyncHashBatcher 并有 JVM 测试）。
                val batches = SyncHashBatcher.batches(
                    paths = paths,
                    maxPayload = ProtocolConsts.MAX_PAYLOAD,
                    headerBytes = 8,
                    sha256Bytes = ProtocolConsts.Sync.SHA256_BYTES,
                )
                for (batch in batches) {
                    send(FtMessage.SyncHashRequest(currentSessionId, hashReqId++, batch))
                }
            }
            is SyncPlanDecision.AwaitDeleteConfirm -> {
                pendingDeleteCount = decision.deleteCount
                updateStatus(
                    currentProfileId ?: return,
                    SyncPhase.WAITING_CONFIRM,
                    "将删除 ${decision.deleteCount} 项",
                )
                mainHandler.post {
                    status.value = status.value?.copy(
                        waitingConfirm = true,
                        deleteCount = decision.deleteCount,
                    )
                }
            }
            is SyncPlanDecision.Execute -> {
                pendingDeleteCount = 0
                executePlan(decision.plan)
            }
        }
    }

    private fun onHashResponse(message: FtMessage.SyncHash) {
        lastProgressAt = System.currentTimeMillis()
        val items = message.items.map { item ->
            SyncHashItem(
                path = item.path,
                sha256 = item.sha256.joinToString("") { "%02x".format(it) },
            )
        }
        when (engine.onHashes(message.sessionId, items)) {
            SyncHashOutcome.Ignored, SyncHashOutcome.Pending -> Unit
            SyncHashOutcome.ReadyToReplan -> replanWithHashes()
        }
    }

    private fun replanWithHashes() {
        val profileId = currentProfileId ?: return
        val profileEntity = runCatching { runBlockingWorker { repository.profile(profileId) } }.getOrNull() ?: return
        val store = currentTree ?: return
        val scan = store.scan()
        if (scan.truncated) {
            finishRun(RESULT_ERROR, "手机目录超限")
            running.set(false)
            return
        }
        val baseline = runBlockingWorker { repository.baseline(profileId) }
        handlePlanDecision(engine.replan(scan.entries, baseline))
    }

    private fun executePlan(plan: SyncPlan) {
        val profileId = currentProfileId ?: return
        currentPlan = plan
        recordConflicts(profileId, plan)
        currentPhase = SyncPhase.TRANSFERRING
        transfer.start(plan)
        updateStatus(profileId, SyncPhase.TRANSFERRING, "0/${transfer.total}")
        // baseline 清理先行（不影响本地文件）
        runBlockingWorker { repository.deleteBaseline(profileId, plan.baselineDeletes) }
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
        val op = transfer.next()
        if (op == null) {
            finalizeRun()
            return
        }
        updateStatus(
            profileId,
            SyncPhase.TRANSFERRING,
            "${transfer.done}/${transfer.total} ${SyncTransferQueue.describe(op)}",
        )
        when (op) {
            is SyncOperation.MkdirPc -> {
                send(FtMessage.SyncMkdir(currentSessionId, allocReqId(), listOf(op.path)))
                executeNext()
            }
            is SyncOperation.CreatePhoneDir -> {
                val ok = currentTree?.mkdir(op.path) ?: false
                if (!ok) {
                    transfer.markFailed()
                    log("SYNC 手机建目录失败: ${op.path}")
                }
                executeNext()
            }
            is SyncOperation.PullFile -> {
                send(
                    FtMessage.SyncPullRequest(
                        currentSessionId, allocXferId(), op.path, op.expectedSize, op.expectedMtimeMs,
                    ),
                )
                pendingPullPath = op.path
            }
            is SyncOperation.PushFile -> {
                val store = currentTree
                val input = store?.openInput(op.path)
                if (input == null) {
                    log("SYNC 上传读取失败: ${op.path}")
                    executeNext()
                    return
                }
                val xferId = allocXferId()
                transfer.beginPush(
                    xferId, op.path, op.size, op.mtimeMs, op.sha256, PushIo(input),
                )
                send(FtMessage.SyncPushBegin(currentSessionId, xferId, op.path, op.size, op.mtimeMs, op.sha256.hexBytes(), 0))
            }
            is SyncOperation.DeletePc -> {
                send(FtMessage.SyncDelete(currentSessionId, allocReqId(), listOf(op.path)))
                executeNext()
            }
            is SyncOperation.DeletePhone -> {
                val ok = currentTree?.delete(op.path) ?: false
                if (!ok) {
                    transfer.markFailed()
                    log("SYNC 手机删除失败: ${op.path}")
                }
                executeNext()
            }
        }
    }

    private fun onPullBegin(message: FtMessage.SyncPullBegin) {
        lastProgressAt = System.currentTimeMillis()
        val path = pendingPullPath ?: return
        val store = currentTree ?: return
        val temp = store.createTemp(currentProfileId ?: return, path)
        if (temp == null) {
            log("SYNC 下载临时文件创建失败: $path")
            pendingPullPath = null
            executeNext()
            return
        }
        val output = store.openOutput(temp)
        if (output == null) {
            log("SYNC 下载临时文件打开失败: $path")
            pendingPullPath = null
            executeNext()
            return
        }
        pendingPullPath = null
        transfer.beginPull(
            xferId = message.xferId,
            path = path,
            expectedSize = message.size,
            expectedSha = message.sha256.joinToString("") { "%02x".format(it) },
            payload = PullIo(output, temp),
        )
    }

    private fun onFileData(message: FtMessage.SyncFileData) {
        lastProgressAt = System.currentTimeMillis()
        val pull = transfer.pull
        if (pull != null && message.xferId == pull.xferId) {
            pull.payload.output.write(message.data)
            transfer.addPullBytes(pull.xferId, message.data.size.toLong())
            if (message.fin) {
                pull.payload.output.close()
                val finished = transfer.finishPull(pull.xferId) ?: return
                val store = currentTree
                val ok = store?.replaceFromTemp(
                    finished.payload.temp,
                    finished.path,
                    finished.expectedSize,
                    finished.expectedSha,
                ) == true
                if (!ok) {
                    transfer.markFailed()
                    log("SYNC 下载落盘失败: ${finished.path}")
                }
                executeNext()
            }
            return
        }
        val push = transfer.push ?: return
        if (message.xferId != push.xferId) return
        // PC→手机方向不会发 DATA 给上传；此处仅忽略
    }

    private fun onFileResult(message: FtMessage.SyncFileResult) {
        lastProgressAt = System.currentTimeMillis()
        val push = transfer.push
        if (push != null && message.xferId == push.xferId) {
            if (message.result != ProtocolConsts.Sync.FileResult.OK) {
                transfer.markFailed()
                log("SYNC 上传失败 ${push.path}: ${message.detail}")
            }
            runCatching { push.payload.input.close() }
            transfer.finishPush(push.xferId)
            executeNext()
        }
    }

    private fun onFileAccept(message: FtMessage.SyncFileAccept) {
        lastProgressAt = System.currentTimeMillis()
        val push = transfer.push ?: return
        if (message.xferId != push.xferId) return
        if (message.result != ProtocolConsts.Sync.FileAccept.OK) {
            transfer.markFailed()
            log("SYNC 上传被拒绝 ${push.path}: ${message.result}")
            runCatching { push.payload.input.close() }
            transfer.finishPush(push.xferId)
            executeNext()
            return
        }
        sendPushChunks(push)
    }

    private fun sendPushChunks(push: SyncTransferTracker.PushProgress<PushIo>) {
        val input = push.payload.input
        val buffer = ByteArray(ProtocolConsts.Sync.MAX_FILE_CHUNK_BYTES)
        while (true) {
            if (cancelled.get()) {
                runCatching { input.close() }
                transfer.finishPush(push.xferId)
                executeNext()
                return
            }
            val read = input.read(buffer)
            val fin = read <= 0
            val data = if (read > 0) buffer.copyOf(read) else ByteArray(0)
            val sent = send(
                FtMessage.SyncFileData(currentSessionId, push.xferId, push.sent, fin, data),
            )
            if (!sent) {
                runCatching { input.close() }
                transfer.finishPush(push.xferId)
                executeNext()
                return
            }
            if (read > 0) transfer.addPushSent(push.xferId, read.toLong())
            if (fin) break
        }
    }

    private fun onOpResult(message: FtMessage.SyncOpResult) {
        lastProgressAt = System.currentTimeMillis()
        if (message.result != ProtocolConsts.Sync.OpResult.OK) transfer.markFailed()
        if (message.result == ProtocolConsts.Sync.OpResult.CHANGED) {
            log("SYNC PC 快照校验失败，中止并重扫")
            send(FtMessage.SyncEnd(currentSessionId, ProtocolConsts.Sync.EndResult.ABORTED, 0, 0, 0, 0, 0))
            finishRun(RESULT_ERROR, "PC 并发修改")
            running.set(false)
            return
        }
        if (message.result != ProtocolConsts.Sync.OpResult.OK) {
            log("SYNC PC 批量操作失败 op=${message.op} failed=${message.failed}")
        }
    }

    private fun onSyncEnd(message: FtMessage.SyncEnd) {
        if (message.sessionId != currentSessionId) return
        log(
            "SYNC END added=${message.added} updated=${message.updated} deleted=${message.deleted} " +
                "conflicts=${message.conflicts} failed=${message.failed}",
        )
    }

    private fun onSyncCancelled() {
        finishRun(RESULT_CANCELLED, "PC 取消")
        clearRuntime()
        running.set(false)
    }

    private fun onSyncChangedInternal(message: FtMessage.SyncChanged, kind: LinkKind?) {
        val profile = profiles.value.firstOrNull { it.rootId == message.rootId } ?: return
        if (!autoAllowed(profile, kind)) return
        if (running.get()) return
        startSync(profile.id, "pc-changed", debounce = true)
    }

    private fun finalizeRun() {
        val profileId = currentProfileId ?: return
        val plan = currentPlan
        val store = currentTree
        store?.cleanupTemp(profileId)
        val failures = transfer.failed
        // 必须给 PC 发 SYNC_END，否则 PC 侧会话不会释放，下一轮 BEGIN 会一直 Busy。
        if (failures > 0) {
            send(
                FtMessage.SyncEnd(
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
            FtMessage.SyncEnd(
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
                repository.saveBaseline(
                    profileId = profileId,
                    entries = SyncBaselineMerger.merge(plan.baselineUpserts, phoneByPath),
                    docUriByPath = scan?.docUris.orEmpty(),
                    now = now,
                )
                repository.trimConflicts(profileId)
            }
        }
        currentPlan = null
        finishProfile(profileId, RESULT_OK, "")
        running.set(false)
    }

    private fun recordConflicts(profileId: String, plan: SyncPlan) {
        if (plan.conflicts.isEmpty()) return
        val keepCopy = runBlockingWorker { repository.profile(profileId) }?.keepConflictCopy == true
        val store = currentTree
        val now = System.currentTimeMillis()
        runBlockingWorker {
            for (conflict in plan.conflicts) {
                var copyPath = ""
                // PC 胜 → 保留手机（败方）的旧内容副本，文件名前缀用败方标识
                if (keepCopy && store != null && conflict.winner == SyncConflictWinner.PC) {
                    copyPath = store.copyToConflict(conflict.path, "phone", now) ?: ""
                }
                repository.insertConflict(
                    profileId,
                    SyncConflictRecord(
                        path = conflict.path,
                        kind = conflict.kind.ordinal,
                        winner = conflict.winner.ordinal,
                        detail = conflict.detail,
                        copyPath = copyPath,
                        at = now,
                    ),
                )
            }
            repository.trimConflicts(profileId)
        }
    }

    private fun finishProfile(profileId: String, result: Int, error: String) {
        finishRun(result, error)
    }

    private fun finishRun(result: Int, error: String) {
        val profileId = currentProfileId ?: return
        val now = System.currentTimeMillis()
        runCatching {
            runBlockingWorker {
                repository.finishLatestRun(
                    profileId = profileId,
                    now = now,
                    result = result,
                    done = transfer.done,
                    error = error,
                )
            }
        }
        mainHandler.post {
            updateStatus(profileId, if (result == RESULT_OK) SyncPhase.DONE else SyncPhase.FAILED, error)
            refreshProfiles()
        }
    }

    private fun clearRuntime() {
        transfer.pull?.payload?.output?.let { runCatching { it.close() } }
        transfer.push?.payload?.input?.let { runCatching { it.close() } }
        pendingPullPath = null
        // 保留 total/done/failed 供取消后的 run 记录写入
        transfer.clearActive()
        engine.reset()
        currentPlan = null
        pendingDeleteCount = 0
        currentSessionId = 0
        currentProfileId = null
        currentRootId = null
        currentTree = null
        currentPhase = SyncPhase.IDLE
        running.set(false)
    }

    /**
     * 状态出口：[SyncPhase] 同时承载状态机 token、UI headline 与停滞阈值；
     * 早期实现把中文文案塞进 phase 字符串，导致清单完成时的 "MANIFEST" 判断永远不成立
     * （0.41.0 真机 E2E 修复）。S2 起类型化。
     */
    private fun updateStatus(profileId: String, phase: SyncPhase, message: String) {
        currentPhase = phase
        currentMessage = message
        val ui = SyncStatusUi(
            profileId = profileId,
            phase = phase.headline,
            message = message,
            done = transfer.done,
            total = transfer.total,
            deleteCount = pendingDeleteCount,
            waitingConfirm = phase == SyncPhase.WAITING_CONFIRM,
        )
        mainHandler.post { status.value = ui }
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

    private fun String.hexBytes(): ByteArray =
        chunked(2).map { it.toInt(16).toByte() }.toByteArray()

    private inline fun <T> runBlockingWorker(crossinline block: suspend () -> T): T = runBlocking { block() }

    private fun SyncProfile.toUi() = SyncProfileUi(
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

    private fun SyncConflictRecord.toUi(profileId: String) = SyncConflictUi(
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

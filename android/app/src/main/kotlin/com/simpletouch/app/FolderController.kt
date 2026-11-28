package com.simpletouch.app

import android.graphics.BitmapFactory
import android.os.Handler
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.ui.graphics.asImageBitmap
import com.simpletouch.feature.workspace.FolderEntry
import com.simpletouch.feature.workspace.FolderListing
import com.simpletouch.feature.workspace.FolderPreviewInfo
import com.simpletouch.feature.workspace.FolderRoot
import com.simpletouch.protocol.ProtocolConsts
import com.simpletouch.protocol.StMessage
import java.io.ByteArrayOutputStream
import java.util.concurrent.Executors

/**
 * PC 共享文件夹控制器（0.36.0，协议 v1.11 FOLDER_*）。
 *
 * - FOLDER_SYNC：根快照整体替换（断线清空=组件「未连接」）；配置热变更即时生效
 * - FOLDER_LIST：按 (rootId, path) 缓存分页状态；reqId 关联 + 8s 超时；续页 append
 * - FOLDER_ACTION：打开/定位/下载；reqId→action 关联 + 5s 超时；结果经 [onActionResult] 回 UI
 * - FOLDER_PREVIEW：仅保留最新一次（reqId 匹配）；分帧累积到 FIN 后图片后台解码/文本解码；
 *   失败走 FOLDER_RESULT(action=5) 回执
 * - FOLDER_THUMB 由 SessionController 分帧累积后交 FolderThumbStore（本控制器只发 REQ）
 *
 * 线程：帧入口在 BT 读线程，所有 Compose 状态只在主线程改；图片解码走单线程执行器。
 * 手机不持久化任何 PC 绝对路径（rootId+相对路径由 PC 校验）。
 */
class FolderController(
    private val mainHandler: Handler,
    private val log: (String) -> Unit,
    /** 经 SessionController 的当前 RfcommServer 发送；false=链路不可用。 */
    private val send: (StMessage) -> Boolean,
) {
    companion object {
        private const val LIST_TIMEOUT_MS = 8_000L
        private const val ACTION_TIMEOUT_MS = 5_000L
        private const val PREVIEW_TIMEOUT_MS = 20_000L
    }

    /** PC 根快照（Compose 状态；FOLDER_SYNC 全量替换）。 */
    val roots = mutableStateOf<List<FolderRoot>>(emptyList())

    /** 预览状态（null=无弹层/无请求）。 */
    val preview = mutableStateOf<FolderPreviewInfo?>(null)

    /** 动作结果回调（主线程）：action + result（ProtocolConsts.Folder.Result；-1=超时）。 */
    var onActionResult: ((action: Int, result: Int) -> Unit)? = null

    private val listings = mutableStateMapOf<String, FolderListing>()
    private val decodeExecutor = Executors.newSingleThreadExecutor { Thread(it, "folder-decode") }

    private var nextReqId = 1

    private data class PendingList(
        val key: String,
        val startIndex: Int,
        val timeout: Runnable,
    )

    private val pendingLists = HashMap<Int, PendingList>()
    private val pendingListKeys = HashSet<String>()

    private data class PendingAction(val action: Int, val timeout: Runnable)
    private val pendingActions = HashMap<Int, PendingAction>()

    private data class PendingPreview(val reqId: Int, val kind: Int, val fileName: String)
    private var pendingPreview: PendingPreview? = null
    private var previewTimeout: Runnable? = null
    private var previewBuffer: ByteArrayOutputStream? = null
    private var previewTotal = 0
    private var previewTruncated = false

    private fun key(rootId: String, path: String) = "$rootId\u0000$path"

    private fun allocReqId(): Int {
        val id = nextReqId
        nextReqId = if (nextReqId >= 0xFFFF) 1 else nextReqId + 1
        return id
    }

    // ---------- 帧入口（BT 读线程） ----------

    fun handleFrame(message: StMessage) {
        when (message) {
            is StMessage.FolderSync -> mainHandler.post { applySync(message) }
            is StMessage.FolderList -> mainHandler.post { applyList(message) }
            is StMessage.FolderResult -> mainHandler.post { applyResult(message) }
            is StMessage.FolderPreview -> mainHandler.post { applyPreviewFrame(message) }
            else -> Unit
        }
    }

    fun onDisconnected() {
        mainHandler.post {
            clearPendingLists()
            clearPendingActions()
            clearPreviewInternal()
            roots.value = emptyList()
            listings.clear()
            preview.value = null
        }
    }

    // ---------- 快照 ----------

    private fun applySync(message: StMessage.FolderSync) {
        roots.value = message.roots.map {
            FolderRoot(
                id = it.id,
                available = it.available,
                name = it.name,
                path = it.path,
                itemCount = it.itemCount,
                writable = it.writable,
                syncReady = it.syncReady,
            )
        }
        // 根集合变化：只清理由已移除 root 的列表（保留仍存在的 root 缓存，避免同 id 热变更
        // 后 LaunchedEffect 键不变导致 UI 永久 loading）；预览状态随快照丢弃。
        val validIds = message.roots.map { it.id }.toSet()
        listings.keys
            .filter { it.substringBefore('\u0000') !in validIds }
            .forEach { listings.remove(it) }
        clearPreviewInternal()
        preview.value = null
        log("FOLDER_SYNC count=${message.roots.size}")
    }

    // ---------- 列表 ----------

    fun listing(rootId: String, path: String): FolderListing? = listings[key(rootId, path)]

    fun ensureListing(rootId: String, path: String, startIndex: Int = 0, refresh: Boolean = false) {
        val key = key(rootId, path)
        if (pendingListKeys.contains(key)) return
        val current = listings[key]
        if (!refresh) {
            if (current?.loading == true || current?.loadingMore == true) return
            if (startIndex == 0 && current != null && current.error == null) return
            if (startIndex > 0 && (current == null || current.entries.size >= current.total)) return
        }
        val reqId = allocReqId()
        val timeout = Runnable {
            if (pendingLists.remove(reqId) != null) {
                pendingListKeys.remove(key)
                val cur = listings[key]
                listings[key] = (cur ?: FolderListing()).copy(
                    loading = false,
                    loadingMore = false,
                    error = FolderListing.FOLDER_LIST_TIMEOUT,
                )
                log("FOLDER_LIST 超时 root=${rootId.take(8)}… path=\"$path\" start=$startIndex")
            }
        }
        pendingLists[reqId] = PendingList(key, startIndex, timeout)
        pendingListKeys.add(key)
        listings[key] = if (startIndex == 0) {
            FolderListing(loading = true)
        } else {
            (current ?: FolderListing()).copy(loadingMore = true, error = null)
        }
        mainHandler.postDelayed(timeout, LIST_TIMEOUT_MS)
        val sent = send(StMessage.FolderListRequest(reqId, rootId, startIndex, path))
        if (!sent) {
            mainHandler.removeCallbacks(timeout)
            pendingLists.remove(reqId)
            pendingListKeys.remove(key)
            listings[key] = (listings[key] ?: FolderListing()).copy(
                loading = false,
                loadingMore = false,
                error = ProtocolConsts.Folder.ListResult.FAILED,
            )
            log("FOLDER_LIST_REQ 发送失败（链路不可用）")
        }
    }

    fun refreshListing(rootId: String, path: String) = ensureListing(rootId, path, 0, refresh = true)

    private fun applyList(message: StMessage.FolderList) {
        val pending = pendingLists.remove(message.reqId) ?: return
        mainHandler.removeCallbacks(pending.timeout)
        pendingListKeys.remove(pending.key)
        val key = pending.key
        if (message.result != ProtocolConsts.Folder.ListResult.OK) {
            listings[key] = (listings[key] ?: FolderListing()).copy(
                loading = false,
                loadingMore = false,
                error = message.result,
            )
            log("FOLDER_LIST result=${message.result} root=${message.rootId.take(8)}…")
            return
        }
        val mapped = message.entries.map {
            FolderEntry(
                name = it.name,
                flags = it.flags,
                size = it.size,
                mtimeSec = it.mtimeSec,
                thumbId = it.thumbId,
            )
        }
        val old = listings[key] ?: FolderListing()
        val entries = if (message.startIndex == 0) mapped else old.entries + mapped
        // 空续页（PC 端 startIndex 已越界）：收敛 total，避免 UI 无限「加载更多」
        val total = if (mapped.isEmpty() && message.startIndex > 0) old.entries.size else message.total
        listings[key] = FolderListing(
            entries = entries,
            total = total,
            startIndex = message.startIndex,
            loading = false,
            loadingMore = false,
            error = null,
            truncated = (message.flags and ProtocolConsts.Folder.LIST_FLAG_TRUNCATED) != 0,
        )
        log(
            "FOLDER_LIST root=${message.rootId.take(8)}… start=${message.startIndex} " +
                "count=${mapped.size} total=${message.total}",
        )
    }

    // ---------- 动作 ----------

    fun openOnPc(rootId: String, path: String) =
        sendAction(ProtocolConsts.Folder.Action.OPEN, rootId, path)

    fun revealOnPc(rootId: String, path: String) =
        sendAction(ProtocolConsts.Folder.Action.REVEAL, rootId, path)

    fun openFolderOnPc(rootId: String, path: String) =
        sendAction(ProtocolConsts.Folder.Action.OPEN_FOLDER, rootId, path)

    fun download(rootId: String, path: String) =
        sendAction(ProtocolConsts.Folder.Action.DOWNLOAD, rootId, path)

    private fun sendAction(action: Int, rootId: String, path: String) {
        val reqId = allocReqId()
        val timeout = Runnable {
            if (pendingActions.remove(reqId) != null) {
                log("FOLDER_ACTION 超时 action=$action")
                onActionResult?.invoke(action, -1)
            }
        }
        pendingActions[reqId] = PendingAction(action, timeout)
        mainHandler.postDelayed(timeout, ACTION_TIMEOUT_MS)
        if (!send(StMessage.FolderAction(reqId, rootId, action, path))) {
            mainHandler.removeCallbacks(timeout)
            pendingActions.remove(reqId)
            onActionResult?.invoke(action, ProtocolConsts.Folder.Result.FAILED)
            log("FOLDER_ACTION 发送失败（链路不可用）")
        }
    }

    private fun applyResult(message: StMessage.FolderResult) {
        val pending = pendingActions.remove(message.reqId)
        if (pending != null) {
            mainHandler.removeCallbacks(pending.timeout)
            onActionResult?.invoke(message.action, message.result)
            log("FOLDER_RESULT action=${message.action} result=${message.result}")
            return
        }
        // 预览失败回执（action=5）
        if (message.action == ProtocolConsts.Folder.Action.PREVIEW_RESULT) {
            val current = pendingPreview
            if (current != null && current.reqId == message.reqId) {
                finishPreviewWithError(previewErrorText(message.result))
            }
        }
    }

    // ---------- 缩略图请求（分帧累积/缓存由 FolderThumbStore 负责） ----------

    fun requestThumb(thumbId: String) {
        send(StMessage.FolderThumbRequest(thumbId))
    }

    // ---------- 预览 ----------

    fun requestPreview(rootId: String, path: String, kind: Int) {
        clearPreviewInternal()
        val reqId = allocReqId()
        val fileName = path.substringAfterLast('/').ifEmpty { roots.value.firstOrNull { it.id == rootId }?.name ?: "" }
        pendingPreview = PendingPreview(reqId, kind, fileName)
        previewBuffer = ByteArrayOutputStream()
        previewTotal = -1
        previewTruncated = false
        preview.value = FolderPreviewInfo(kind = kind, fileName = fileName, loading = true)
        val timeout = Runnable {
            if (pendingPreview?.reqId == reqId) finishPreviewWithError("PC 未响应（预览超时）")
        }
        previewTimeout = timeout
        mainHandler.postDelayed(timeout, PREVIEW_TIMEOUT_MS)
        if (!send(StMessage.FolderPreviewRequest(reqId, rootId, kind, path))) {
            finishPreviewWithError("未连接 PC")
        }
    }

    fun cancelPreview() {
        mainHandler.post {
            clearPreviewInternal()
            preview.value = null
        }
    }

    private fun clearPreviewInternal() {
        pendingPreview = null
        previewTimeout?.let { mainHandler.removeCallbacks(it) }
        previewTimeout = null
        previewBuffer = null
        previewTotal = 0
        previewTruncated = false
    }

    private fun applyPreviewFrame(message: StMessage.FolderPreview) {
        val pending = pendingPreview ?: return
        if (message.reqId != pending.reqId || message.kind != pending.kind) return
        val buffer = previewBuffer ?: return
        if (previewTotal < 0) {
            val maxTotal = ProtocolConsts.Folder.PreviewKind.maxTotalFor(pending.kind)
            if (message.total !in 1..maxTotal) {
                finishPreviewWithError("预览内容超限")
                return
            }
            previewTotal = message.total
        } else if (message.total != previewTotal) {
            finishPreviewWithError("预览长度不一致")
            return
        }
        if (buffer.size() + message.data.size > previewTotal) {
            finishPreviewWithError("预览长度超限")
            return
        }
        buffer.write(message.data)
        if (message.fin) {
            previewTruncated = message.truncated
            if (buffer.size() != previewTotal) {
                finishPreviewWithError("预览数据不完整")
                return
            }
            val bytes = buffer.toByteArray()
            val fileName = pending.fileName
            val kind = pending.kind
            val truncated = message.truncated
            clearPreviewInternal()
            if (kind == ProtocolConsts.Folder.PreviewKind.IMAGE) {
                decodeExecutor.execute {
                    val bitmap = runCatching {
                        BitmapFactory.decodeByteArray(bytes, 0, bytes.size)?.asImageBitmap()
                    }.getOrNull()
                    mainHandler.post {
                        preview.value = if (bitmap == null) {
                            FolderPreviewInfo(kind, fileName, loading = false, error = "图片解码失败")
                        } else {
                            FolderPreviewInfo(
                                kind = kind,
                                fileName = fileName,
                                loading = false,
                                bitmap = bitmap,
                                truncated = truncated,
                                byteSize = bytes.size,
                            )
                        }
                    }
                }
            } else {
                val text = runCatching { String(bytes, Charsets.UTF_8) }.getOrElse { "" }
                preview.value = FolderPreviewInfo(
                    kind = kind,
                    fileName = fileName,
                    loading = false,
                    text = text,
                    truncated = truncated,
                    byteSize = bytes.size,
                )
            }
            return
        }
        // 进度：只更新字节数（不触发图片解码）
        preview.value = preview.value?.copy(byteSize = buffer.size())
    }

    private fun finishPreviewWithError(message: String) {
        val pending = pendingPreview
        clearPreviewInternal()
        preview.value = FolderPreviewInfo(
            kind = pending?.kind ?: ProtocolConsts.Folder.PreviewKind.TEXT,
            fileName = pending?.fileName ?: "",
            loading = false,
            error = message,
        )
    }

    private fun previewErrorText(result: Int): String = when (result) {
        ProtocolConsts.Folder.Result.NOT_FOUND -> "文件已不存在"
        ProtocolConsts.Folder.Result.DENIED -> "PC 拒绝读取（路径不可访问）"
        ProtocolConsts.Folder.Result.UNSUPPORTED -> "该文件不支持预览"
        ProtocolConsts.Folder.Result.TOO_LARGE -> "文件过大，无法预览"
        ProtocolConsts.Folder.Result.BUSY -> "PC 正忙"
        else -> "预览失败"
    }

    private fun clearPendingLists() {
        pendingLists.values.forEach { mainHandler.removeCallbacks(it.timeout) }
        pendingLists.clear()
        pendingListKeys.clear()
    }

    private fun clearPendingActions() {
        pendingActions.values.forEach { mainHandler.removeCallbacks(it.timeout) }
        pendingActions.clear()
    }
}
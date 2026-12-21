package com.fennectools.feature.clipboard

import android.content.ClipData
import android.content.ClipboardManager
import android.content.ContentValues
import android.content.Context
import android.media.MediaScannerConnection
import android.os.Build
import android.os.Environment
import android.os.Handler
import android.provider.MediaStore
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import com.fennectools.core.protocol.ProtocolConsts
import com.fennectools.core.protocol.FtMessage
import java.io.File
import java.util.concurrent.Executors

/**
 * 协议 v3 双表剪贴板控制器。
 *
 * - 安卓表：源表。仅前台（RESUMED）监听系统剪贴板；文本/图片写入安卓表。
 * - PC 表：PC 快照/增量镜像，完整缓存按需回源拉取。
 * - 两表独立：不合并、不跨表去重；页面只展示 [selectedTable]。
 * - 行点按 = PASTE_BY_ENTRY 粘贴到 PC；远端表置顶/删除/清空由源设备执行。
 *
 * 线程：帧入口来自 BT/LAN 读线程，统一 post 到主线程；Compose 状态只在主线程写。
 * 发送经 SessionFrameSender.CLIPBOARD 单线程队列（不阻塞主线程）。
 */
class ClipboardController(
    private val context: Context,
    private val mainHandler: Handler,
    private val log: (String) -> Unit,
    private val send: (FtMessage) -> Boolean,
    private val canPaste: () -> Boolean = { false },
    tablesRoot: File = File(context.filesDir, "clipboard-tables"),
) {

    val items = mutableStateListOf<ClipboardItem>()
    val receiving = mutableStateOf<ClipboardReceiving?>(null)
    val latestPcClipboard = mutableStateOf<String?>(null)
    val pasting = mutableStateOf<ClipboardPasting?>(null)
    val selectedTable = mutableStateOf(ProtocolConsts.ClipboardTable.TABLE_ANDROID)

    var onPasteResult: ((Boolean, String) -> Unit)? = null
    var enabledProvider: () -> Boolean = { true }
    var localCaptureEnabledProvider: () -> Boolean = { true }

    private val store = ClipboardTableStore(tablesRoot)
    private val clipboard = context.getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
    private var peerCaps = 0
    private var legacy = ClipboardLegacyHistory.load(context)

    private val sync: ClipboardTableSync = ClipboardTableSync(
        store = store,
        send = send,
        sourcePin = ::pinLocalSource,
        sourceRemove = ::removeLocalSource,
        sourceClear = ::clearLocalSource,
        writeEntryToClipboard = ::writeEntryToClipboard,
        onMirrorChanged = { refreshFromStore() },
        onOperationResult = { table, action, result -> onSyncResult(table, action, result) },
    )

    private val capture = AndroidClipboardCapture(
        context = context,
        mainHandler = mainHandler,
        log = log,
        onText = ::onLocalText,
        onImage = ::onLocalImage,
    ).apply {
        enabledProvider = { localCaptureEnabledProvider() }
    }

    init {
        refreshFromStore()
    }

    // ================================================================ 会话入口

    /** SessionPipeline HELLO 后调用（读线程）。 */
    fun onSessionAttached(caps: Int) {
        peerCaps = caps
        mainHandler.post {
            if ((caps and ProtocolConsts.CapsBits.CLIPBOARD_TABLES) != 0 && enabledProvider()) {
                sync.attach()
                if (legacy.isNotEmpty()) {
                    sync.importLegacy(legacy) { ok ->
                        if (ok) {
                            ClipboardLegacyHistory.markMigrated(context)
                            legacy = emptyList()
                        }
                    }
                }
            } else {
                sync.detach()
            }
        }
    }

    /** SessionPipeline 会话收尾（读线程）。 */
    fun onDisconnected() {
        mainHandler.post {
            sync.detach()
            receiving.value = null
            pasting.value = null
        }
    }

    /** SessionPipeline 帧入口（读线程）。 */
    fun handleFrame(message: FtMessage) {
        mainHandler.post { sync.handle(message) }
    }

    /** MainActivity onResume/onPause：Android 10+ 只允许前台采集。 */
    fun setForeground(value: Boolean) {
        capture.setForeground(value)
    }

    fun refreshSyncEnabled() {
        mainHandler.post {
            if ((peerCaps and ProtocolConsts.CapsBits.CLIPBOARD_TABLES) != 0 &&
                enabledProvider()
            ) {
                if (!sync.attached) sync.attach()
            } else if (sync.attached) {
                sync.detach()
            }
        }
    }

    fun shutdown() {
        capture.shutdown()
    }

    // ================================================================ UI 状态

    fun selectTable(table: Int) {
        if (!ProtocolConsts.ClipboardTable.isValidTable(table)) return
        if (selectedTable.value == table) return
        selectedTable.value = table
        refreshFromStore()
    }

    /** 仅 PC 表（镜像）支持向 PC 重新请求快照；安卓表是本地源表。 */
    fun requestSync(): Boolean {
        if (selectedTable.value != ProtocolConsts.ClipboardTable.TABLE_PC) return false
        return sync.requestSnapshot(ProtocolConsts.ClipboardTable.TABLE_PC)
    }

    private fun onLocalText(bytes: ByteArray) {
        if (bytes.isEmpty() || bytes.size > ClipboardTableStore.MAX_TEXT_BYTES) return
        addAndroidEntry(ProtocolConsts.ClipboardTable.KIND_TEXT, bytes, 0, 0)
    }

    private fun onLocalImage(png: ByteArray, width: Int, height: Int) {
        if (png.isEmpty() || png.size > ClipboardTableStore.MAX_IMAGE_BYTES) return
        addAndroidEntry(ProtocolConsts.ClipboardTable.KIND_IMAGE, png, width, height)
    }

    private fun addAndroidEntry(kind: Int, content: ByteArray, width: Int, height: Int) {
        val result = store.addLocal(
            ProtocolConsts.ClipboardTable.TABLE_ANDROID,
            kind,
            content,
            width,
            height,
            System.currentTimeMillis(),
        )
        if (!result.ok) {
            log("安卓表写入失败: ${result.error}")
            return
        }
        sync.publishAdd(result.id, result.deduped, result.evicted)
        refreshFromStore()
    }

    private fun refreshFromStore() {
        val table = selectedTable.value
        val projected = store.entries(table).map { entry ->
            ClipboardItem(
                id = entry.id,
                kind = if (entry.kind == ProtocolConsts.ClipboardTable.KIND_IMAGE)
                    ClipboardItem.Kind.IMAGE else ClipboardItem.Kind.TEXT,
                text = if (entry.kind == ProtocolConsts.ClipboardTable.KIND_TEXT) {
                    entry.preview
                } else {
                    null
                },
                imagePath = if (entry.kind == ProtocolConsts.ClipboardTable.KIND_IMAGE &&
                    store.hasContent(table, entry.id)
                ) {
                    store.contentFile(table, entry).absolutePath
                } else {
                    null
                },
                width = entry.width,
                height = entry.height,
                byteSize = entry.sizeBytes,
                receivedAtMs = entry.createdAtMs,
                table = table,
                pinned = entry.pinned,
                contentReady = store.hasContent(table, entry.id),
            )
        }
        items.clear()
        items.addAll(projected)
        updateLatestPcText()
    }

    private fun updateLatestPcText() {
        val current = store.current(ProtocolConsts.ClipboardTable.TABLE_PC)
        latestPcClipboard.value = when {
            current == null -> null
            current.kind != ProtocolConsts.ClipboardTable.KIND_TEXT -> null
            else -> store.contentOf(ProtocolConsts.ClipboardTable.TABLE_PC, current.id)
                ?.let { String(it, Charsets.UTF_8) } ?: current.preview
        }
    }

    private fun onSyncResult(table: Int, action: Int, result: Int) {
        if (result != ProtocolConsts.ClipboardTable.Result.OK) {
            onPasteResult?.invoke(
                false,
                when (result) {
                    ProtocolConsts.ClipboardTable.Result.NOT_FOUND -> "条目不存在或尚未同步"
                    ProtocolConsts.ClipboardTable.Result.DENIED -> "源设备拒绝该操作"
                    ProtocolConsts.ClipboardTable.Result.BUSY -> "对方正忙，请稍后重试"
                    ProtocolConsts.ClipboardTable.Result.TOO_LARGE -> "条目超过大小上限"
                    ProtocolConsts.ClipboardTable.Result.DISABLED -> "远端表操作不可用"
                    else -> "操作失败（$result）"
                },
            )
            pasting.value = null
            return
        }
        if (action == 0 && pasting.value != null) {
            onPasteResult?.invoke(true, "已粘贴到 PC")
            pasting.value = null
        }
        refreshFromStore()
    }

    // ================================================================ 操作

    fun pin(item: ClipboardItem): Boolean {
        if (item.table == ProtocolConsts.ClipboardTable.TABLE_ANDROID) {
            return pinLocalSource(item.id, !item.pinned)
        }
        return sync.requestPin(ProtocolConsts.ClipboardTable.TABLE_PC, item.id, !item.pinned)
    }

    fun delete(id: Long) {
        val table = selectedTable.value
        if (table == ProtocolConsts.ClipboardTable.TABLE_ANDROID) {
            removeLocalSource(id)
        } else {
            sync.requestDelete(table, id)
        }
    }

    fun clearAll() {
        val table = selectedTable.value
        if (table == ProtocolConsts.ClipboardTable.TABLE_ANDROID) {
            clearLocalSource()
        } else {
            sync.requestClear(table)
        }
    }

    fun pasteToPc(item: ClipboardItem) {
        if (!canPaste() && !sync.attached) {
            onPasteResult?.invoke(false, "未连接 PC")
            return
        }
        pasting.value = ClipboardPasting(
            kind = item.kind,
            bytesDone = item.byteSize,
            totalBytes = item.byteSize,
            waitingAck = true,
        )
        if (!sync.requestPasteByEntry(item.table, item.id)) {
            pasting.value = null
            onPasteResult?.invoke(false, "该条目尚未同步完成")
        }
    }

    fun cancelPaste() {
        pasting.value = null
        onPasteResult?.invoke(false, "已取消等待粘贴结果")
    }

    fun copyTextToClipboard(item: ClipboardItem) {
        if (item.kind != ClipboardItem.Kind.TEXT) return
        writeEntryToClipboard(item.table, item.id)
    }

    fun saveImageToGallery(item: ClipboardItem, onResult: (Boolean, String) -> Unit) {
        if (item.kind != ClipboardItem.Kind.IMAGE) return
        val bytes = store.contentOf(item.table, item.id)
        if (bytes == null) {
            onResult(false, "图片尚未同步完成")
            return
        }
        val uri = insertImage(bytes, "FennecTools-${System.currentTimeMillis()}")
        if (uri != null) onResult(true, "图片已保存到相册")
        else onResult(false, "保存失败")
    }

    fun imageFileOf(item: ClipboardItem): File? {
        val entry = store.find(item.table, item.id) ?: return null
        val file = store.contentFile(item.table, entry)
        return if (file.exists()) file else null
    }

    fun uiState(): ClipboardUiState = ClipboardUiState(
        items = items.toList(),
        receiving = receiving.value,
        enabled = enabledProvider(),
        peerTextSupported = (peerCaps and ProtocolConsts.CapsBits.CLIPBOARD_TABLES) != 0,
        peerImageSupported = (peerCaps and ProtocolConsts.CapsBits.CLIPBOARD_TABLES) != 0,
        pasting = pasting.value,
        selectedTable = selectedTable.value,
        tablesReady = (peerCaps and ProtocolConsts.CapsBits.CLIPBOARD_TABLES) != 0,
    )

    // ================================================================ 源表（安卓）操作

    private fun pinLocalSource(id: Long, pinned: Boolean): Boolean {
        if (!store.setPinned(ProtocolConsts.ClipboardTable.TABLE_ANDROID, id, pinned)) {
            return false
        }
        sync.publishPin(id, pinned)
        refreshFromStore()
        return true
    }

    private fun removeLocalSource(id: Long): Boolean {
        if (!store.remove(ProtocolConsts.ClipboardTable.TABLE_ANDROID, id)) return false
        sync.publishRemove(id)
        refreshFromStore()
        return true
    }

    private fun clearLocalSource(): Boolean {
        store.clear(ProtocolConsts.ClipboardTable.TABLE_ANDROID)
        sync.publishClear()
        refreshFromStore()
        return true
    }

    // ================================================================ 剪贴板写入

    private fun writeEntryToClipboard(table: Int, id: Long): Boolean {
        val entry = store.find(table, id) ?: return false
        val bytes = store.contentOf(table, id) ?: return false
        return if (entry.kind == ProtocolConsts.ClipboardTable.KIND_TEXT) {
            clipboard.setPrimaryClip(
                ClipData.newPlainText("FennecTools", String(bytes, Charsets.UTF_8)),
            )
            addAndroidEntry(ProtocolConsts.ClipboardTable.KIND_TEXT, bytes, 0, 0)
            true
        } else {
            val uri = insertImage(bytes, "FennecTools-${System.currentTimeMillis()}") ?: return false
            clipboard.setPrimaryClip(
                ClipData.newUri(context.contentResolver, "FennecTools image", uri),
            )
            addAndroidEntry(
                ProtocolConsts.ClipboardTable.KIND_IMAGE, bytes, entry.width, entry.height,
            )
            true
        }
    }

    private fun insertImage(bytes: ByteArray, baseName: String): android.net.Uri? {
        val resolver = context.contentResolver
        return runCatching {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
                val values = ContentValues().apply {
                    put(MediaStore.Images.Media.DISPLAY_NAME, "$baseName.png")
                    put(MediaStore.Images.Media.MIME_TYPE, "image/png")
                    put(
                        MediaStore.Images.Media.RELATIVE_PATH,
                        "${Environment.DIRECTORY_PICTURES}/FennecTools",
                    )
                    put(MediaStore.Images.Media.IS_PENDING, 1)
                }
                val uri = resolver.insert(MediaStore.Images.Media.EXTERNAL_CONTENT_URI, values)
                    ?: return null
                resolver.openOutputStream(uri)?.use { it.write(bytes) }
                values.clear()
                values.put(MediaStore.Images.Media.IS_PENDING, 0)
                resolver.update(uri, values, null, null)
                uri
            } else {
                @Suppress("DEPRECATION")
                val dir = File(
                    Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_PICTURES),
                    "FennecTools",
                )
                dir.mkdirs()
                val file = File(dir, "$baseName.png")
                file.writeBytes(bytes)
                MediaScannerConnection.scanFile(
                    context, arrayOf(file.absolutePath), arrayOf("image/png"), null,
                )
                @Suppress("DEPRECATION")
                val values = ContentValues().apply {
                    put(MediaStore.Images.Media.DATA, file.absolutePath)
                    put(MediaStore.Images.Media.MIME_TYPE, "image/png")
                }
                resolver.insert(MediaStore.Images.Media.EXTERNAL_CONTENT_URI, values)
            }
        }.onFailure { log("写入图片剪贴板失败: ${it.message}") }.getOrNull()
    }
}
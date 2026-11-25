package com.simpletouch.app

import android.content.ContentValues
import android.content.Context
import android.graphics.BitmapFactory
import android.media.MediaScannerConnection
import android.os.Build
import android.os.Environment
import android.os.Handler
import android.provider.MediaStore
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import com.simpletouch.feature.clipboard.ClipboardHistoryOps
import com.simpletouch.feature.clipboard.ClipboardItem
import com.simpletouch.feature.clipboard.ClipboardPasteFrames
import com.simpletouch.feature.clipboard.ClipboardPasting
import com.simpletouch.feature.clipboard.ClipboardReceiving
import com.simpletouch.feature.clipboard.ClipboardUiState
import com.simpletouch.protocol.ProtocolConsts
import com.simpletouch.protocol.StMessage
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.io.IOException
import java.util.concurrent.Executors
import java.util.concurrent.atomic.AtomicInteger

/**
 * 剪贴板同步控制器（0.30.0，协议 v1.8 CLIPBOARD_SET / CLIPBOARD_IMAGE；0.31.0 增 CLIPBOARD_PASTE）。
 *
 * - **文本**：CLIPBOARD_SET 分帧累积到 FIN（自 SessionController 迁入）；仍更新
 *   [latestPcClipboard]（保持「文本」页行为零变化），并追加到剪贴板历史
 * - **图片**：CLIPBOARD_IMAGE 按 id 累积；total 硬校验（>4MiB 丢弃回 ACK 2）→ 解码校验
 *   （失败 ACK 1）→ 落盘 filesDir/clipboard/<消息id>.png → 入库 ACK 0；新 id 到达即丢弃旧半成品
 *   （latest-wins，回 ACK 3）
 * - **条目 id**：历史条目的 [ClipboardItem.id] 恒为本地自增（全历史唯一）——PC 的消息 id 只用于
 *   文件名与 ACK。**不要**把消息 id 直接当条目 id：文本条目本地 id 从 1 起，图片消息 id 也从 1 起，
 *   两者会撞车导致 LazyColumn key 重复崩溃（0.30.0 E2E 实测踩坑）
 * - **落盘**：clipboard-history.json（文本内联、图片记文件名+尺寸+字节数）；启动清理孤儿条目
 * - **手动动作**：点条目=快捷粘贴到 PC（0.31.0）；长按菜单=复制到手机/存相册/删除
 * - **快捷粘贴**：CLIPBOARD_PASTE 分帧发送（专用发送线程，逐帧阻塞写=背压），进度/ACK/15s 超时；
 *   新请求或取消会让旧发送在下一帧前中止（PC 端 latest-wins + ACK 4）
 *
 * 线程模型同 FileTransferController：帧入口在 BT 读线程；落盘/粘贴发送各走单线程执行器；
 * Compose 状态只经 mainHandler 更新。
 */
class ClipboardController(
    private val context: Context,
    private val mainHandler: Handler,
    private val log: (String) -> Unit,
    /** 经 SessionController 的当前 RfcommServer 发送（ACK）；返回 false=链路不可用。 */
    private val send: (StMessage) -> Boolean,
    /** 快捷粘贴门控：链路已连接且对端 caps.clipboardPaste（SessionController 注入）。 */
    private val canPaste: () -> Boolean = { false },
) {

    companion object {
        private const val HISTORY_FILE = "clipboard-history.json"
        private const val HISTORY_VERSION = 1
        private const val IMAGE_DIR = "clipboard"

        /** 全部帧发完后等待 PC ACK 的超时（大图应用侧只需毫秒级）。 */
        private const val PASTE_ACK_TIMEOUT_MS = 15_000L

        /** 粘贴进度上报步长（同 FileTransferController 32KB 节流）。 */
        private const val PASTE_PROGRESS_STEP = 32 * 1024
    }

    /** 历史条目（最新在前；Compose 列表状态）。 */
    val items = mutableStateListOf<ClipboardItem>()

    /** 图片接收进度（null=空闲）。 */
    val receiving = mutableStateOf<ClipboardReceiving?>(null)

    /** 「文本」页兼容：PC 最新剪贴板文本（SessionController 原有语义，见 MainActivity）。 */
    val latestPcClipboard = mutableStateOf<String?>(null)

    /** 快捷粘贴发送进度（null=空闲）。 */
    val pasting = mutableStateOf<ClipboardPasting?>(null)

    /** 快捷粘贴结果回调（主线程）：ok + 可直接 Toast 的文案（SimpleTouchApp 注入）。 */
    var onPasteResult: ((Boolean, String) -> Unit)? = null

    /** 手机端同步总开关（SettingsStore 注入的读取器；关闭时段丢弃并回 ACK 4）。 */
    var enabledProvider: () -> Boolean = { true }

    private val ioExecutor = Executors.newSingleThreadExecutor { Thread(it, "simpletouch-clipboard-io") }

    /** 快捷粘贴专用发送线程（阻塞写=背压；不占用 ioExecutor，避免大图发送阻塞历史落盘）。 */
    private val pasteExecutor = Executors.newSingleThreadExecutor { Thread(it, "simpletouch-clipboard-paste") }

    /** 粘贴请求代际（新请求/取消/断线递增；旧发送在下一帧前自行中止）。 */
    private val pasteGeneration = AtomicInteger(0)

    /** 当前等待 ACK 的粘贴 id（0=无；@Volatile 跨主线程/发送线程/BT 读线程读写）。 */
    @Volatile
    private var pendingPasteId = 0

    /** 粘贴 id 分配器（仅主线程；正半区自增，回绕跳过 0）。 */
    private var nextPasteId = 0

    /** ACK 超时任务（主线程调度；@Volatile 因可在 ACK 线程 remove）。 */
    @Volatile
    private var pasteTimeout: Runnable? = null

    private val imageDir = File(context.filesDir, IMAGE_DIR)

    /** CLIPBOARD_SET 分帧累积缓冲（仅 BT 读线程访问）。 */
    private val textBuffer = java.io.ByteArrayOutputStream()

    /** 图片接收中状态（仅 BT 读线程访问）。 */
    private var recvId: Int = 0
    private var recvTotal: Int = 0
    private var recvBuffer: java.io.ByteArrayOutputStream? = null

    /** 已就「本端关闭」回过 ACK 的图片 id（每 id 只回一次，防每帧刷 ACK）。 */
    private var disabledAckSentFor: Int = 0

    init {
        loadHistory()
    }

    // ================================================================ 帧入口

    /** SessionController.onFrame 的剪贴板委托入口（BT 读循环线程）。 */
    fun handleFrame(message: StMessage) {
        when (message) {
            is StMessage.ClipboardSet -> handleText(message)
            is StMessage.ClipboardImage -> handleImage(message)
            is StMessage.ClipboardPasteAck -> handlePasteAck(message)
            else -> Unit
        }
    }

    private fun handleText(message: StMessage.ClipboardSet) {
        textBuffer.write(message.data)
        if (!message.fin) return
        val text = textBuffer.toString("UTF-8")
        textBuffer.reset()
        if (!enabledProvider()) {
            log("剪贴板同步已关闭，丢弃 PC 文本推送（${text.length} 字符）")
            return
        }
        mainHandler.post {
            latestPcClipboard.value = text
            log("PC 剪贴板同步 (${text.length} 字符)")
        }
        if (text.isEmpty()) return
        addItem(
            ClipboardItem(
                id = 0, // 由 addItem 分配
                kind = ClipboardItem.Kind.TEXT,
                text = text,
                byteSize = text.toByteArray(Charsets.UTF_8).size,
                receivedAtMs = System.currentTimeMillis(),
            )
        )
    }

    private fun handleImage(message: StMessage.ClipboardImage) {
        if (!enabledProvider()) {
            // 关闭状态：整轮丢弃，且**每个 id 只回一次 ACK 4**（否则会为每一帧都回一帧，白白占链路）
            if (disabledAckSentFor != message.id) {
                disabledAckSentFor = message.id
                log("剪贴板同步已关闭，拒绝 PC 图片推送 id=${message.id}")
                sendAck(message.id, ProtocolConsts.ClipboardImage.Result.DISABLED)
            }
            return
        }
        // total 硬校验（协议上限 4MiB）
        if (message.total !in 1..ProtocolConsts.ClipboardImage.MAX_TOTAL_BYTES) {
            log("CLIPBOARD_IMAGE total=${message.total} 越界，丢弃 id=${message.id}")
            sendAck(message.id, ProtocolConsts.ClipboardImage.Result.DROPPED)
            return
        }
        // latest-wins：新 id 到达即丢弃未完成旧图
        if (recvBuffer != null && message.id != recvId) {
            log("CLIPBOARD_IMAGE 被新图取代：丢弃未完成 id=$recvId（→ ${message.id}）")
            sendAck(recvId, ProtocolConsts.ClipboardImage.Result.SUPERSEDED)
            recvBuffer = null
            mainHandler.post { receiving.value = null }
        }
        if (recvBuffer == null) {
            recvId = message.id
            recvTotal = message.total
            recvBuffer = java.io.ByteArrayOutputStream(message.total.coerceAtLeast(64))
        }
        val buffer = recvBuffer ?: return
        buffer.write(message.data)
        val done = buffer.size()
        mainHandler.post {
            receiving.value = ClipboardReceiving(bytesDone = done, totalBytes = recvTotal)
        }
        if (done > recvTotal) {
            // 累计超 total：说明发送端/链路异常，丢弃
            log("CLIPBOARD_IMAGE id=${message.id} 累计 $done > total $recvTotal，丢弃")
            sendAck(message.id, ProtocolConsts.ClipboardImage.Result.DROPPED)
            recvBuffer = null
            mainHandler.post { receiving.value = null }
            return
        }
        if (!message.fin) return

        val png = buffer.toByteArray()
        recvBuffer = null
        mainHandler.post { receiving.value = null }
        if (png.size != recvTotal) {
            log("CLIPBOARD_IMAGE id=${message.id} 长度不符（${png.size} ≠ $recvTotal），丢弃")
            sendAck(message.id, ProtocolConsts.ClipboardImage.Result.DROPPED)
            return
        }
        // 解码校验（只读边界，不解全图）+ 取尺寸
        val opts = BitmapFactory.Options().apply { inJustDecodeBounds = true }
        BitmapFactory.decodeByteArray(png, 0, png.size, opts)
        if (opts.outWidth <= 0 || opts.outHeight <= 0) {
            log("CLIPBOARD_IMAGE id=${message.id} 解码失败（非 PNG/损坏）")
            sendAck(message.id, ProtocolConsts.ClipboardImage.Result.DECODE_FAILED)
            return
        }
        val id = message.id.toLong()
        val path = File(imageDir, "$id.png")
        ioExecutor.execute {
            try {
                imageDir.mkdirs()
                path.writeBytes(png)
                sendAck(message.id, ProtocolConsts.ClipboardImage.Result.OK)
                mainHandler.post {
                    log("PC 剪贴板图片 id=$id (${opts.outWidth}×${opts.outHeight}, ${png.size}B)")
                }
                addItem(
                    ClipboardItem(
                        // ⚠ 条目 id 由 addItem 统一分配（消息 id 仅用于文件名/ACK）：
                        // 若直接用 PC 的 imageId，会与文本条目的本地自增 id 撞车 → LazyColumn key 重复崩溃
                        id = 0,
                        kind = ClipboardItem.Kind.IMAGE,
                        imagePath = path.absolutePath,
                        width = opts.outWidth,
                        height = opts.outHeight,
                        byteSize = png.size,
                        receivedAtMs = System.currentTimeMillis(),
                    ),
                )
            } catch (e: Exception) {
                log("剪贴板图片落盘失败: ${e.message}")
                sendAck(message.id, ProtocolConsts.ClipboardImage.Result.DROPPED)
            }
        }
    }

    private fun sendAck(id: Int, result: Int) {
        try {
            if (!send(StMessage.ClipboardImageAck(id, result))) {
                log("CLIPBOARD_IMAGE_ACK 发送失败（链路不可用）id=$id result=$result")
            }
        } catch (e: Exception) {
            log("CLIPBOARD_IMAGE_ACK 发送异常: ${e.message}")
        }
    }

    /** 断线：丢弃文本/图片半包 + 终止进行中的快捷粘贴（防跨会话污染）。 */
    fun onDisconnected() {
        textBuffer.reset()
        recvBuffer = null
        val hadPaste = pendingPasteId != 0
        pasteGeneration.incrementAndGet()
        pendingPasteId = 0
        cancelPasteTimeout()
        mainHandler.post {
            receiving.value = null
            pasting.value = null
            if (hadPaste) onPasteResult?.invoke(false, "连接断开，粘贴未完成")
        }
    }

    // ================================================================ 快捷粘贴（0.31.0）

    /**
     * 点按历史条目 → CLIPBOARD_PASTE 分帧发送到 PC（PC 写剪贴板并注入 Ctrl+V）。
     *
     * 门控：链路已连接且对端 caps.clipboardPaste（[canPaste]），失败走 [onPasteResult] 提示。
     * 新请求/取消会让旧发送在下一帧前中止（PC 端 latest-wins + ACK 4）。
     */
    fun pasteToPc(item: ClipboardItem) {
        if (!canPaste()) {
            notifyPasteResult(false, "PC 未连接或版本不支持快捷粘贴")
            return
        }
        val sourceText = item.text
        val sourceImage = item.imagePath
        when (item.kind) {
            ClipboardItem.Kind.TEXT -> if (sourceText.isNullOrEmpty()) {
                notifyPasteResult(false, "文本内容为空，无法粘贴")
                return
            }
            ClipboardItem.Kind.IMAGE -> if (sourceImage == null || !File(sourceImage).exists()) {
                notifyPasteResult(false, "图片文件不存在，无法粘贴")
                return
            }
        }

        val id = allocatePasteId()
        val generation = pasteGeneration.incrementAndGet()
        pendingPasteId = id
        cancelPasteTimeout()
        mainHandler.post {
            if (isCurrent(generation, id)) {
                pasting.value = ClipboardPasting(
                    kind = item.kind,
                    bytesDone = 0,
                    totalBytes = if (item.kind == ClipboardItem.Kind.IMAGE) item.byteSize else 0,
                )
            }
        }

        pasteExecutor.execute {
            try {
                val plan = when (item.kind) {
                    ClipboardItem.Kind.TEXT -> sourceText?.let { ClipboardPasteFrames.planText(id, it) }
                    ClipboardItem.Kind.IMAGE -> sourceImage?.let {
                        ClipboardPasteFrames.planImage(id, File(it).readBytes())
                    }
                }
                if (plan == null) {
                    failPaste(
                        generation, id,
                        "内容为空或超上限（文本 512KB / 图片 4MB），无法粘贴",
                    )
                    return@execute
                }

                postPasteProgress(generation, id, item.kind, 0, plan.total)
                var sent = 0
                var lastReported = 0
                for (frame in plan.frames) {
                    if (!isCurrent(generation, id)) {
                        log("快捷粘贴 id=$id 被新请求取消（已发 $sent/${plan.total}B）")
                        return@execute
                    }
                    if (!send(frame)) {
                        failPaste(generation, id, "链路不可用，粘贴发送失败")
                        return@execute
                    }
                    sent += frame.data.size
                    if (sent - lastReported >= PASTE_PROGRESS_STEP || frame.fin) {
                        lastReported = sent
                        postPasteProgress(generation, id, item.kind, sent, plan.total)
                    }
                }

                log("快捷粘贴已发送 id=$id kind=${item.kind} ${plan.total}B（${plan.frames.size} 帧），等待 PC 确认")
                mainHandler.post {
                    if (isCurrent(generation, id)) {
                        pasting.value = ClipboardPasting(
                            kind = item.kind,
                            bytesDone = plan.total,
                            totalBytes = plan.total,
                            waitingAck = true,
                        )
                        schedulePasteTimeout(generation, id)
                    }
                }
            } catch (e: Exception) {
                failPaste(generation, id, "读取/发送内容失败: ${e.message}")
            }
        }
    }

    /** 取消进行中的快捷粘贴（发送阶段；已全部发出等待 ACK 时 UI 不提供取消）。 */
    fun cancelPaste() {
        val id = pendingPasteId
        if (id == 0) return
        pasteGeneration.incrementAndGet()
        pendingPasteId = 0
        cancelPasteTimeout()
        mainHandler.post { pasting.value = null }
        log("已取消快捷粘贴 id=$id")
    }

    private fun handlePasteAck(message: StMessage.ClipboardPasteAck) {
        if (message.id != pendingPasteId) {
            log("忽略过期 CLIPBOARD_PASTE_ACK id=${message.id} result=${message.result}（当前 $pendingPasteId）")
            return
        }
        pendingPasteId = 0
        cancelPasteTimeout()
        val ok = message.result == ProtocolConsts.ClipboardPaste.Result.OK
        val detail = pasteResultText(message.result)
        log("PC 快捷粘贴结果 id=${message.id} result=${message.result}（$detail）")
        mainHandler.post {
            pasting.value = null
            onPasteResult?.invoke(ok, detail)
        }
    }

    private fun pasteResultText(result: Int): String = when (result) {
        ProtocolConsts.ClipboardPaste.Result.OK -> "已粘贴到 PC 光标处"
        ProtocolConsts.ClipboardPaste.Result.WRITE_FAILED -> "PC 剪贴板写入或按键注入失败"
        ProtocolConsts.ClipboardPaste.Result.DROPPED -> "PC 端丢弃（长度/上限校验失败）"
        ProtocolConsts.ClipboardPaste.Result.DECODE_FAILED -> "PC 端图片解码失败"
        ProtocolConsts.ClipboardPaste.Result.SUPERSEDED -> "已被新的粘贴请求取代"
        else -> "PC 返回未知结果 $result"
    }

    private fun notifyPasteResult(ok: Boolean, message: String) {
        log("快捷粘贴: $message")
        mainHandler.post { onPasteResult?.invoke(ok, message) }
    }

    private fun failPaste(generation: Int, id: Int, message: String) {
        if (!isCurrent(generation, id)) {
            log("快捷粘贴 id=$id 失败但已被新请求取代，不提示（$message）")
            return
        }
        pendingPasteId = 0
        cancelPasteTimeout()
        log("快捷粘贴失败 id=$id: $message")
        mainHandler.post {
            if (pasteGeneration.get() == generation) pasting.value = null
            onPasteResult?.invoke(false, message)
        }
    }

    private fun postPasteProgress(
        generation: Int,
        id: Int,
        kind: ClipboardItem.Kind,
        done: Int,
        total: Int,
    ) {
        mainHandler.post {
            if (isCurrent(generation, id)) {
                pasting.value = ClipboardPasting(kind = kind, bytesDone = done, totalBytes = total)
            }
        }
    }

    private fun schedulePasteTimeout(generation: Int, id: Int) {
        cancelPasteTimeout()
        val task = Runnable {
            pasteTimeout = null
            if (!isCurrent(generation, id)) return@Runnable
            pendingPasteId = 0
            pasting.value = null
            log("快捷粘贴超时（PC 未回 ACK）id=$id")
            onPasteResult?.invoke(false, "PC 未确认粘贴（超时）")
        }
        pasteTimeout = task
        mainHandler.postDelayed(task, PASTE_ACK_TIMEOUT_MS)
    }

    private fun cancelPasteTimeout() {
        val task = pasteTimeout ?: return
        pasteTimeout = null
        mainHandler.removeCallbacks(task)
    }

    private fun isCurrent(generation: Int, id: Int): Boolean =
        pasteGeneration.get() == generation && pendingPasteId == id

    /** 粘贴 id 分配（仅主线程）：正半区自增，回绕跳过 0。 */
    private fun allocatePasteId(): Int {
        var id = nextPasteId + 1
        if (id <= 0) id = 1
        nextPasteId = id
        return id
    }

    // ================================================================ 历史与落盘

    /**
     * 入库（插入/去重/裁剪 + 落盘）。
     * 条目 id 恒由本地自增分配（[ClipboardItem.id] 在全历史内唯一，保证 LazyColumn key 不冲突）。
     */
    private fun addItem(item: ClipboardItem) {
        mainHandler.post {
            val assigned = item.copy(id = ClipboardHistoryOps.nextId(items))
            val result = ClipboardHistoryOps.insert(items.toList(), assigned)
            if (result.deduped) {
                log("剪贴板内容与最新一条相同，未重复入库")
                return@post
            }
            items.clear()
            items.addAll(result.items)
            persistAsync()
            deleteImageFiles(result.evicted)
            if (item.kind == ClipboardItem.Kind.IMAGE) {
                log("剪贴板历史 + 图片（共 ${items.size} 条）")
            }
        }
    }

    private fun deleteImageFiles(list: List<ClipboardItem>) {
        val paths = list.filter { it.kind == ClipboardItem.Kind.IMAGE }.mapNotNull { it.imagePath }
        if (paths.isEmpty()) return
        ioExecutor.execute {
            paths.forEach { p -> runCatching { File(p).delete() } }
        }
    }

    /** 删除单条（长按）。 */
    fun delete(id: Long) {
        val (after, removed) = ClipboardHistoryOps.remove(items.toList(), id)
        if (removed == null) return
        items.clear()
        items.addAll(after)
        persistAsync()
        if (removed.kind == ClipboardItem.Kind.IMAGE) deleteImageFiles(listOf(removed))
        log("删除剪贴板条目 id=$id")
    }

    /** 清空全部（含图片副本；相册里的导出图片不受影响）。 */
    fun clearAll() {
        val images = ClipboardHistoryOps.imagesOf(items.toList())
        val count = items.size
        items.clear()
        persistAsync()
        deleteImageFiles(images)
        log("已清空剪贴板历史（$count 条，删除图片副本 ${images.size} 个）")
    }

    private fun persistAsync() {
        val snapshot = items.toList()
        ioExecutor.execute {
            runCatching { writeHistory(snapshot) }
                .onFailure { log("剪贴板历史落盘失败: ${it.message}") }
        }
    }

    private fun writeHistory(list: List<ClipboardItem>) {
        val arr = JSONArray()
        list.forEach { item ->
            arr.put(
                JSONObject().apply {
                    put("id", item.id)
                    put("kind", if (item.kind == ClipboardItem.Kind.IMAGE) "image" else "text")
                    if (item.kind == ClipboardItem.Kind.TEXT) put("text", item.text ?: "")
                    put("width", item.width)
                    put("height", item.height)
                    put("byteSize", item.byteSize)
                    put("receivedAt", item.receivedAtMs)
                    // 图片只存文件名（目录=filesDir/clipboard，路径前缀随安装/备份变化不可持久化）
                    put("imageName", item.imagePath?.let { File(it).name } ?: "")
                }
            )
        }
        val root = JSONObject().apply {
            put("version", HISTORY_VERSION)
            put("items", arr)
        }
        val file = File(context.filesDir, HISTORY_FILE)
        file.writeText(root.toString())
    }

    /** 启动载入：版本不符/解析失败=空历史（剪贴板历史是便利功能，不做严格迁移）；清理孤儿图片。 */
    private fun loadHistory() {
        ioExecutor.execute {
            val loaded = runCatching { readHistory() }.getOrElse {
                log("剪贴板历史读取失败（按空历史处理）: ${it.message}")
                emptyList()
            }
            // 孤儿图片清理（条目已被裁剪/文件丢失）
            runCatching {
                val keep = loaded.mapNotNull { it.imagePath }.map { File(it).name }.toSet()
                imageDir.listFiles()?.forEach { f ->
                    if (f.name !in keep) {
                        f.delete()
                    }
                }
            }
            mainHandler.post {
                items.clear()
                items.addAll(loaded)
                if (loaded.isNotEmpty()) log("剪贴板历史已恢复 ${loaded.size} 条")
            }
        }
    }

    private fun readHistory(): List<ClipboardItem> {
        val file = File(context.filesDir, HISTORY_FILE)
        if (!file.exists()) return emptyList()
        val root = JSONObject(file.readText())
        if (root.optInt("version", 0) != HISTORY_VERSION) return emptyList()
        val arr = root.optJSONArray("items") ?: return emptyList()
        val out = mutableListOf<ClipboardItem>()
        for (i in 0 until arr.length()) {
            val o = arr.optJSONObject(i) ?: continue
            val kind = if (o.optString("kind") == "image") ClipboardItem.Kind.IMAGE else ClipboardItem.Kind.TEXT
            val imageName = o.optString("imageName", "")
            val imagePath = if (kind == ClipboardItem.Kind.IMAGE && imageName.isNotEmpty()) {
                File(imageDir, imageName).takeIf { it.exists() }?.absolutePath
            } else null
            // 图片文件丢失的条目直接跳过（避免列表里出现打不开的条目）
            if (kind == ClipboardItem.Kind.IMAGE && imagePath == null) continue
            out.add(
                ClipboardItem(
                    id = o.optLong("id"),
                    kind = kind,
                    text = if (kind == ClipboardItem.Kind.TEXT) o.optString("text", "") else null,
                    imagePath = imagePath,
                    width = o.optInt("width"),
                    height = o.optInt("height"),
                    byteSize = o.optInt("byteSize"),
                    receivedAtMs = o.optLong("receivedAt"),
                )
            )
        }
        return normalizeIds(out.take(ClipboardHistoryOps.MAX_ITEMS))
    }

    /**
     * 载入时重分配条目 id（新→旧 = n..1），保证全历史唯一。
     * 必要性：0.30.0 早期构建把 PC 图片消息 id 直接当条目 id，与文本本地自增 id 撞车
     * （LazyColumn key 重复直接崩进程）；此处做一次幂等归一化，任何来源的历史都变安全。
     */
    private fun normalizeIds(list: List<ClipboardItem>): List<ClipboardItem> {
        if (list.isEmpty()) return list
        val ids = list.map { it.id }
        if (ids.size == ids.toSet().size && ids.all { it > 0 }) return list // 已唯一，保持原值
        val n = list.size
        return list.mapIndexed { index, item -> item.copy(id = (n - index).toLong()) }
    }

    /**
     * 组装页面状态快照（MainActivity 组合期读取）。
     * 对端能力/连接状态由 MainActivity 按 peerCaps + channel 覆盖（此处给本机侧默认值）。
     */
    fun uiState(): ClipboardUiState {
        val enabled = enabledProvider()
        return ClipboardUiState(
            items = items.toList(),
            receiving = receiving.value,
            enabled = enabled,
            peerTextSupported = true,
            peerImageSupported = true,
            pasting = pasting.value,
        )
    }

    // ================================================================ 手动动作

    /** 点文本条目：写入系统剪贴板（失败记日志，不抛）。 */
    fun copyTextToClipboard(item: ClipboardItem) {
        val text = item.text ?: return
        try {
            val cm = context.getSystemService(Context.CLIPBOARD_SERVICE) as android.content.ClipboardManager
            cm.setPrimaryClip(android.content.ClipData.newPlainText("SimpleTouch", text))
            log("已复制到手机剪贴板（${text.length} 字符）")
        } catch (e: Exception) {
            log("复制到手机剪贴板失败: ${e.message}")
        }
    }

    /**
     * 点图片条目：保存到相册 Pictures/SimpleTouch。
     * API 29+ 走 MediaStore（免存储权限）；API 28 需 WRITE_EXTERNAL_STORAGE（由 Activity 申请后调用）。
     *
     * @param onResult 主线程回调（成功=相册路径/失败=原因），供 UI 提示
     */
    fun saveImageToGallery(item: ClipboardItem, onResult: (Boolean, String) -> Unit) {
        val path = item.imagePath
        if (path == null || !File(path).exists()) {
            onResult(false, "图片文件不存在")
            return
        }
        ioExecutor.execute {
            val ok: Boolean
            val detail: String
            try {
                if (Build.VERSION.SDK_INT >= 29) {
                    val name = "SimpleTouch_clip_${item.id}_${System.currentTimeMillis()}.png"
                    val values = ContentValues().apply {
                        put(MediaStore.MediaColumns.DISPLAY_NAME, name)
                        put(MediaStore.MediaColumns.MIME_TYPE, "image/png")
                        put(MediaStore.MediaColumns.RELATIVE_PATH, "${Environment.DIRECTORY_PICTURES}/SimpleTouch")
                        put(MediaStore.MediaColumns.IS_PENDING, 1)
                    }
                    val resolver = context.contentResolver
                    val uri = resolver.insert(MediaStore.Images.Media.EXTERNAL_CONTENT_URI, values)
                        ?: throw IOException("MediaStore 条目创建失败")
                    resolver.openOutputStream(uri)?.use { out ->
                        File(path).inputStream().use { it.copyTo(out) }
                    } ?: throw IOException("输出流打开失败")
                    resolver.update(
                        uri,
                        ContentValues().apply { put(MediaStore.MediaColumns.IS_PENDING, 0) },
                        null, null,
                    )
                    ok = true
                    detail = "已保存到相册 Pictures/SimpleTouch"
                } else {
                    @Suppress("DEPRECATION")
                    val dir = File(
                        Environment.getExternalStoragePublicDirectory(Environment.DIRECTORY_PICTURES),
                        "SimpleTouch",
                    )
                    dir.mkdirs()
                    val target = uniqueFile(dir, "SimpleTouch_clip_${item.id}.png")
                    File(path).copyTo(target)
                    MediaScannerConnection.scanFile(
                        context, arrayOf(target.absolutePath), arrayOf("image/png"), null,
                    )
                    ok = true
                    detail = "已保存到 ${target.absolutePath}"
                }
            } catch (e: Exception) {
                onResult(false, "保存失败: ${e.message}")
                log("保存图片到相册失败: ${e.message}")
                return@execute
            }
            log(detail)
            onResult(ok, detail)
        }
    }

    /** 查看条目对应的图片文件（E2E/调试用）。 */
    fun imageFileOf(item: ClipboardItem): File? = item.imagePath?.let { File(it).takeIf { f -> f.exists() } }

    private fun uniqueFile(dir: File, name: String): File {
        var candidate = File(dir, name)
        if (!candidate.exists()) return candidate
        val base = name.substringBeforeLast('.')
        val ext = name.substringAfterLast('.', "png")
        var n = 1
        while (candidate.exists()) {
            candidate = File(dir, "$base ($n).$ext")
            n++
        }
        return candidate
    }
}
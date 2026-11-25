package com.simpletouch.app

import android.content.ContentValues
import android.content.Context
import android.net.Uri
import android.os.Build
import android.os.Environment
import android.os.Handler
import android.provider.MediaStore
import android.provider.OpenableColumns
import androidx.annotation.RequiresApi
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import com.simpletouch.feature.files.FileTransferRecord
import com.simpletouch.feature.files.FileTransferUi
import com.simpletouch.protocol.FileNames
import com.simpletouch.protocol.ProtocolConsts
import com.simpletouch.protocol.StMessage
import java.io.BufferedOutputStream
import java.io.File
import java.io.FileOutputStream
import java.io.IOException
import java.io.OutputStream
import java.security.MessageDigest
import java.util.concurrent.CountDownLatch
import java.util.concurrent.Executors
import java.util.concurrent.TimeUnit
import java.util.concurrent.TimeoutException
import java.util.concurrent.atomic.AtomicInteger

/**
 * 0.8.0 文件互传控制器（协议 v1.2 FILE_*，docs/protocol.md §4）。
 *
 * 线程模型（与 RfcommServer 的 Executors+阻塞写惯例一致，不引入协程）：
 * - FILE_* 帧由 SessionController.onFrame 委托到 [handleFrame]（BT 读循环线程）；
 * - 发送在独立 "simpletouch-file-send" 线程：直调 LinkConnection.send（阻塞写=天然背压），
 *   **绝不走 LinkInputChannel 的 UNLIMITED 事件队列**（M4 ANR 教训）；
 * - 接收落盘在 BT 读线程内联小缓冲写（同 PC 端 FileTransferManager），准备/收尾在单线程 ioExecutor；
 * - UI 状态一律经 mainHandler 更新（Compose State），进度按 32KB 节流。
 *
 * 接收：**自动接收**（0.8.0 产品决策，双端一致）→ 存入系统下载（API 29+ MediaStore IS_PENDING，
 * API 28 回退应用外部目录）→ 边写边算 SHA-256 → 与 OFFER 摘要比对 → RESULT。
 * 终态统一进 [history]（互传历史，进程内保留最近 50 条，最新在前）。
 * 断线 [abort] 重置全部状态并丢弃半成品（协议 §4 清理规则）。
 */
class FileTransferController(
    private val context: Context,
    private val mainHandler: Handler,
    private val log: (String) -> Unit,
    /** 经 SessionController 的当前 RfcommServer 发送；返回 false=链路不可用。 */
    private val send: (StMessage) -> Boolean,
) {

    companion object {
        private const val OFFER_TIMEOUT_MS = 5_000L
        private const val RESULT_TIMEOUT_MS = 30_000L
        private const val PROGRESS_GRANULARITY = 32 * 1024L
        private const val IO_BUFFER = 64 * 1024
        private const val MAX_HISTORY = 50
    }

    /** 当前/最近一次传输状态（双向共用）。 */
    val transfer = mutableStateOf<FileTransferUi?>(null)

    /** 互传历史（终态记录，最新在前；进程内保留）。 */
    val history = mutableStateListOf<FileTransferRecord>()

    private val ioExecutor = Executors.newSingleThreadExecutor { Thread(it, "simpletouch-file-io") }
    private val nextTid = AtomicInteger(1)

    init {
        // 0.8.0 自愈：进程被杀时接收半成品无法清理（优雅断线已覆盖），
        // 启动时兜底删除本应用遗留的 IS_PENDING 条目（pending 仅属主可见，不影响他应用）
        if (Build.VERSION.SDK_INT >= 29) {
            ioExecutor.execute {
                try {
                    val resolver = context.contentResolver
                    resolver.query(
                        MediaStore.Downloads.EXTERNAL_CONTENT_URI,
                        arrayOf(MediaStore.MediaColumns._ID),
                        "${MediaStore.MediaColumns.IS_PENDING} = 1", null, null,
                    )?.use { c ->
                        while (c.moveToNext()) {
                            val uri = android.content.ContentUris.withAppendedId(
                                MediaStore.Downloads.EXTERNAL_CONTENT_URI, c.getLong(0),
                            )
                            resolver.delete(uri, null, null)
                            log("清理上次残留的待定下载条目: $uri")
                        }
                    }
                } catch (e: Exception) {
                    log("残留待定条目清理失败: ${e.message}")
                }
            }
        }
    }

    // ---- 发送方向（sendThread 私有可见；跨线程字段 volatile）----
    private var sendThread: Thread? = null
    @Volatile private var activeTid = 0
    @Volatile private var cancelledLocally = false
    @Volatile private var cancelledByPeer = false
    /** 非空=断线/停止导致的终止（终态按 FAILED 呈现，而非 CANCELLED）。 */
    @Volatile private var abortReason: String? = null
    @Volatile private var acceptResult = -1
    @Volatile private var resultCode = -1
    @Volatile private var acceptLatch: CountDownLatch? = null
    @Volatile private var resultLatch: CountDownLatch? = null

    // ---- 接收方向（ioExecutor 赋值，BT 读线程消费；volatile 保证可见）----
    @Volatile private var recvState: RecvState? = null

    private class RecvState(
        val tid: Int,
        val displayName: String,
        val total: Long,
        val sha: ByteArray,
        val out: OutputStream,
        val digest: MessageDigest,
        val mediaUri: Uri?,   // API 29+：MediaStore 待定条目
        val tempFile: File?,  // API 28：.stpart 半成品
        val finalFile: File?, // API 28：最终落盘文件
    ) {
        var done = 0L
        var lastReported = 0L
    }

    private class Cancelled(val userMessage: String) : Exception(userMessage)

    // ================================================================ 发送方向

    /** 发送所选文件（SAF Uri）。已有传输时忽略并记日志。 */
    fun sendFile(uri: Uri) {
        synchronized(this) {
            if (sendThread?.isAlive == true || recvState != null) {
                log("文件发送被忽略：已有传输进行中")
                return
            }
            cancelledLocally = false
            cancelledByPeer = false
            abortReason = null
        }
        val thread = Thread { runSend(uri) }
        thread.name = "simpletouch-file-send"
        sendThread = thread
        thread.start()
    }

    private fun runSend(uri: Uri) {
        val tid = nextTid.getAndIncrement() and 0xFF
        var name = "file"
        var size = 0L
        var done = 0L
        try {
            val resolver = context.contentResolver
            name = FileNames.sanitize(queryDisplayName(uri))

            // 第一遍：SHA-256 + 精确字节数（Uri 的 SIZE 列可能为空，计数最可靠）
            val digest = MessageDigest.getInstance("SHA-256")
            resolver.openInputStream(uri)?.use { ins ->
                val buf = ByteArray(IO_BUFFER)
                while (true) {
                    val n = ins.read(buf)
                    if (n < 0) break
                    digest.update(buf, 0, n)
                    size += n
                }
            } ?: throw IOException("无法打开所选文件")
            val sha = digest.digest()

            synchronized(this) {
                activeTid = tid
                acceptResult = -1
                resultCode = -1
                acceptLatch = CountDownLatch(1)
                resultLatch = CountDownLatch(1)
            }
            val waitAccept = acceptLatch ?: throw IOException("内部状态异常")
            val waitResult = resultLatch ?: throw IOException("内部状态异常")
            postUi { transfer.value = FileTransferUi(FileTransferUi.Direction.SEND, name, size, 0, FileTransferUi.State.WAITING_ACCEPT) }
            log("FILE 发送: $name（${size} 字节），等待 PC 应答…")
            if (!send(StMessage.FileOffer(tid, name, size, sha)))
                throw IOException("OFFER 发送失败（链路已断开）")

            if (!waitAccept.await(OFFER_TIMEOUT_MS, TimeUnit.MILLISECONDS))
                throw TimeoutException("等待 PC 应答超时")
            when {
                cancelledByPeer -> throw Cancelled("对端取消")
                cancelledLocally -> throw Cancelled("本端取消")
                acceptResult == ProtocolConsts.FileTransfer.AcceptResult.ACCEPTED -> Unit
                acceptResult == ProtocolConsts.FileTransfer.AcceptResult.BUSY -> throw IOException("PC 端忙（已有传输）")
                else -> throw IOException("PC 端拒绝接收")
            }

            postUi { transfer.value = FileTransferUi(FileTransferUi.Direction.SEND, name, size, 0, FileTransferUi.State.ACTIVE) }

            // 第二遍：流式数据块（阻塞写=背压；不进 InputChannel 队列）
            resolver.openInputStream(uri)?.use { ins ->
                val buf = ByteArray(ProtocolConsts.FileTransfer.MAX_CHUNK_DATA_BYTES)
                var lastReported = 0L
                while (true) {
                    if (cancelledByPeer) throw Cancelled("对端取消")
                    if (cancelledLocally) throw Cancelled("本端取消")
                    val n = ins.read(buf)
                    if (n < 0) break
                    if (n == 0) continue
                    if (!send(StMessage.FileData(tid, buf.copyOf(n))))
                        throw IOException("链路已断开")
                    done += n
                    if (done / PROGRESS_GRANULARITY != lastReported / PROGRESS_GRANULARITY || done == size) {
                        lastReported = done
                        postUi { transfer.value = FileTransferUi(FileTransferUi.Direction.SEND, name, size, done, FileTransferUi.State.ACTIVE) }
                    }
                }
            } ?: throw IOException("无法打开所选文件")
            log("FILE 数据发送完成（$done 字节），等待校验结果…")

            if (!waitResult.await(RESULT_TIMEOUT_MS, TimeUnit.MILLISECONDS))
                throw TimeoutException("等待传输结果超时")
            if (cancelledByPeer) throw Cancelled("对端取消")
            if (cancelledLocally) throw Cancelled("本端取消")

            if (resultCode == ProtocolConsts.FileTransfer.ResultCode.OK) {
                finish(FileTransferUi.Direction.SEND, name, size, done, FileTransferUi.State.COMPLETED)
                log("FILE 发送完成: $name ✓")
            } else {
                val why = resultText(resultCode)
                finish(FileTransferUi.Direction.SEND, name, size, done, FileTransferUi.State.FAILED, why)
                log("FILE 发送失败: $name — $why")
            }
        } catch (e: Cancelled) {
            if (abortReason != null) {
                finish(FileTransferUi.Direction.SEND, name, size, done, FileTransferUi.State.FAILED, abortReason)
            } else {
                finish(FileTransferUi.Direction.SEND, name, size, done, FileTransferUi.State.CANCELLED, e.userMessage)
                log("FILE 发送取消: $name — ${e.userMessage}")
            }
        } catch (e: Exception) {
            finish(FileTransferUi.Direction.SEND, name, size, done, FileTransferUi.State.FAILED, e.message ?: "发送失败")
            log("FILE 发送失败: $name — ${e.message}")
        } finally {
            synchronized(this) {
                if (activeTid == tid) activeTid = 0
                acceptLatch = null
                resultLatch = null
            }
        }
    }

    // ================================================================ 接收方向

    private fun onOffer(msg: StMessage.FileOffer) {
        synchronized(this) {
            if (sendThread?.isAlive == true || recvState != null) {
                log("FILE_OFFER 被拒：已有传输进行中")
                send(StMessage.FileAccept(msg.tid, ProtocolConsts.FileTransfer.AcceptResult.BUSY))
                return
            }
        }
        if (msg.size < 0 || msg.sha256.size != ProtocolConsts.FileTransfer.SHA256_BYTES) {
            log("FILE_OFFER 元数据非法，拒绝")
            send(StMessage.FileAccept(msg.tid, ProtocolConsts.FileTransfer.AcceptResult.DECLINED))
            return
        }
        log("FILE_OFFER ← PC: ${msg.name}（${msg.size} 字节）→ 自动接收")
        ioExecutor.execute {
            val st = try {
                beginReceive(msg.tid, msg.name, msg.size, msg.sha256)
            } catch (e: Exception) {
                log("接收准备失败: ${e.message}")
                send(StMessage.FileAccept(msg.tid, ProtocolConsts.FileTransfer.AcceptResult.DECLINED))
                return@execute
            }
            if (recvState != null) { // 竞态兜底：此刻不应有其他接收
                discardReceive(st)
                send(StMessage.FileAccept(msg.tid, ProtocolConsts.FileTransfer.AcceptResult.DECLINED))
                return@execute
            }
            recvState = st
            send(StMessage.FileAccept(msg.tid, ProtocolConsts.FileTransfer.AcceptResult.ACCEPTED))
            postUi { transfer.value = FileTransferUi(FileTransferUi.Direction.RECEIVE, st.displayName, st.total, 0, FileTransferUi.State.ACTIVE) }
            log("已自动接收: ${st.displayName} → 系统下载目录")
            if (st.total == 0L) completeReceive(st) // 空文件：DATA 流不会到来
        }
    }

    private fun onData(msg: StMessage.FileData) {
        val st = recvState
        if (st == null || st.tid != msg.tid) {
            log("FILE_DATA tid=${msg.tid} 无匹配接收，忽略")
            return
        }
        try {
            st.out.write(msg.data)
            st.digest.update(msg.data)
            st.done += msg.data.size
        } catch (e: Exception) {
            failReceive(st, "写入失败: ${e.message}")
            send(StMessage.FileCancel(st.tid, ProtocolConsts.FileTransfer.CancelReason.RECEIVER_ERROR))
            return
        }
        if (st.done > st.total) {
            // 对端实际内容与 OFFER.size 不符：按协议回 RESULT(SizeMismatch) 并丢弃半成品
            recvState = null
            try { st.out.close() } catch (_: Exception) {}
            discardReceive(st)
            send(StMessage.FileResult(st.tid, ProtocolConsts.FileTransfer.ResultCode.SIZE_MISMATCH))
            finish(FileTransferUi.Direction.RECEIVE, st.displayName, st.total, st.done, FileTransferUi.State.FAILED, "大小不符，文件已丢弃")
            log("FILE 数据超长: ${st.displayName}（${st.done} > ${st.total}），已丢弃")
            return
        }
        if (st.done / PROGRESS_GRANULARITY != st.lastReported / PROGRESS_GRANULARITY || st.done == st.total) {
            st.lastReported = st.done
            postUi { transfer.value = FileTransferUi(FileTransferUi.Direction.RECEIVE, st.displayName, st.total, st.done, FileTransferUi.State.ACTIVE) }
        }
        if (st.done == st.total) completeReceive(st)
    }

    private fun completeReceive(st: RecvState) {
        try { st.out.flush() } catch (_: Exception) {}
        try { st.out.close() } catch (_: Exception) {}
        val ok = st.digest.digest().contentEquals(st.sha)
        recvState = null
        send(StMessage.FileResult(st.tid, if (ok) ProtocolConsts.FileTransfer.ResultCode.OK else ProtocolConsts.FileTransfer.ResultCode.HASH_MISMATCH))
        if (ok) {
            finalizeReceive(st)
            finish(FileTransferUi.Direction.RECEIVE, st.displayName, st.total, st.done, FileTransferUi.State.COMPLETED)
            log("FILE 接收完成: ${st.displayName} ✓（${st.done} 字节）")
        } else {
            discardReceive(st)
            finish(FileTransferUi.Direction.RECEIVE, st.displayName, st.total, st.done, FileTransferUi.State.FAILED, "哈希不一致，文件已丢弃")
            log("FILE 接收校验失败: ${st.displayName}（哈希不一致）")
        }
    }

    private fun failReceive(st: RecvState, error: String) {
        recvState = null
        try { st.out.close() } catch (_: Exception) {}
        discardReceive(st)
        finish(FileTransferUi.Direction.RECEIVE, st.displayName, st.total, st.done, FileTransferUi.State.FAILED, error)
        log("FILE 接收失败: ${st.displayName} — $error")
    }

    @RequiresApi(Build.VERSION_CODES.Q)
    private fun beginReceive29(tid: Int, displayName: String, size: Long, sha: ByteArray, digest: MessageDigest): RecvState {
        val resolver = context.contentResolver
        val unique = uniqueDownloadName(displayName)
        val values = ContentValues().apply {
            put(MediaStore.MediaColumns.DISPLAY_NAME, unique)
            put(MediaStore.MediaColumns.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS)
            put(MediaStore.MediaColumns.IS_PENDING, 1)
        }
        val uri = resolver.insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, values)
            ?: throw IOException("MediaStore 条目创建失败")
        val out = resolver.openOutputStream(uri)?.let { BufferedOutputStream(it, IO_BUFFER) }
            ?: throw IOException("输出流打开失败")
        return RecvState(tid, unique, size, sha, out, digest, mediaUri = uri, tempFile = null, finalFile = null)
    }

    private fun beginReceive(tid: Int, rawName: String, size: Long, sha: ByteArray): RecvState {
        val displayName = FileNames.sanitize(rawName)
        val digest = MessageDigest.getInstance("SHA-256")
        return if (Build.VERSION.SDK_INT >= 29) {
            beginReceive29(tid, displayName, size, sha, digest)
        } else {
            val dir = context.getExternalFilesDir(Environment.DIRECTORY_DOWNLOADS) ?: File(context.filesDir, "Download")
            dir.mkdirs()
            val final = uniqueFile(dir, displayName)
            val temp = File(dir, final.name + ".stpart")
            val out = BufferedOutputStream(FileOutputStream(temp), IO_BUFFER)
            RecvState(tid, final.name, size, sha, out, digest, mediaUri = null, tempFile = temp, finalFile = final)
        }
    }

    private fun finalizeReceive(st: RecvState) {
        if (st.mediaUri != null && Build.VERSION.SDK_INT >= 29) {
            val values = ContentValues().apply { put(MediaStore.MediaColumns.IS_PENDING, 0) }
            context.contentResolver.update(st.mediaUri, values, null, null)
        } else {
            val ok = st.tempFile?.renameTo(st.finalFile) ?: false
            if (!ok) log("半成品改名失败: ${st.tempFile?.name}")
        }
    }

    private fun discardReceive(st: RecvState) {
        try {
            if (st.mediaUri != null && Build.VERSION.SDK_INT >= 29) {
                context.contentResolver.delete(st.mediaUri, null, null)
            }
            st.tempFile?.delete()
        } catch (e: Exception) {
            log("半成品清理失败: ${e.message}")
        }
    }

    // ================================================================ 帧入口

    /** SessionController.onFrame 的 FILE_* 委托入口（BT 读循环线程）。 */
    fun handleFrame(message: StMessage) {
        when (message) {
            is StMessage.FileOffer -> onOffer(message)
            is StMessage.FileAccept -> {
                synchronized(this) {
                    if (message.tid != activeTid) return
                    acceptResult = message.result
                }
                acceptLatch?.countDown()
            }
            is StMessage.FileData -> onData(message)
            is StMessage.FileCancel -> onCancel(message)
            is StMessage.FileResult -> {
                synchronized(this) {
                    if (message.tid != activeTid) return
                    resultCode = message.result
                }
                resultLatch?.countDown()
            }
            else -> Unit
        }
    }

    private fun onCancel(msg: StMessage.FileCancel) {
        recvState?.takeIf { it.tid == msg.tid }?.let { st ->
            recvState = null
            try { st.out.close() } catch (_: Exception) {}
            discardReceive(st)
            finish(FileTransferUi.Direction.RECEIVE, st.displayName, st.total, st.done, FileTransferUi.State.CANCELLED, "对端取消")
            log("FILE 接收被对端取消: ${st.displayName}")
            return
        }
        synchronized(this) {
            if (msg.tid == activeTid) {
                cancelledByPeer = true
                acceptLatch?.countDown()
                resultLatch?.countDown()
            }
        }
    }

    // ================================================================ 用户操作 / 生命周期

    /** 取消当前传输（双向）。 */
    fun cancelTransfer() {
        val st = recvState
        if (st != null) {
            send(StMessage.FileCancel(st.tid, ProtocolConsts.FileTransfer.CancelReason.USER_CANCEL))
            recvState = null
            try { st.out.close() } catch (_: Exception) {}
            discardReceive(st)
            finish(FileTransferUi.Direction.RECEIVE, st.displayName, st.total, st.done, FileTransferUi.State.CANCELLED, "本端取消")
            log("已取消接收: ${st.displayName}")
            return
        }
        val tid = activeTid
        if (tid > 0 && sendThread?.isAlive == true) {
            cancelledLocally = true
            send(StMessage.FileCancel(tid, ProtocolConsts.FileTransfer.CancelReason.USER_CANCEL))
            acceptLatch?.countDown()
            resultLatch?.countDown()
            // 发送线程在下一个 chunk 边界自行退出并落 CANCELLED 状态
        }
    }

    /** 断线/停止：重置全部状态并丢弃半成品（协议 §4 清理规则）。 */
    fun abort(reason: String) {
        abortReason = reason
        cancelledByPeer = true
        acceptLatch?.countDown()
        resultLatch?.countDown()
        recvState?.let { st ->
            recvState = null
            try { st.out.close() } catch (_: Exception) {}
            discardReceive(st)
            finish(FileTransferUi.Direction.RECEIVE, st.displayName, st.total, st.done, FileTransferUi.State.FAILED, reason)
        }
        log("文件传输中止: $reason")
    }

    // ================================================================ 工具

    /** 终态统一出口：更新当前传输卡片 + 追加互传历史（最新在前，封顶 MAX_HISTORY）。主线程执行。 */
    private fun finish(
        direction: FileTransferUi.Direction,
        name: String,
        total: Long,
        done: Long,
        state: FileTransferUi.State,
        error: String? = null,
    ) {
        postUi {
            transfer.value = FileTransferUi(direction, name, total, done, state, error)
            history.add(0, FileTransferRecord(direction, name, total, state, error, System.currentTimeMillis()))
            while (history.size > MAX_HISTORY) history.removeAt(history.size - 1)
        }
    }

    private fun postUi(block: () -> Unit) = mainHandler.post(block)

    private fun queryDisplayName(uri: Uri): String {
        try {
            context.contentResolver.query(
                uri, arrayOf(OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE), null, null, null,
            )?.use { c ->
                if (c.moveToFirst()) {
                    val name = c.getString(0)
                    if (!name.isNullOrBlank()) return name
                }
            }
        } catch (_: Exception) { /* 元数据不可得时退回路径段 */ }
        return uri.lastPathSegment ?: "file"
    }

    /** 下载目录重名避让（MediaStore 查询可见条目；重名追加 " (n)"）。仅 API 29+ 调用。 */
    @RequiresApi(Build.VERSION_CODES.Q)
    private fun uniqueDownloadName(name: String): String {
        val resolver = context.contentResolver
        val dot = name.lastIndexOf('.')
        val stem = if (dot > 0) name.substring(0, dot) else name
        val ext = if (dot > 0) name.substring(dot) else ""
        var candidate = name
        for (i in 1 until 1000) {
            val exists = try {
                resolver.query(
                    MediaStore.Downloads.EXTERNAL_CONTENT_URI,
                    arrayOf(MediaStore.MediaColumns._ID),
                    "${MediaStore.MediaColumns.DISPLAY_NAME} = ?",
                    arrayOf(candidate), null,
                )?.use { it.count > 0 } ?: false
            } catch (_: Exception) {
                false
            }
            if (!exists) return candidate
            candidate = "$stem ($i)$ext"
        }
        return "$stem (${System.currentTimeMillis()})$ext"
    }

    private fun uniqueFile(dir: File, name: String): File {
        var candidate = File(dir, name)
        if (!candidate.exists()) return candidate
        val dot = name.lastIndexOf('.')
        val stem = if (dot > 0) name.substring(0, dot) else name
        val ext = if (dot > 0) name.substring(dot) else ""
        for (i in 1 until 1000) {
            candidate = File(dir, "$stem ($i)$ext")
            if (!candidate.exists()) return candidate
        }
        return File(dir, "$stem (${System.currentTimeMillis()})$ext")
    }

    private fun resultText(code: Int): String = when (code) {
        ProtocolConsts.FileTransfer.ResultCode.OK -> "校验通过"
        ProtocolConsts.FileTransfer.ResultCode.HASH_MISMATCH -> "哈希不一致"
        ProtocolConsts.FileTransfer.ResultCode.SIZE_MISMATCH -> "大小不符"
        ProtocolConsts.FileTransfer.ResultCode.IO_ERROR -> "PC 端写入失败"
        else -> "未知结果 $code"
    }
}

package com.fennectools.core.attachments

import android.content.ContentUris
import android.content.ContentValues
import android.content.Context
import android.net.Uri
import android.os.Build
import android.os.Environment
import android.provider.MediaStore
import android.provider.OpenableColumns
import androidx.annotation.RequiresApi
import com.fennectools.core.protocol.FileNames
import com.fennectools.core.protocol.ProtocolConsts
import com.fennectools.core.protocol.FtMessage
import java.io.BufferedOutputStream
import java.io.File
import java.io.FileOutputStream
import java.io.IOException
import java.io.OutputStream
import java.security.MessageDigest
import java.util.ArrayDeque
import java.util.concurrent.CopyOnWriteArrayList
import java.util.concurrent.CountDownLatch
import java.util.concurrent.Executors
import java.util.concurrent.TimeUnit
import java.util.concurrent.TimeoutException
import java.util.concurrent.atomic.AtomicInteger

/**
 * 通用附件引擎（协议 v2.0 MSG_FILE_*）。聊天附件与共享文件夹下载共用同一 FIFO 队列
 * （最多 8）与单传输状态机；通过 [offerPolicy] 决定入站 OFFER 是否接受（聊天侧在此落库）。
 *
 * 线程模型（沿用 0.8.0 惯例，不引入协程）：
 * - 帧入口 [handleFrame] 在 BT 读线程；
 * - 发送在独立线程，直调 [send]（阻塞写=天然背压，绝不进 InputChannel 队列）；
 * - 接收落盘在 BT 读线程内联小缓冲，准备/收尾在单线程 ioExecutor；
 * - 事件经 [addListener] 分发，监听方自行切主线程。
 */
class AttachmentTransferService(
    private val context: Context,
    private val send: (FtMessage) -> Boolean,
    private val log: (String) -> Unit,
    private val offerPolicy: (AttachmentOffer) -> Int = {
        ProtocolConsts.Attachment.AcceptResult.ACCEPTED
    },
) {
    companion object {
        private const val MAX_QUEUE = 8
        private const val OFFER_TIMEOUT_MS = 5_000L
        private const val RESULT_TIMEOUT_MS = 30_000L
        private const val PROGRESS_GRANULARITY = 32 * 1024L
        private const val IO_BUFFER = 64 * 1024
    }

    private val lock = Any()
    private val ioExecutor = Executors.newSingleThreadExecutor { Thread(it, "simpletouch-attach-io") }
    private val nextTid = AtomicInteger(1)
    private val listeners = CopyOnWriteArrayList<(AttachmentEvent) -> Unit>()

    private val queue = ArrayDeque<AttachmentRequest>()
    private var sendThread: Thread? = null
    private var receivePreparing = false

    @Volatile private var activeTid = 0
    @Volatile private var activeRequest: AttachmentRequest? = null
    @Volatile private var cancelledLocally = false
    @Volatile private var cancelledByPeer = false
    @Volatile private var abortReason: String? = null
    @Volatile private var acceptResult = -1
    @Volatile private var resultCode = -1
    @Volatile private var acceptLatch: CountDownLatch? = null
    @Volatile private var resultLatch: CountDownLatch? = null

    @Volatile private var recvState: RecvState? = null

    private data class RecvState(
        val tid: Int,
        val messageId: Long,
        val purpose: Int,
        val caption: String,
        val displayName: String,
        val total: Long,
        val sha: ByteArray,
        val out: OutputStream,
        val digest: MessageDigest,
        val mediaUri: Uri?,
        val tempFile: File?,
        val finalFile: File?,
    ) {
        var done = 0L
        var lastReported = 0L
    }

    private class Cancelled(val userMessage: String) : Exception(userMessage)

    init {
        // 进程被杀时接收半成品无法清理，启动时兜底删除本应用遗留的 IS_PENDING 条目。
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
                            val uri = ContentUris.withAppendedId(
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
        } else {
            // API 28-：接收用 app 外置下载目录的 .stpart 临时文件，进程被杀后同样会残留。
            ioExecutor.execute {
                val dir = context.getExternalFilesDir(Environment.DIRECTORY_DOWNLOADS)
                    ?: File(context.filesDir, "Download")
                dir.listFiles { f -> f.isFile && f.name.endsWith(".stpart") }
                    ?.forEach { if (it.delete()) log("清理残留半成品: ${it.name}") }
            }
        }
    }

    fun addListener(listener: (AttachmentEvent) -> Unit) {
        listeners.addIfAbsent(listener)
    }

    fun removeListener(listener: (AttachmentEvent) -> Unit) {
        listeners.remove(listener)
    }

    val isBusy: Boolean
        get() = synchronized(lock) {
            receivePreparing || recvState != null || sendThread?.isAlive == true
        }

    val queuedCount: Int
        get() = synchronized(lock) { queue.size }

    /** 入队发送；队列满返回 false。可从 UI/BT 线程调用。 */
    fun enqueue(request: AttachmentRequest): Boolean {
        val displayName = FileNames.sanitize(queryDisplayName(request.uri))
        synchronized(lock) {
            if (queue.size >= MAX_QUEUE) return false
            queue.addLast(request)
        }
        emit(
            AttachmentEvent(
                direction = AttachmentDirection.SEND,
                transferId = 0,
                messageId = request.messageId,
                purpose = request.purpose,
                name = displayName,
                caption = request.caption,
                state = AttachmentState.QUEUED,
            ),
        )
        startNext()
        return true
    }

    /** 取消活动传输（队列项保留，按序继续）。 */
    fun cancelActive() {
        val st = recvState
        if (st != null) {
            // P0-7：取消接收必须关闭流并删除半成品（MediaStore IS_PENDING/.stpart），
            // 只改状态会让条目永久 pending、临时文件永久残留。
            try { st.out.close() } catch (_: Exception) {}
            discardReceive(st)
            send(FtMessage.MsgFileCancel(st.tid, ProtocolConsts.Attachment.CancelReason.USER_CANCEL))
            finishReceive(st, AttachmentState.CANCELLED, "本端取消")
            log("MSG_FILE 接收被本端取消: ${st.displayName}")
            return
        }
        val tid = activeTid
        if (tid != 0 && sendThread?.isAlive == true) {
            cancelledLocally = true
            send(FtMessage.MsgFileCancel(tid, ProtocolConsts.Attachment.CancelReason.USER_CANCEL))
            acceptLatch?.countDown()
            resultLatch?.countDown()
        }
    }

    /** 断线/停止：清空队列、取消活动项、丢弃半成品。 */
    fun abort(reason: String) {
        abortReason = reason
        cancelledByPeer = true
        acceptLatch?.countDown()
        resultLatch?.countDown()
        recvState?.let { st ->
            // P0-7：断线同样要关闭/删除接收半成品，不能只发 FAILED 事件。
            try { st.out.close() } catch (_: Exception) {}
            discardReceive(st)
            finishReceive(st, AttachmentState.FAILED, reason)
        }
        val dropped = synchronized(lock) {
            val copy = queue.toList()
            queue.clear()
            copy
        }
        for (request in dropped) {
            emit(
                AttachmentEvent(
                    direction = AttachmentDirection.SEND,
                    transferId = 0,
                    messageId = request.messageId,
                    purpose = request.purpose,
                    name = FileNames.sanitize(queryDisplayName(request.uri)),
                    caption = request.caption,
                    state = AttachmentState.FAILED,
                    error = reason,
                ),
            )
        }
        log("附件传输中止: $reason")
    }

    fun handleFrame(message: FtMessage) {
        when (message) {
            is FtMessage.MsgFileOffer -> onOffer(message)
            is FtMessage.MsgFileAccept -> {
                synchronized(lock) {
                    if (message.tid != activeTid) return
                    acceptResult = message.result
                }
                acceptLatch?.countDown()
            }
            is FtMessage.MsgFileData -> onData(message)
            is FtMessage.MsgFileCancel -> onCancel(message)
            is FtMessage.MsgFileResult -> {
                synchronized(lock) {
                    if (message.tid != activeTid) return
                    resultCode = message.result
                }
                resultLatch?.countDown()
            }
            else -> Unit
        }
    }

    // ================================================================ 发送方向

    private fun startNext() {
        val request: AttachmentRequest
        synchronized(lock) {
            if (receivePreparing || recvState != null || sendThread?.isAlive == true ||
                queue.isEmpty()
            ) {
                return
            }
            request = queue.removeFirst()
            val thread = Thread { runSend(request) }
            thread.name = "simpletouch-attach-send"
            sendThread = thread
            thread.start()
        }
    }

    private fun runSend(request: AttachmentRequest) {
        var tid = nextTid.getAndIncrement()
        if (tid == 0) tid = nextTid.getAndIncrement()
        var name = FileNames.sanitize(queryDisplayName(request.uri))
        var size = 0L
        var done = 0L
        var sha = ByteArray(0)
        // P0-7：每次发送开始复位上一次会话留下的取消/断线标志。service 是进程单例，
        // SessionController 每次断线都会 abort()；不复位会让之后所有发送在 ACCEPT 前直接失败。
        synchronized(lock) {
            cancelledLocally = false
            cancelledByPeer = false
            abortReason = null
            acceptResult = -1
            resultCode = -1
        }
        try {
            val resolver = context.contentResolver
            val digest = MessageDigest.getInstance("SHA-256")
            resolver.openInputStream(request.uri)?.use { ins ->
                val buf = ByteArray(IO_BUFFER)
                while (true) {
                    val n = ins.read(buf)
                    if (n < 0) break
                    digest.update(buf, 0, n)
                    size += n
                }
            } ?: throw IOException("无法打开所选文件")
            sha = digest.digest()

            synchronized(lock) {
                activeTid = tid
                activeRequest = request
                acceptResult = -1
                resultCode = -1
                acceptLatch = CountDownLatch(1)
                resultLatch = CountDownLatch(1)
            }
            val waitAccept = acceptLatch ?: throw IOException("内部状态异常")
            val waitResult = resultLatch ?: throw IOException("内部状态异常")

            emit(
                AttachmentEvent(
                    direction = AttachmentDirection.SEND,
                    transferId = tid,
                    messageId = request.messageId,
                    purpose = request.purpose,
                    name = name,
                    caption = request.caption,
                    sha256 = sha,
                    totalBytes = size,
                    state = AttachmentState.SENDING,
                ),
            )
            log("MSG_FILE 发送: $name（$size 字节），等待 PC 应答…")
            if (!send(
                    FtMessage.MsgFileOffer(
                        messageId = request.messageId,
                        tid = tid,
                        sentAtMs = System.currentTimeMillis(),
                        purpose = request.purpose,
                        name = name,
                        size = size,
                        sha256 = sha,
                        caption = request.caption,
                    ),
                )
            ) {
                throw IOException("OFFER 发送失败（链路已断开）")
            }
            emit(
                AttachmentEvent(
                    direction = AttachmentDirection.SEND,
                    transferId = tid,
                    messageId = request.messageId,
                    purpose = request.purpose,
                    name = name,
                    caption = request.caption,
                    sha256 = sha,
                    totalBytes = size,
                    state = AttachmentState.WAIT_ACCEPT,
                ),
            )

            if (!waitAccept.await(OFFER_TIMEOUT_MS, TimeUnit.MILLISECONDS)) {
                throw TimeoutException("等待 PC 应答超时")
            }
            when {
                cancelledByPeer -> throw Cancelled("对端取消")
                cancelledLocally -> throw Cancelled("本端取消")
                acceptResult == ProtocolConsts.Attachment.AcceptResult.ACCEPTED -> Unit
                acceptResult == ProtocolConsts.Attachment.AcceptResult.BUSY ->
                    throw IOException("PC 端忙（已有传输）")
                else -> throw IOException("PC 端拒绝接收")
            }

            emit(
                AttachmentEvent(
                    direction = AttachmentDirection.SEND,
                    transferId = tid,
                    messageId = request.messageId,
                    purpose = request.purpose,
                    name = name,
                    caption = request.caption,
                    sha256 = sha,
                    totalBytes = size,
                    state = AttachmentState.SENDING,
                ),
            )

            resolver.openInputStream(request.uri)?.use { ins ->
                val buf = ByteArray(ProtocolConsts.Attachment.MAX_CHUNK_DATA_BYTES)
                var lastReported = 0L
                while (true) {
                    if (cancelledByPeer) throw Cancelled("对端取消")
                    if (cancelledLocally) throw Cancelled("本端取消")
                    val n = ins.read(buf)
                    if (n < 0) break
                    if (n == 0) continue
                    if (!send(FtMessage.MsgFileData(tid, buf.copyOf(n)))) {
                        throw IOException("链路已断开")
                    }
                    done += n
                    if (done / PROGRESS_GRANULARITY != lastReported / PROGRESS_GRANULARITY ||
                        done == size
                    ) {
                        lastReported = done
                        emit(
                            AttachmentEvent(
                                direction = AttachmentDirection.SEND,
                                transferId = tid,
                                messageId = request.messageId,
                                purpose = request.purpose,
                                name = name,
                                caption = request.caption,
                                sha256 = sha,
                                totalBytes = size,
                                doneBytes = done,
                                state = AttachmentState.SENDING,
                            ),
                        )
                    }
                }
            } ?: throw IOException("无法打开所选文件")
            log("MSG_FILE 数据发送完成（$done 字节），等待校验结果…")

            if (!waitResult.await(RESULT_TIMEOUT_MS, TimeUnit.MILLISECONDS)) {
                throw TimeoutException("等待传输结果超时")
            }
            if (cancelledByPeer) throw Cancelled("对端取消")
            if (cancelledLocally) throw Cancelled("本端取消")

            if (resultCode == ProtocolConsts.Attachment.ResultCode.OK) {
                finishSend(request, tid, name, sha, size, done, AttachmentState.COMPLETED)
                log("MSG_FILE 发送完成: $name ✓")
            } else {
                val why = resultText(resultCode)
                finishSend(request, tid, name, sha, size, done, AttachmentState.FAILED, why)
                log("MSG_FILE 发送失败: $name — $why")
            }
        } catch (e: Cancelled) {
            val reason = abortReason
            if (reason != null) {
                finishSend(request, tid, name, sha, size, done, AttachmentState.FAILED, reason)
            } else {
                finishSend(
                    request, tid, name, sha, size, done, AttachmentState.CANCELLED,
                    e.userMessage,
                )
            }
        } catch (e: Exception) {
            finishSend(
                request, tid, name, sha, size, done, AttachmentState.FAILED,
                e.message ?: "发送失败",
            )
        } finally {
            synchronized(lock) {
                if (activeTid == tid) activeTid = 0
                activeRequest = null
                acceptLatch = null
                resultLatch = null
                if (sendThread === Thread.currentThread()) sendThread = null
            }
            startNext()
        }
    }

    private fun finishSend(
        request: AttachmentRequest,
        tid: Int,
        name: String,
        sha: ByteArray,
        total: Long,
        done: Long,
        state: AttachmentState,
        error: String = "",
    ) {
        emit(
            AttachmentEvent(
                direction = AttachmentDirection.SEND,
                transferId = tid,
                messageId = request.messageId,
                purpose = request.purpose,
                name = name,
                caption = request.caption,
                sha256 = sha,
                totalBytes = total,
                doneBytes = done,
                state = state,
                error = error,
            ),
        )
    }

    // ================================================================ 接收方向

    private fun onOffer(msg: FtMessage.MsgFileOffer) {
        synchronized(lock) {
            if (receivePreparing || sendThread?.isAlive == true || recvState != null) {
                log("MSG_FILE_OFFER 被拒：已有传输进行中")
                send(FtMessage.MsgFileAccept(msg.tid, ProtocolConsts.Attachment.AcceptResult.BUSY))
                return
            }
            if (msg.size < 0 || msg.sha256.size != ProtocolConsts.Attachment.SHA256_BYTES) {
                log("MSG_FILE_OFFER 元数据非法，拒绝")
                send(
                    FtMessage.MsgFileAccept(
                        msg.tid, ProtocolConsts.Attachment.AcceptResult.DECLINED,
                    ),
                )
                return
            }
            receivePreparing = true
        }

        val offer = AttachmentOffer(
            messageId = msg.messageId,
            tid = msg.tid,
            sentAtMs = msg.sentAtMs,
            purpose = msg.purpose,
            name = msg.name,
            size = msg.size,
            sha256 = msg.sha256,
            caption = msg.caption,
        )
        val decision = try {
            offerPolicy(offer)
        } catch (e: Exception) {
            log("OFFER 策略失败: ${e.message}")
            ProtocolConsts.Attachment.AcceptResult.DECLINED
        }
        if (decision != ProtocolConsts.Attachment.AcceptResult.ACCEPTED) {
            synchronized(lock) { receivePreparing = false }
            send(FtMessage.MsgFileAccept(msg.tid, decision))
            return
        }

        val purposeText = if (msg.purpose == ProtocolConsts.Attachment.PURPOSE_FOLDER_DOWNLOAD) {
            "共享文件夹下载"
        } else {
            "聊天附件"
        }
        log("MSG_FILE_OFFER ← PC: ${msg.name}（${msg.size} 字节，$purposeText）→ 自动接收")
        ioExecutor.execute {
            val st = try {
                beginReceive(offer)
            } catch (e: Exception) {
                log("接收准备失败: ${e.message}")
                synchronized(lock) { receivePreparing = false }
                send(
                    FtMessage.MsgFileAccept(
                        msg.tid, ProtocolConsts.Attachment.AcceptResult.DECLINED,
                    ),
                )
                emit(
                    AttachmentEvent(
                        direction = AttachmentDirection.RECEIVE,
                        transferId = msg.tid,
                        messageId = msg.messageId,
                        purpose = msg.purpose,
                        name = msg.name,
                        caption = msg.caption,
                        sha256 = msg.sha256,
                        totalBytes = msg.size,
                        state = AttachmentState.FAILED,
                        error = "接收准备失败",
                    ),
                )
                return@execute
            }
            synchronized(lock) {
                recvState = st
                receivePreparing = false
            }
            send(
                FtMessage.MsgFileAccept(msg.tid, ProtocolConsts.Attachment.AcceptResult.ACCEPTED),
            )
            emit(
                AttachmentEvent(
                    direction = AttachmentDirection.RECEIVE,
                    transferId = st.tid,
                    messageId = st.messageId,
                    purpose = st.purpose,
                    name = st.displayName,
                    caption = st.caption,
                    sha256 = st.sha,
                    totalBytes = st.total,
                    state = AttachmentState.RECEIVING,
                ),
            )
            log("已自动接收: ${st.displayName} → 系统下载目录")
            if (st.total == 0L) completeReceive(st)
        }
    }

    private fun onData(msg: FtMessage.MsgFileData) {
        val st = recvState
        if (st == null || st.tid != msg.tid) {
            log("MSG_FILE_DATA tid=${msg.tid} 无匹配接收，忽略")
            return
        }
        try {
            st.out.write(msg.data)
            st.digest.update(msg.data)
            st.done += msg.data.size
        } catch (e: Exception) {
            failReceive(st, "写入失败: ${e.message}", sendCancel = true)
            return
        }
        if (st.done > st.total) {
            recvState = null
            try { st.out.close() } catch (_: Exception) {}
            discardReceive(st)
            send(FtMessage.MsgFileResult(st.tid, ProtocolConsts.Attachment.ResultCode.SIZE_MISMATCH))
            emit(
                AttachmentEvent(
                    direction = AttachmentDirection.RECEIVE,
                    transferId = st.tid,
                    messageId = st.messageId,
                    purpose = st.purpose,
                    name = st.displayName,
                    caption = st.caption,
                    sha256 = st.sha,
                    totalBytes = st.total,
                    doneBytes = st.done,
                    state = AttachmentState.FAILED,
                    error = "大小不符，文件已丢弃",
                ),
            )
            log("MSG_FILE 数据超长: ${st.displayName}（${st.done} > ${st.total}），已丢弃")
            startNext()
            return
        }
        if (st.done / PROGRESS_GRANULARITY != st.lastReported / PROGRESS_GRANULARITY ||
            st.done == st.total
        ) {
            st.lastReported = st.done
            emit(
                AttachmentEvent(
                    direction = AttachmentDirection.RECEIVE,
                    transferId = st.tid,
                    messageId = st.messageId,
                    purpose = st.purpose,
                    name = st.displayName,
                    caption = st.caption,
                    sha256 = st.sha,
                    totalBytes = st.total,
                    doneBytes = st.done,
                    state = AttachmentState.RECEIVING,
                ),
            )
        }
        if (st.done == st.total) completeReceive(st)
    }

    private fun completeReceive(st: RecvState) {
        try { st.out.flush() } catch (_: Exception) {}
        try { st.out.close() } catch (_: Exception) {}
        val hashOk = st.digest.digest().contentEquals(st.sha)
        recvState = null
        if (!hashOk) {
            send(
                FtMessage.MsgFileResult(
                    st.tid, ProtocolConsts.Attachment.ResultCode.HASH_MISMATCH,
                ),
            )
            discardReceive(st)
            finishReceive(st, AttachmentState.FAILED, "哈希不一致，文件已丢弃")
            log("MSG_FILE 接收校验失败: ${st.displayName}（哈希不一致）")
            return
        }
        // 先确认落盘成功再回 OK：改名/IS_PENDING 清除失败时不能向 PC 报完成。
        if (!finalizeReceive(st)) {
            send(FtMessage.MsgFileResult(st.tid, ProtocolConsts.Attachment.ResultCode.IO_ERROR))
            discardReceive(st)
            finishReceive(st, AttachmentState.FAILED, "落盘失败，文件已丢弃")
            log("MSG_FILE 接收落盘失败: ${st.displayName}")
            return
        }
        send(FtMessage.MsgFileResult(st.tid, ProtocolConsts.Attachment.ResultCode.OK))
        finishReceive(st, AttachmentState.COMPLETED, "")
        log("MSG_FILE 接收完成: ${st.displayName} ✓（${st.done} 字节）")
    }

    private fun failReceive(st: RecvState, error: String, sendCancel: Boolean) {
        recvState = null
        try { st.out.close() } catch (_: Exception) {}
        discardReceive(st)
        if (sendCancel) {
            send(FtMessage.MsgFileCancel(st.tid, ProtocolConsts.Attachment.CancelReason.RECEIVER_ERROR))
        }
        finishReceive(st, AttachmentState.FAILED, error)
    }

    private fun finishReceive(st: RecvState, state: AttachmentState, error: String) {
        synchronized(lock) {
            if (recvState === st) recvState = null
        }
        emit(
            AttachmentEvent(
                direction = AttachmentDirection.RECEIVE,
                transferId = st.tid,
                messageId = st.messageId,
                purpose = st.purpose,
                name = st.displayName,
                caption = st.caption,
                sha256 = st.sha,
                totalBytes = st.total,
                doneBytes = st.done,
                state = state,
                localPath = if (state == AttachmentState.COMPLETED) localPathOf(st) else "",
                error = error,
            ),
        )
        startNext()
    }

    private fun onCancel(msg: FtMessage.MsgFileCancel) {
        recvState?.takeIf { it.tid == msg.tid }?.let { st ->
            try { st.out.close() } catch (_: Exception) {}
            discardReceive(st)
            finishReceive(st, AttachmentState.CANCELLED, "对端取消")
            log("MSG_FILE 接收被对端取消: ${st.displayName}")
            return
        }
        synchronized(lock) {
            if (msg.tid == activeTid) {
                cancelledByPeer = true
                acceptLatch?.countDown()
                resultLatch?.countDown()
            }
        }
    }

    // ================================================================ URI/文件

    @RequiresApi(Build.VERSION_CODES.Q)
    private fun beginReceive29(offer: AttachmentOffer, displayName: String,
                               digest: MessageDigest): RecvState {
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
        return RecvState(
            offer.tid, offer.messageId, offer.purpose, offer.caption, unique, offer.size,
            offer.sha256, out, digest, mediaUri = uri, tempFile = null, finalFile = null,
        )
    }

    private fun beginReceive(offer: AttachmentOffer): RecvState {
        val displayName = FileNames.sanitize(offer.name)
        val digest = MessageDigest.getInstance("SHA-256")
        return if (Build.VERSION.SDK_INT >= 29) {
            beginReceive29(offer, displayName, digest)
        } else {
            val dir = context.getExternalFilesDir(Environment.DIRECTORY_DOWNLOADS)
                ?: File(context.filesDir, "Download")
            dir.mkdirs()
            val finalFile = uniqueFile(dir, displayName)
            val temp = File(dir, finalFile.name + ".stpart")
            val out = BufferedOutputStream(FileOutputStream(temp), IO_BUFFER)
            RecvState(
                offer.tid, offer.messageId, offer.purpose, offer.caption, finalFile.name,
                offer.size, offer.sha256, out, digest, mediaUri = null, tempFile = temp,
                finalFile = finalFile,
            )
        }
    }

    private fun localPathOf(st: RecvState): String =
        st.mediaUri?.toString() ?: st.finalFile?.absolutePath.orEmpty()

    /** 落盘收尾：返回 false 表示文件未真正落地（调用方必须回 IO_ERROR 并丢弃）。 */
    private fun finalizeReceive(st: RecvState): Boolean {
        if (st.mediaUri != null && Build.VERSION.SDK_INT >= 29) {
            val values = ContentValues().apply { put(MediaStore.MediaColumns.IS_PENDING, 0) }
            val updated = try {
                context.contentResolver.update(st.mediaUri, values, null, null)
            } catch (e: Exception) {
                log("IS_PENDING 清除失败: ${e.message}")
                0
            }
            if (updated <= 0) {
                log("IS_PENDING 清除失败: update=$updated")
                return false
            }
            return true
        }
        val ok = st.tempFile?.renameTo(st.finalFile) ?: false
        if (!ok) log("半成品改名失败: ${st.tempFile?.name}")
        return ok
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

    private fun queryDisplayName(uri: Uri): String {
        try {
            context.contentResolver.query(
                uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null,
            )?.use { c ->
                if (c.moveToFirst()) {
                    val name = c.getString(0)
                    if (!name.isNullOrBlank()) return name
                }
            }
        } catch (_: Exception) { /* 元数据不可得时退回路径段 */ }
        return uri.lastPathSegment ?: "file"
    }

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
        ProtocolConsts.Attachment.ResultCode.OK -> "校验通过"
        ProtocolConsts.Attachment.ResultCode.HASH_MISMATCH -> "哈希不一致"
        ProtocolConsts.Attachment.ResultCode.IO_ERROR -> "PC 端写入失败"
        ProtocolConsts.Attachment.ResultCode.CANCELLED -> "已取消"
        ProtocolConsts.Attachment.ResultCode.SIZE_MISMATCH -> "大小不符"
        else -> "未知结果 $code"
    }

    private fun emit(event: AttachmentEvent) {
        for (listener in listeners) {
            runCatching { listener(event) }
                .onFailure { log("附件事件监听异常: ${it.message}") }
        }
    }
}
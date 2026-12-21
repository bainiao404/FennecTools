package com.fennectools.feature.messages

import android.content.Context
import android.net.Uri
import android.os.Handler
import android.provider.OpenableColumns
import androidx.annotation.WorkerThread
import com.fennectools.core.attachments.AttachmentDirection
import com.fennectools.core.attachments.AttachmentEvent
import com.fennectools.core.attachments.AttachmentOffer
import com.fennectools.core.attachments.AttachmentRequest
import com.fennectools.core.attachments.AttachmentState
import com.fennectools.core.attachments.AttachmentTransferService
import com.fennectools.core.message.AttachmentMeta
import com.fennectools.core.message.ChatMessage
import com.fennectools.core.message.Conversation
import com.fennectools.core.message.DeliveryState
import com.fennectools.core.message.MessageDirection
import com.fennectools.core.message.MessageKind
import com.fennectools.core.message.MessageRepository
import com.fennectools.core.message.MessageService
import com.fennectools.core.message.TextIngest
import com.fennectools.core.message.TransferState
import com.fennectools.core.protocol.ProtocolConsts
import com.fennectools.core.protocol.FtMessage
import com.fennectools.core.storage.ChatDatabase
import com.fennectools.core.storage.RoomMessageRepository
import java.util.concurrent.ConcurrentHashMap

/**
 * 消息中心应用层控制器（P2）：Repository/MessageService/附件引擎装配，文本与附件事件落库。
 *
 * 线程模型：所有公开变更方法（setPeer/onFrame/sendText/sendAttachment）在工作线程调用
 * （SessionController 的 BT 读线程或 UI 的 IO 调度器），禁止主线程直接调用（Room 限制）。
 * 变更后用 [onChanged] 回调切主线程刷新 UI（P4 接入），P2 只保证数据一致。
 */
class ChatController(
    context: Context,
    private val send: (FtMessage) -> Boolean,
    private val log: (String) -> Unit,
    private val mainHandler: Handler,
    database: ChatDatabase = ChatDatabase.create(context),
) {
    private val appContext = context.applicationContext
    private val repository: MessageRepository = RoomMessageRepository(database)
    private val messages = MessageService(repository)

    @Volatile private var peerKey: String = ""
    @Volatile private var peerName: String = ""
    private val lastStates = ConcurrentHashMap<Int, AttachmentState>()

    /** 数据变更通知（主线程）；P4 用于刷新会话列表/聊天页/通知。 */
    @Volatile var onChanged: ((String) -> Unit)? = null

    /** 新入站消息通知（主线程）：peerKey / peerName / 预览（附件为“收到附件：…”）。 */
    @Volatile var onMessageReceived: ((String, String, String) -> Unit)? = null

    /** 附件进度（主线程）：messageId / 0–100；仅聊天附件、总大小已知时上报。 */
    @Volatile var onTransferProgress: ((Long, Int) -> Unit)? = null

    fun activePeerKey(): String? = peerKey.ifBlank { null }

    /** 通用附件引擎（聊天附件 + 文件夹下载共用；FileTransferController 也会监听）。 */
    val attachments = AttachmentTransferService(
        context.applicationContext,
        send,
        log,
        offerPolicy = ::offerPolicy,
    )

    init {
        attachments.addListener(::onAttachmentEvent)
    }

    val store: MessageRepository get() = repository

    /** 链路建立/HELLO 后设置会话身份（工作线程）。 */
    @WorkerThread
    fun setPeer(key: String, name: String) {
        if (key.isBlank()) return
        if (peerKey.isNotBlank() && peerKey != key) {
            messages.resetPeer(peerKey)
            lastStates.clear()
        }
        peerKey = key
        peerName = name
        repository.ensureConversation(key, name.ifBlank { key })
        notify(key)
    }

    /** 断线：保留持久消息，清理分片与事件缓存。 */
    @WorkerThread
    fun onDisconnected() {
        if (peerKey.isNotBlank()) messages.resetPeer(peerKey)
        lastStates.clear()
    }

    /** 帧入口（BT 读线程）：MSG_TEXT / MSG_DELIVERED / MSG_TYPING。 */
    @WorkerThread
    fun handleFrame(message: FtMessage) {
        when (message) {
            is FtMessage.MsgText -> {
                if (peerKey.isBlank()) return
                when (val result = messages.acceptTextFrame(peerKey, peerName, message)) {
                    is TextIngest.Complete -> {
                        send(FtMessage.MsgDelivered(listOf(result.id)))
                        notify(peerKey)
                        notifyIncoming(result.text.replace(Regex("\\s+"), " ").trim().take(80))
                    }
                    is TextIngest.Rejected -> log("MSG_TEXT 拒绝: ${result.reason}")
                    TextIngest.Duplicate, TextIngest.Incomplete -> Unit
                }
            }
            is FtMessage.MsgDelivered -> {
                if (peerKey.isBlank()) return
                messages.onDelivered(peerKey, message.ids)
                notify(peerKey)
            }
            is FtMessage.MsgTyping -> Unit
            else -> Unit
        }
    }

    /** 发送文本（工作线程）；成功返回消息 id，失败返回 null 并写日志。 */
    @WorkerThread
    fun sendText(peer: String, text: String): Long? {
        if (peerKey.isBlank() || peer != peerKey) {
            log("发送文本失败：目标会话未连接")
            return null
        }
        return try {
            val outgoing = messages.createText(peerKey, peerName, text)
            var ok = true
            for (frame in outgoing.frames) {
                if (!send(frame)) {
                    ok = false
                    break
                }
            }
            messages.markSent(peerKey, outgoing.id, ok)
            notify(peerKey)
            if (ok) outgoing.id else null
        } catch (e: Exception) {
            log("发送文本失败: ${e.message}")
            null
        }
    }

    /** 发送附件（工作线程）：先落库（QUEUED）再入队。 */
    @WorkerThread
    fun sendAttachment(peer: String, uri: Uri, caption: String = ""): Long? {
        if (peerKey.isBlank() || peer != peerKey) {
            log("发送附件失败：目标会话未连接")
            return null
        }
        val (name, size) = queryNameAndSize(uri)
        val id = messages.allocateId()
        val message = ChatMessage(
            id = id,
            peerKey = peerKey,
            direction = MessageDirection.OUT,
            kind = MessageKind.FILE,
            sentAtMs = System.currentTimeMillis(),
            delivery = DeliveryState.SENT,
            transfer = TransferState.QUEUED,
            seen = true,
            attachment = AttachmentMeta(
                name = name,
                size = size,
                caption = caption,
                localPath = uri.toString(),
                purpose = ProtocolConsts.Attachment.PURPOSE_CHAT,
            ),
        )
        if (repository.appendMessage(message) == 0L) {
            log("发送附件失败：无法保存消息")
            return null
        }
        val queued = attachments.enqueue(
            AttachmentRequest(
                uri = uri,
                messageId = id,
                purpose = ProtocolConsts.Attachment.PURPOSE_CHAT,
                caption = caption,
            ),
        )
        if (!queued) {
            repository.updateTransfer(peerKey, id, TransferState.FAILED)
            repository.updateDelivery(peerKey, id, DeliveryState.FAILED)
            log("发送附件失败：附件队列已满")
            notify(peerKey)
            return null
        }
        notify(peerKey)
        return id
    }

    /** 取消活动附件（聊天与文件夹下载共用）。 */
    fun cancelAttachment() = attachments.cancelActive()

    @WorkerThread
    fun conversations(): List<Conversation> = repository.conversations()

    @WorkerThread
    fun messages(peerKey: String, beforeLocalSeq: Long = 0, limit: Int = 100): List<ChatMessage> =
        repository.messages(peerKey, beforeLocalSeq, limit)

    @WorkerThread
    fun markSeen(peerKey: String) {
        repository.markConversationSeen(peerKey)
        notify(peerKey)
    }

    // ================================================================ 附件

    private fun offerPolicy(offer: AttachmentOffer): Int {
        if (offer.purpose != ProtocolConsts.Attachment.PURPOSE_CHAT) {
            return ProtocolConsts.Attachment.AcceptResult.ACCEPTED
        }
        if (peerKey.isBlank() || offer.messageId <= 0) {
            return ProtocolConsts.Attachment.AcceptResult.DECLINED
        }
        if (repository.hasMessage(peerKey, offer.messageId)) {
            return ProtocolConsts.Attachment.AcceptResult.DECLINED
        }
        if (offer.name.isBlank() || offer.size < 0 ||
            offer.sha256.size != ProtocolConsts.Attachment.SHA256_BYTES
        ) {
            return ProtocolConsts.Attachment.AcceptResult.DECLINED
        }
        val sentAt = if (offer.sentAtMs >= 0) offer.sentAtMs else System.currentTimeMillis()
        val message = ChatMessage(
            id = offer.messageId,
            peerKey = peerKey,
            direction = MessageDirection.IN,
            kind = MessageKind.FILE,
            sentAtMs = sentAt,
            delivery = DeliveryState.SENT,
            transfer = TransferState.RECEIVING,
            seen = false,
            attachment = AttachmentMeta(
                name = offer.name,
                size = offer.size,
                sha256 = offer.sha256,
                caption = offer.caption,
                transferId = offer.tid,
                purpose = ProtocolConsts.Attachment.PURPOSE_CHAT,
            ),
        )
        return if (repository.appendMessage(message) != 0L) {
            notify(peerKey)
            notifyIncoming("收到附件：${offer.name}")
            ProtocolConsts.Attachment.AcceptResult.ACCEPTED
        } else {
            ProtocolConsts.Attachment.AcceptResult.DECLINED
        }
    }

    private fun onAttachmentEvent(event: AttachmentEvent) {
        if (peerKey.isBlank() || event.purpose != ProtocolConsts.Attachment.PURPOSE_CHAT ||
            event.messageId <= 0
        ) {
            return
        }
        if (event.totalBytes > 0) {
            val percent = ((event.doneBytes.coerceIn(0, event.totalBytes) * 100) /
                event.totalBytes).toInt()
            onTransferProgress?.let { callback ->
                val id = event.messageId
                mainHandler.post { callback(id, percent) }
            }
        }
        val message = repository.message(peerKey, event.messageId) ?: return
        val transfer = when (event.state) {
            AttachmentState.QUEUED -> TransferState.QUEUED
            AttachmentState.SENDING -> TransferState.SENDING
            AttachmentState.WAIT_ACCEPT -> TransferState.WAIT_ACCEPT
            AttachmentState.RECEIVING -> TransferState.RECEIVING
            AttachmentState.COMPLETED -> TransferState.COMPLETED
            AttachmentState.FAILED -> TransferState.FAILED
            AttachmentState.CANCELLED -> TransferState.CANCELLED
        }
        val delivery = when (transfer) {
            TransferState.COMPLETED -> DeliveryState.DELIVERED
            TransferState.FAILED, TransferState.CANCELLED -> DeliveryState.FAILED
            else -> message.delivery
        }
        val changed = message.transfer != transfer || message.delivery != delivery
        if (event.transferId != 0) {
            if (lastStates[event.transferId] == event.state && !changed) return
            lastStates[event.transferId] = event.state
        }

        val current = message.attachment ?: AttachmentMeta(
            name = event.name,
            size = event.totalBytes,
            purpose = event.purpose,
        )
        var meta = current
        if (meta.name.isBlank() && event.name.isNotBlank()) meta = meta.copy(name = event.name)
        if (meta.size == 0L && event.totalBytes > 0) meta = meta.copy(size = event.totalBytes)
        if (event.transferId != 0 && meta.transferId != event.transferId) {
            meta = meta.copy(transferId = event.transferId)
        }
        if (event.sha256.isNotEmpty() && !meta.sha256.contentEquals(event.sha256)) {
            meta = meta.copy(sha256 = event.sha256)
        }
        if (event.caption.isNotBlank() && meta.caption != event.caption) {
            meta = meta.copy(caption = event.caption)
        }
        if (event.localPath.isNotBlank() && meta.localPath != event.localPath) {
            meta = meta.copy(
                localPath = event.localPath,
                mime = resolveMime(event.localPath),
            )
        }
        if (meta != current) repository.updateAttachment(peerKey, event.messageId, meta)
        if (message.transfer != transfer) {
            repository.updateTransfer(peerKey, event.messageId, transfer)
        }
        if (message.delivery != delivery) {
            repository.updateDelivery(peerKey, event.messageId, delivery)
        }

        if (transfer == TransferState.COMPLETED && message.direction == MessageDirection.IN) {
            send(FtMessage.MsgDelivered(listOf(event.messageId)))
        }
        if (changed || meta != current) notify(peerKey)
    }

    private fun queryNameAndSize(uri: Uri): Pair<String, Long> {
        val fallback = uri.lastPathSegment ?: "file"
        return try {
            appContext.contentResolver.query(
                uri, arrayOf(OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE), null, null, null,
            )?.use { cursor ->
                if (!cursor.moveToFirst()) {
                    fallback to 0L
                } else {
                    val name = cursor.getString(0)?.takeIf { it.isNotBlank() } ?: fallback
                    val size = if (!cursor.isNull(1)) cursor.getLong(1) else 0L
                    name to size
                }
            } ?: (fallback to 0L)
        } catch (_: Exception) {
            fallback to 0L
        }
    }

    private fun resolveMime(path: String): String {
        if (path.isBlank()) return ""
        return try {
            if (path.startsWith("content://")) {
                appContext.contentResolver.getType(Uri.parse(path)).orEmpty()
            } else {
                android.webkit.MimeTypeMap.getSingleton()
                    .getMimeTypeFromExtension(path.substringAfterLast('.', "").lowercase())
                    .orEmpty()
            }
        } catch (_: Exception) {
            ""
        }
    }

    private fun notify(peerKey: String) {
        val callback = onChanged ?: return
        mainHandler.post { callback(peerKey) }
    }

    private fun notifyIncoming(preview: String) {
        val callback = onMessageReceived ?: return
        val key = peerKey
        val name = peerName
        mainHandler.post { callback(key, name, preview) }
    }
}
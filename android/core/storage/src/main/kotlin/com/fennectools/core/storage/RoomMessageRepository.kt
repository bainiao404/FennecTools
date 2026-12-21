package com.fennectools.core.storage

import com.fennectools.core.message.AttachmentMeta
import com.fennectools.core.message.ChatMessage
import com.fennectools.core.message.Conversation
import com.fennectools.core.message.DeliveryState
import com.fennectools.core.message.MessageDirection
import com.fennectools.core.message.MessageKind
import com.fennectools.core.message.MessageRepository
import com.fennectools.core.message.TransferState
import java.util.concurrent.Callable

/**
 * Room 实现的 MessageRepository。所有方法为阻塞调用，必须在工作线程调用
 * （会话读线程 / ChatController 的 IO 调度器），禁止主线程直接查询。
 */
class RoomMessageRepository(private val database: ChatDatabase) : MessageRepository {

    private val dao get() = database.chatDao()

    override fun ensureConversation(peerKey: String, peerName: String) {
        database.runInTransaction {
            dao.insertConversation(peerKey, peerName.ifBlank { peerKey })
            dao.updateConversationName(peerKey, peerName)
        }
    }

    override fun conversation(peerKey: String): Conversation? =
        dao.conversation(peerKey)?.toDomain()

    override fun conversations(): List<Conversation> = dao.conversations().map { it.toDomain() }

    override fun hasMessage(peerKey: String, id: Long): Boolean = dao.hasMessage(peerKey, id)

    override fun appendMessage(message: ChatMessage): Long = database.runInTransaction(
        Callable {
            if (dao.hasMessage(message.peerKey, message.id)) return@Callable 0L
            dao.insertConversation(message.peerKey, message.peerKey)
            val seq = dao.nextSeq(message.peerKey)
            dao.insertMessage(
                MessageEntity(
                    id = message.id,
                    peerKey = message.peerKey,
                    direction = message.direction.ordinal,
                    kind = message.kind.ordinal,
                    sentAtMs = message.sentAtMs,
                    localSeq = seq,
                    text = message.text.ifEmpty { null },
                    delivery = message.delivery.ordinal,
                    transfer = message.transfer.ordinal,
                    seen = message.seen,
                ),
            )
            message.attachment?.let { attachment ->
                dao.upsertAttachment(attachment.toEntity(message.peerKey, message.id))
            }
            val unread = if (message.direction == MessageDirection.IN && !message.seen) 1 else 0
            dao.touchConversation(message.peerKey, message.sentAtMs, unread)
            seq
        },
    )

    override fun message(peerKey: String, id: Long): ChatMessage? {
        val entity = dao.message(peerKey, id) ?: return null
        val attachment = dao.attachments(peerKey, listOf(id)).firstOrNull()
        return entity.toDomain(attachment)
    }

    override fun messages(peerKey: String, beforeLocalSeq: Long, limit: Int): List<ChatMessage> {
        val capped = limit.coerceIn(1, 500)
        val entities = dao.messages(peerKey, beforeLocalSeq, capped)
        if (entities.isEmpty()) return emptyList()
        val ids = entities.map { it.id }
        val attachments = dao.attachments(peerKey, ids).associateBy { it.messageId }
        return entities.map { it.toDomain(attachments[it.id]) }
    }

    override fun updateDelivery(peerKey: String, id: Long, state: DeliveryState) {
        dao.updateDelivery(peerKey, id, state.ordinal)
    }

    override fun updateTransfer(peerKey: String, id: Long, state: TransferState) {
        dao.updateTransfer(peerKey, id, state.ordinal)
    }

    override fun updateAttachment(peerKey: String, id: Long, attachment: AttachmentMeta) {
        // 父消息不存在时忽略（例如策略拒绝/已删除的孤事件），避免 FK 异常打断传输线程。
        if (!dao.hasMessage(peerKey, id)) return
        dao.upsertAttachment(attachment.toEntity(peerKey, id))
    }

    override fun messageIdForTransfer(peerKey: String, transferId: Int): Long {
        if (transferId == 0) return 0
        return dao.messageIdForTransfer(peerKey, transferId) ?: 0
    }

    override fun markConversationSeen(peerKey: String) {
        database.runInTransaction {
            dao.markMessagesSeen(peerKey)
            dao.clearUnread(peerKey)
        }
    }
}

private fun ConversationEntity.toDomain() = Conversation(
    peerKey = peerKey,
    peerName = peerName,
    lastMessageAtMs = lastMessageAt,
    unreadCount = unreadCount,
)

private fun MessageEntity.toDomain(attachment: AttachmentEntity?) = ChatMessage(
    id = id,
    peerKey = peerKey,
    direction = MessageDirection.entries.getOrElse(direction) { MessageDirection.IN },
    kind = MessageKind.entries.getOrElse(kind) { MessageKind.TEXT },
    sentAtMs = sentAtMs,
    localSeq = localSeq,
    text = text.orEmpty(),
    attachment = attachment?.toDomain(),
    delivery = DeliveryState.entries.getOrElse(delivery) { DeliveryState.SENT },
    transfer = TransferState.entries.getOrElse(transfer) { TransferState.NONE },
    seen = seen,
)

private fun AttachmentEntity.toDomain() = AttachmentMeta(
    name = name,
    size = size,
    sha256 = sha256,
    caption = caption,
    localPath = localPath,
    mime = mime,
    transferId = transferId,
    purpose = purpose,
    thumbnailPath = thumbnailPath,
)

private fun AttachmentMeta.toEntity(peerKey: String, messageId: Long) = AttachmentEntity(
    messagePeer = peerKey,
    messageId = messageId,
    name = name,
    size = size,
    sha256 = sha256,
    caption = caption,
    localPath = localPath,
    mime = mime,
    transferId = transferId,
    purpose = purpose,
    thumbnailPath = thumbnailPath,
)
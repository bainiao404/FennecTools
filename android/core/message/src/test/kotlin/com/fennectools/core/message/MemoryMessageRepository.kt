package com.fennectools.core.message

/** 测试用内存仓库（与 Room 实现同语义）。 */
class MemoryMessageRepository : MessageRepository {
    private val conversations = LinkedHashMap<String, Conversation>()
    private val seqs = HashMap<String, Long>()
    private val messages = mutableListOf<ChatMessage>()

    override fun ensureConversation(peerKey: String, peerName: String) {
        val current = conversations[peerKey]
        conversations[peerKey] = Conversation(
            peerKey = peerKey,
            peerName = when {
                current == null -> peerName.ifBlank { peerKey }
                peerName.isNotBlank() -> peerName
                else -> current.peerName
            },
            lastMessageAtMs = current?.lastMessageAtMs ?: 0,
            unreadCount = current?.unreadCount ?: 0,
        )
    }

    override fun conversation(peerKey: String): Conversation? = conversations[peerKey]

    override fun conversations(): List<Conversation> = conversations.values.sortedWith(
        compareByDescending<Conversation> { it.unreadCount > 0 }
            .thenByDescending { it.unreadCount }
            .thenByDescending { it.lastMessageAtMs }
            .thenBy { it.peerKey },
    )

    override fun hasMessage(peerKey: String, id: Long): Boolean =
        messages.any { it.peerKey == peerKey && it.id == id }

    override fun appendMessage(message: ChatMessage): Long {
        if (hasMessage(message.peerKey, message.id)) return 0
        if (!conversations.containsKey(message.peerKey)) {
            ensureConversation(message.peerKey, message.peerKey)
        }
        val seq = (seqs[message.peerKey] ?: 0) + 1
        seqs[message.peerKey] = seq
        messages += message.copy(localSeq = seq)
        val conversation = conversations.getValue(message.peerKey)
        conversations[message.peerKey] = conversation.copy(
            lastMessageAtMs = maxOf(conversation.lastMessageAtMs, message.sentAtMs),
            unreadCount = conversation.unreadCount +
                if (message.direction == MessageDirection.IN && !message.seen) 1 else 0,
        )
        return seq
    }

    override fun message(peerKey: String, id: Long): ChatMessage? =
        messages.firstOrNull { it.peerKey == peerKey && it.id == id }

    override fun messages(peerKey: String, beforeLocalSeq: Long, limit: Int): List<ChatMessage> =
        messages.filter {
            it.peerKey == peerKey && (beforeLocalSeq == 0L || it.localSeq < beforeLocalSeq)
        }.sortedByDescending { it.localSeq }.take(limit.coerceIn(1, 500))

    override fun updateDelivery(peerKey: String, id: Long, state: DeliveryState) {
        replace(peerKey, id) { it.copy(delivery = state) }
    }

    override fun updateTransfer(peerKey: String, id: Long, state: TransferState) {
        replace(peerKey, id) { it.copy(transfer = state) }
    }

    override fun updateAttachment(peerKey: String, id: Long, attachment: AttachmentMeta) {
        replace(peerKey, id) { it.copy(attachment = attachment) }
    }

    override fun messageIdForTransfer(peerKey: String, transferId: Int): Long {
        if (transferId == 0) return 0
        return messages.lastOrNull {
            it.peerKey == peerKey && it.attachment?.transferId == transferId
        }?.id ?: 0
    }

    override fun markConversationSeen(peerKey: String) {
        for (i in messages.indices) {
            if (messages[i].peerKey == peerKey &&
                messages[i].direction == MessageDirection.IN
            ) {
                messages[i] = messages[i].copy(seen = true)
            }
        }
        conversations[peerKey]?.let {
            conversations[peerKey] = it.copy(unreadCount = 0)
        }
    }

    private fun replace(peerKey: String, id: Long, transform: (ChatMessage) -> ChatMessage) {
        for (i in messages.indices) {
            if (messages[i].peerKey == peerKey && messages[i].id == id) {
                messages[i] = transform(messages[i])
                return
            }
        }
    }
}
package com.fennectools.core.message

/**
 * 消息持久化契约。实现需可被会话读线程与 UI/查询线程并发调用
 * （Room 实现由 Room 自身串行化）。
 */
interface MessageRepository {

    /** 不存在则创建会话，存在则刷新显示名。 */
    fun ensureConversation(peerKey: String, peerName: String)

    fun conversation(peerKey: String): Conversation?

    /** 未读优先（unread desc），其后 lastMessageAt desc。 */
    fun conversations(): List<Conversation>

    /** 同一会话内是否已存在该协议消息 id（去重/重放保护）。 */
    fun hasMessage(peerKey: String, id: Long): Boolean

    /**
     * 分配 localSeq，事务内写入消息 + 附件并更新会话 lastMessageAt/unreadCount，
     * 返回分配的 localSeq；id 重复时返回 0。
     */
    fun appendMessage(message: ChatMessage): Long

    /** 协议 id 仅在会话内唯一，因此按 peerKey 查询。 */
    fun message(peerKey: String, id: Long): ChatMessage?

    /** 最新在前；beforeLocalSeq=0 表示从最新开始。 */
    fun messages(peerKey: String, beforeLocalSeq: Long, limit: Int): List<ChatMessage>

    fun updateDelivery(peerKey: String, id: Long, state: DeliveryState)

    fun updateTransfer(peerKey: String, id: Long, state: TransferState)

    /** 更新附件元数据（本地路径/ MIME / 缩略图 / transferId 等）。 */
    fun updateAttachment(peerKey: String, id: Long, attachment: AttachmentMeta)

    /** transferId → 聊天消息 id；非聊天附件返回 0。 */
    fun messageIdForTransfer(peerKey: String, transferId: Int): Long

    /** 清除未读并把该会话所有收到的消息标记为已读。 */
    fun markConversationSeen(peerKey: String)
}
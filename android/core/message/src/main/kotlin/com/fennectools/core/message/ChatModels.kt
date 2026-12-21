package com.fennectools.core.message

/** 消息方向（仅本地语义）。 */
enum class MessageDirection { IN, OUT }

/** 消息种类。 */
enum class MessageKind { TEXT, FILE }

/** 文本送达状态；接收端文本直接 DELIVERED（已到达本机），无已读回执。 */
enum class DeliveryState { SENT, DELIVERED, FAILED }

/** 附件状态机；文本消息恒为 NONE。 */
enum class TransferState {
    NONE,
    QUEUED,
    SENDING,
    WAIT_ACCEPT,
    RECEIVING,
    COMPLETED,
    FAILED,
    CANCELLED,
}

/** 附件元数据（本地 + 传输）。sha256 原始 32 字节。 */
data class AttachmentMeta(
    val name: String,
    val size: Long,
    val sha256: ByteArray = ByteArray(0),
    val caption: String = "",
    val localPath: String = "",
    val mime: String = "",
    val transferId: Int = 0,
    val purpose: Int = 0,
    val thumbnailPath: String = "",
)

/** 会话内消息。id 为协议消息 id（同会话唯一）；localSeq 由仓库按会话递增。 */
data class ChatMessage(
    val id: Long,
    val peerKey: String,
    val direction: MessageDirection,
    val kind: MessageKind,
    val sentAtMs: Long,
    val localSeq: Long = 0,
    val text: String = "",
    val attachment: AttachmentMeta? = null,
    val delivery: DeliveryState = DeliveryState.SENT,
    val transfer: TransferState = TransferState.NONE,
    val seen: Boolean = false,
)

/** 会话列表项。 */
data class Conversation(
    val peerKey: String,
    val peerName: String,
    val lastMessageAtMs: Long = 0,
    val unreadCount: Int = 0,
)
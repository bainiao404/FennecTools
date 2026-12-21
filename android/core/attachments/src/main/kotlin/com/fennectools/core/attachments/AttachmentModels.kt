package com.fennectools.core.attachments

import android.net.Uri
import com.fennectools.core.protocol.ProtocolConsts

/** 附件方向。 */
enum class AttachmentDirection { SEND, RECEIVE }

/** 附件状态机（对齐 PC AttachmentState）。 */
enum class AttachmentState { QUEUED, SENDING, WAIT_ACCEPT, RECEIVING, COMPLETED, FAILED, CANCELLED }

/** 发送请求：Uri 为 SAF/ContentResolver 可读源；messageId=0 表示非聊天附件（旧文件页/项目内）。 */
data class AttachmentRequest(
    val uri: Uri,
    val messageId: Long = 0,
    val purpose: Int = ProtocolConsts.Attachment.PURPOSE_CHAT,
    val caption: String = "",
)

/** 接收 OFFER 的结构化视图（供 offerPolicy 持久化聊天消息）。 */
data class AttachmentOffer(
    val messageId: Long,
    val tid: Int,
    val sentAtMs: Long,
    val purpose: Int,
    val name: String,
    val size: Long,
    val sha256: ByteArray,
    val caption: String,
)

/** 附件进度/终态事件。localPath 为接收完成后的 content:// URI 或文件绝对路径。 */
data class AttachmentEvent(
    val direction: AttachmentDirection,
    val transferId: Int,
    val messageId: Long,
    val purpose: Int,
    val name: String,
    val caption: String = "",
    val sha256: ByteArray = ByteArray(0),
    val totalBytes: Long = 0,
    val doneBytes: Long = 0,
    val state: AttachmentState,
    val localPath: String = "",
    val error: String = "",
)
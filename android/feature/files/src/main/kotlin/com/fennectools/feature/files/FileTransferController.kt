package com.fennectools.feature.files

import android.net.Uri
import android.os.Handler
import androidx.compose.runtime.mutableStateOf
import com.fennectools.core.attachments.AttachmentDirection
import com.fennectools.core.attachments.AttachmentEvent
import com.fennectools.core.attachments.AttachmentRequest
import com.fennectools.core.attachments.AttachmentState
import com.fennectools.core.attachments.AttachmentTransferService
import com.fennectools.core.protocol.ProtocolConsts
import com.fennectools.core.protocol.FtMessage

/**
 * 旧「文件互传」页的适配层（0.40.0 P2）：不再持有独立状态机，只把共享
 * [AttachmentTransferService] 的非聊天事件（messageId=0 / 文件夹下载）映射为
 * [FileTransferUi]。文件页退役后历史列表也不再用，仅保留运行态/取消能力。
 */
class FileTransferController(
    private val attachments: AttachmentTransferService,
    private val mainHandler: Handler,
    private val log: (String) -> Unit,
) {
    val transfer = mutableStateOf<FileTransferUi?>(null)

    init {
        attachments.addListener(::onEvent)
    }

    /** 发送 SAF 所选文件；队列满返回 false。 */
    fun sendFile(uri: Uri): Boolean =
        attachments.enqueue(AttachmentRequest(uri = uri, messageId = 0))

    fun cancelTransfer() = attachments.cancelActive()

    fun abort(reason: String) = attachments.abort(reason)

    fun handleFrame(message: FtMessage) = attachments.handleFrame(message)

    private fun onEvent(event: AttachmentEvent) {
        // 聊天附件（messageId != 0）由消息 UI 呈现，不在旧文件页重复展示。
        if (event.purpose == ProtocolConsts.Attachment.PURPOSE_CHAT && event.messageId != 0L) {
            return
        }
        val direction = if (event.direction == AttachmentDirection.SEND) {
            FileTransferUi.Direction.SEND
        } else {
            FileTransferUi.Direction.RECEIVE
        }
        val state = when (event.state) {
            AttachmentState.QUEUED, AttachmentState.WAIT_ACCEPT -> FileTransferUi.State.WAITING_ACCEPT
            AttachmentState.SENDING, AttachmentState.RECEIVING -> FileTransferUi.State.ACTIVE
            AttachmentState.COMPLETED -> FileTransferUi.State.COMPLETED
            AttachmentState.FAILED -> FileTransferUi.State.FAILED
            AttachmentState.CANCELLED -> FileTransferUi.State.CANCELLED
        }
        val ui = FileTransferUi(
            direction = direction,
            fileName = event.name,
            totalBytes = event.totalBytes,
            bytesDone = event.doneBytes,
            state = state,
            error = event.error.ifBlank { null },
        )
        mainHandler.post { transfer.value = ui }
        if (state == FileTransferUi.State.FAILED) {
            log("附件传输失败: ${event.name} — ${event.error}")
        }
    }
}
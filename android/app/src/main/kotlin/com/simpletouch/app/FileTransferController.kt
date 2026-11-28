package com.simpletouch.app

import android.net.Uri
import android.os.Handler
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import com.simpletouch.attachments.AttachmentDirection
import com.simpletouch.attachments.AttachmentEvent
import com.simpletouch.attachments.AttachmentRequest
import com.simpletouch.attachments.AttachmentState
import com.simpletouch.attachments.AttachmentTransferService
import com.simpletouch.feature.files.FileTransferRecord
import com.simpletouch.feature.files.FileTransferUi
import com.simpletouch.protocol.ProtocolConsts
import com.simpletouch.protocol.StMessage

/**
 * 旧「文件互传」页的适配层（0.40.0 P2）：不再持有独立状态机，只把共享
 * [AttachmentTransferService] 的非聊天事件（messageId=0 / 文件夹下载）映射为
 * [FileTransferUi] 与内存历史。P4 文件页退役后删除。
 */
class FileTransferController(
    private val attachments: AttachmentTransferService,
    private val mainHandler: Handler,
    private val log: (String) -> Unit,
) {
    companion object {
        private const val MAX_HISTORY = 50
    }

    val transfer = mutableStateOf<FileTransferUi?>(null)
    val history = mutableStateListOf<FileTransferRecord>()

    init {
        attachments.addListener(::onEvent)
    }

    /** 发送 SAF 所选文件；队列满返回 false。 */
    fun sendFile(uri: Uri): Boolean =
        attachments.enqueue(AttachmentRequest(uri = uri, messageId = 0))

    fun cancelTransfer() = attachments.cancelActive()

    fun abort(reason: String) = attachments.abort(reason)

    fun handleFrame(message: StMessage) = attachments.handleFrame(message)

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
        mainHandler.post {
            transfer.value = ui
            if (state == FileTransferUi.State.COMPLETED ||
                state == FileTransferUi.State.FAILED ||
                state == FileTransferUi.State.CANCELLED
            ) {
                history.add(
                    0,
                    FileTransferRecord(
                        direction = direction,
                        fileName = event.name,
                        totalBytes = event.totalBytes,
                        state = state,
                        error = event.error.ifBlank { null },
                        timeMillis = System.currentTimeMillis(),
                    ),
                )
                while (history.size > MAX_HISTORY) history.removeAt(history.size - 1)
            }
        }
        if (state == FileTransferUi.State.FAILED) {
            log("附件传输失败: ${event.name} — ${event.error}")
        }
    }
}
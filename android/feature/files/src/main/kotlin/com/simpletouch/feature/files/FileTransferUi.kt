package com.simpletouch.feature.files

/**
 * 文件互传 UI 状态（0.8.0）。由 :app 层 FileTransferController 维护、feature 层渲染。
 * 与 PC 端 FileTransferProgress/FileTransferState 语义一一对应（文件夹下载走 FOLDER_*，见 docs/protocol.md §4）。
 */
data class FileTransferUi(
    val direction: Direction,
    val fileName: String,
    val totalBytes: Long,
    val bytesDone: Long,
    val state: State,
    val error: String? = null,
) {
    enum class Direction { SEND, RECEIVE }
    enum class State { WAITING_ACCEPT, ACTIVE, COMPLETED, FAILED, CANCELLED }

    val busy: Boolean get() = state == State.WAITING_ACCEPT || state == State.ACTIVE
}

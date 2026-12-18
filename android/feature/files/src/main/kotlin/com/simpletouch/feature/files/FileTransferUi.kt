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

/**
 * 互传历史条目（传输终态时由 :app 层记录；会话内内存保留，应用进程重启后清空）。
 * 0.8.0 双端自动接收，历史界面是手机端唯一的传输可见性入口。
 */
data class FileTransferRecord(
    val direction: FileTransferUi.Direction,
    val fileName: String,
    val totalBytes: Long,
    val state: FileTransferUi.State,
    val error: String? = null,
    val timeMillis: Long,
)

/** 字节数人性化展示（B/KB/MB/GB），双页共用。 */
fun formatBytes(bytes: Long): String {
    if (bytes < 1024) return "$bytes B"
    val kb = bytes / 1024.0
    if (kb < 1024) return "%.1f KB".format(kb)
    val mb = kb / 1024.0
    if (mb < 1024) return "%.2f MB".format(mb)
    return "%.2f GB".format(mb / 1024.0)
}

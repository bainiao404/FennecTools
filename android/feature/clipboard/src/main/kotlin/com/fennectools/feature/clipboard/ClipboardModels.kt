package com.fennectools.feature.clipboard

/**
 * 剪贴板历史条目（0.30.0，PC→手机 单向同步）。
 *
 * - [kind] 区分文本/图片；文本内联在 [text]，图片存 [imagePath]（filesDir/clipboard/<id>.png）
 * - [id] 单调自增（同一会话内唯一），用于列表 key 与文件命名
 * - [width]/[height]/[byteSize] 仅图片有意义（文本时 byteSize=UTF-8 字节数，供展示）
 * - [receivedAtMs] 接收时刻（epoch ms，展示与裁剪排序依据）
 */
data class ClipboardItem(
    val id: Long,
    val kind: Kind,
    val text: String? = null,
    val imagePath: String? = null,
    val width: Int = 0,
    val height: Int = 0,
    val byteSize: Int = 0,
    val receivedAtMs: Long = 0L,
    val table: Int = 0,
    val pinned: Boolean = false,
    val contentReady: Boolean = true,
) {
    enum class Kind { TEXT, IMAGE }

    /** 文本预览：折叠换行/制表符，截断到 [max] 字符（列表两行展示用）。 */
    fun preview(max: Int = 200): String {
        val raw = text ?: ""
        val flat = raw.replace('\r', ' ').replace('\n', ' ').replace('\t', ' ')
        return if (flat.length <= max) flat else flat.take(max - 1) + "…"
    }
}

/** 图片接收中的进度（列表顶部进度条；[totalBytes]==0 表示未知）。 */
data class ClipboardReceiving(
    val bytesDone: Int,
    val totalBytes: Int,
    val width: Int = 0,
    val height: Int = 0,
) {
    /** 0..1；total 未知时返回 null（进度条改为 indeterminate）。 */
    val fraction: Float?
        get() = if (totalBytes > 0) (bytesDone.toFloat() / totalBytes).coerceIn(0f, 1f) else null
}

/**
 * 剪贴板页状态快照（无状态组合的入参，同 MessagesScreen/AudioStreamScreen 约定）。
 *
 * @param items 历史条目（最新在前）
 * @param receiving 图片接收进度；null=空闲
 * @param enabled 手机端「剪贴板同步」总开关（关=丢弃 PC 推送并回 ACK 4；不阻止手动快捷粘贴）
 * @param peerTextSupported 对端（PC）声明文本同步（caps.CLIPBOARD）
 * @param peerImageSupported 对端（PC）声明图片同步（caps.CLIPBOARD_IMAGE，v1.8）
 * @param connected PC 链路已建立（快捷粘贴需要）
 * @param peerPasteSupported 对端（PC）声明快捷粘贴（caps.CLIPBOARD_PASTE，v1.9）
 * @param pasting 正在发送到 PC 的粘贴进度；null=空闲
 */
data class ClipboardUiState(
    val items: List<ClipboardItem>,
    val receiving: ClipboardReceiving?,
    val enabled: Boolean,
    val peerTextSupported: Boolean,
    val peerImageSupported: Boolean,
    val connected: Boolean = false,
    val peerPasteSupported: Boolean = false,
    val pasting: ClipboardPasting? = null,
    val selectedTable: Int = 0,
    val tablesReady: Boolean = false,
)

/** 快捷粘贴发送进度（列表顶部进度条；[totalBytes]==0 表示文本总字节尚未算出）。 */
data class ClipboardPasting(
    val kind: ClipboardItem.Kind,
    val bytesDone: Int,
    val totalBytes: Int,
    /** true=帧已全部发出，等待 PC 回 ACK。 */
    val waitingAck: Boolean = false,
) {
    /** 0..1；total 未知时返回 null（进度条改为 indeterminate）。 */
    val fraction: Float?
        get() = if (totalBytes > 0) (bytesDone.toFloat() / totalBytes).coerceIn(0f, 1f) else null
}
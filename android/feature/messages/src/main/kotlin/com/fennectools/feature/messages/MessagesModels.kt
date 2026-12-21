package com.fennectools.feature.messages

import com.fennectools.core.chat.*

import com.fennectools.core.message.ChatMessage

/** 会话列表项（预览由 app 层按最新消息生成）。 */
data class ConversationItem(
    val peerKey: String,
    val peerName: String,
    val preview: String,
    val lastMessageAtMs: Long,
    val unreadCount: Int,
    /** 当前链路正在服务该会话（0.46.0：列表在线点与置顶语义）。 */
    val online: Boolean = false,
    /** 会话内是否有附件（文件筛选 / 头像角标用，按最近消息探测）。 */
    val hasFiles: Boolean = false,
)

/** 消息页状态快照（无状态组合入参，与 MessagesScreen/ClipboardScreen 约定一致）。 */
data class MessagesUiState(
    val conversations: List<ConversationItem> = emptyList(),
    val selectedPeerKey: String? = null,
    val selectedPeerName: String = "",
    /** 旧→新（渲染顺序）；仓库返回新→旧，由 app 层反转。 */
    val messages: List<ChatMessage> = emptyList(),
    val connected: Boolean = false,
    val canSend: Boolean = false,
    /** 通道名（局域网/蓝牙）；离线为空。 */
    val transportLabel: String = "",
    /** 进入会话时的未读数快照，用于「以下是新消息」分隔线（0 表示不显示）。 */
    val unreadCountOnOpen: Int = 0,
    /** messageId → 传输百分比（附件事件驱动，仅传输中消费）。 */
    val transferProgress: Map<Long, Int> = emptyMap(),
)
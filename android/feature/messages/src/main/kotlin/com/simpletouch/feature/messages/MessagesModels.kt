package com.simpletouch.feature.messages

import com.simpletouch.message.ChatMessage

/** 会话列表项（预览由 app 层按最新消息生成）。 */
data class ConversationItem(
    val peerKey: String,
    val peerName: String,
    val preview: String,
    val lastMessageAtMs: Long,
    val unreadCount: Int,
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
)
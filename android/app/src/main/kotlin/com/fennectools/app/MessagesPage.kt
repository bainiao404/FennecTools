package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import android.net.Uri
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.Stable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleEventObserver
import com.fennectools.core.chat.ChatController
import com.fennectools.feature.messages.ConversationItem
import com.fennectools.feature.messages.MessagesScreen
import com.fennectools.feature.messages.MessagesUiState
import com.fennectools.core.message.AttachmentMeta
import com.fennectools.core.message.ChatMessage
import com.fennectools.core.message.MessageDirection
import com.fennectools.core.message.MessageKind
import com.fennectools.core.transport.LinkKind
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

/**
 * S4：消息中心 UI 状态（自 MainActivity 抽出）。
 *
 * AppShell 持有本模型：通知回调只需读 [selectedPeer] 判断是否正在查看；
 * [MessagesPage] 组合期负责 Room 快照查询与已读回写。
 */
@Stable
class ChatUiModel {
    var revision by mutableIntStateOf(0)
    var selectedPeer by mutableStateOf<String?>(null)
    var selectedName by mutableStateOf("")
    var conversations by mutableStateOf<List<ConversationItem>>(emptyList())
    var messages by mutableStateOf<List<ChatMessage>>(emptyList())
    var resumeTick by mutableIntStateOf(0)

    /** 进入会话时的未读数快照（0.46：未读分隔线在本次会话内保持）。 */
    var unreadCountOnOpen by mutableIntStateOf(0)

    /** 抽屉未读总数；未进入消息页时也由 AppShell 维护。 */
    var unreadTotal by mutableIntStateOf(0)

    /** messageId → 传输百分比（AttachmentEvent 上报；UI 只读）。 */
    var transferProgress by mutableStateOf<Map<Long, Int>>(emptyMap())
}

/**
 * 消息页（0.46.0 改版）：会话/消息快照按 [ChatUiModel.revision] 与选中会话重查；
 * 前台恢复时补一次（[ChatUiModel.resumeTick]）。
 */
@Composable
fun MessagesPage(
    chat: ChatController,
    model: ChatUiModel,
    lifecycle: Lifecycle,
    connected: Boolean,
    transport: LinkKind?,
    onOpenAttachment: (String) -> Unit,
    onCancelNotification: (String) -> Unit,
    onOpenConnection: () -> Unit,
    onToast: (Boolean, String) -> Unit,
) {
    val scope = rememberCoroutineScope()
    // 回前台补一次：期间可能错过 onChanged（Room 由其它进程/页面写入）
    DisposableEffect(lifecycle) {
        val observer = LifecycleEventObserver { _, event ->
            if (event == Lifecycle.Event.ON_RESUME) model.resumeTick++
        }
        lifecycle.addObserver(observer)
        onDispose { lifecycle.removeObserver(observer) }
    }
    LaunchedEffect(model.revision, model.selectedPeer, model.resumeTick) {
        val loaded = withContext(Dispatchers.IO) {
            val conversations = chat.conversations().map { conversation ->
                val recent = chat.messages(conversation.peerKey, 0, 50)
                val latest = recent.firstOrNull()
                ConversationItem(
                    peerKey = conversation.peerKey,
                    peerName = conversation.peerName,
                    preview = when {
                        latest == null -> "尚无消息"
                        latest.kind == MessageKind.TEXT ->
                            latest.text.replace(Regex("\\s+"), " ").trim().take(48)
                        latest.attachment?.categoryLabel() == "图片" ->
                            "[图片] " + (latest.attachment?.name ?: "")
                        else -> "[文件] " + (latest.attachment?.name ?: "")
                    },
                    lastMessageAtMs = conversation.lastMessageAtMs,
                    unreadCount = conversation.unreadCount,
                    online = chat.activePeerKey() == conversation.peerKey,
                    hasFiles = recent.any { it.kind == MessageKind.FILE },
                )
            }
            val messages = model.selectedPeer?.let { peer ->
                chat.messages(peer, 0, 200).reversed()
            } ?: emptyList()
            conversations to messages
        }
        model.conversations = loaded.first
        model.messages = loaded.second
        model.unreadTotal = loaded.first.sumOf { it.unreadCount }
        val selected = model.selectedPeer
        if (selected != null && model.conversations.none { it.peerKey == selected }) {
            // 会话被删除/对端换绑：清掉选中态
            model.selectedPeer = null
            model.selectedName = ""
            model.unreadCountOnOpen = 0
        } else {
            val conversation = model.conversations.firstOrNull { it.peerKey == selected }
            val unread = conversation?.unreadCount ?: 0
            if (selected != null && unread > 0 &&
                lifecycle.currentState.isAtLeast(Lifecycle.State.RESUMED)
            ) {
                if (conversation != null) onCancelNotification(conversation.peerName)
                withContext(Dispatchers.IO) { chat.markSeen(selected) }
            }
        }
    }

    val selected = model.selectedPeer
    MessagesScreen(
        state = MessagesUiState(
            conversations = model.conversations,
            selectedPeerKey = selected,
            selectedPeerName = model.selectedName,
            messages = model.messages,
            connected = connected,
            canSend = connected && selected != null && chat.activePeerKey() == selected,
            transportLabel = when {
                !connected -> ""
                transport == LinkKind.LAN -> "局域网"
                transport == LinkKind.BLUETOOTH -> "蓝牙"
                else -> "已连接"
            },
            unreadCountOnOpen = model.unreadCountOnOpen,
            transferProgress = model.transferProgress,
        ),
        onSelectPeer = { item ->
            model.selectedPeer = item.peerKey
            model.selectedName = item.peerName
            model.unreadCountOnOpen = item.unreadCount
            scope.launch(Dispatchers.IO) { chat.markSeen(item.peerKey) }
        },
        onBack = {
            model.selectedPeer = null
            model.selectedName = ""
            model.unreadCountOnOpen = 0
        },
        onSendText = { text ->
            val peer = model.selectedPeer
            if (peer != null) {
                scope.launch(Dispatchers.IO) {
                    if (chat.sendText(peer, text) == null) {
                        onToast(false, "发送失败：会话未连接")
                    }
                }
            }
        },
        onSendAttachment = { uri ->
            val peer = model.selectedPeer
            if (peer != null) {
                scope.launch(Dispatchers.IO) {
                    if (chat.sendAttachment(peer, uri) == null) {
                        onToast(false, "发送失败：未连接或附件队列已满")
                    }
                }
            }
        },
        onOpenAttachment = { path -> onOpenAttachment(path) },
        onRetryMessage = { message ->
            val peer = model.selectedPeer
            if (peer != null) {
                scope.launch(Dispatchers.IO) {
                    val ok = when {
                        message.kind == MessageKind.TEXT ->
                            chat.sendText(peer, message.text) != null
                        message.attachment != null &&
                            message.direction == MessageDirection.OUT -> {
                            val path = message.attachment!!.localPath
                            if (path.isBlank()) {
                                false
                            } else {
                                chat.sendAttachment(
                                    peer,
                                    Uri.parse(path),
                                    message.attachment!!.caption,
                                ) != null
                            }
                        }
                        else -> false
                    }
                    if (!ok) onToast(false, "重试失败：会话未连接或附件不可用")
                }
            }
        },
        onCancelTransfer = {
            scope.launch(Dispatchers.IO) { chat.cancelAttachment() }
        },
        onReconnect = onOpenConnection,
    )
}

private fun AttachmentMeta.categoryLabel(): String {
    val extension = name.substringAfterLast('.', "").lowercase()
    return if (mime.startsWith("image/") ||
        extension in setOf("png", "jpg", "jpeg", "webp", "gif", "bmp", "heic")
    ) {
        "图片"
    } else {
        "文件"
    }
}
package com.fennectools.feature.messages

import com.fennectools.core.chat.*

import android.net.Uri
import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextField
import androidx.compose.material3.TextFieldDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.derivedStateOf
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.luminance
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.fennectools.core.designsystem.MiDimens
import com.fennectools.core.designsystem.MiExt
import com.fennectools.core.designsystem.MiIcon
import com.fennectools.core.designsystem.MiIcons
import com.fennectools.core.designsystem.MiTokens
import com.fennectools.core.designsystem.components.MiButton
import com.fennectools.core.designsystem.components.MiCard
import com.fennectools.core.designsystem.components.MiChip
import com.fennectools.core.designsystem.components.MiDivider
import com.fennectools.core.message.ChatMessage
import com.fennectools.core.message.MessageDirection
import com.fennectools.core.message.MessageKind
import com.fennectools.core.message.TransferState
import kotlinx.coroutines.launch
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId

/**
 * 消息页（0.46.0 改版）：会话列表 / 聊天时间线 / 文件 Tab / 附件面板 / 空态与离线态。
 *
 * 仍为纯无状态组合：数据由 :app MessagesPage（Room 快照）提供，回调交由 MainActivity 装配。
 * 顶栏在会话列表由 AppShell 全局 MiTopBar 承担；进入会话后 AppShell 隐藏全局顶栏，
 * 由本页自绘返回/身份/文件入口头部（对齐参考稿）。
 */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun MessagesScreen(
    state: MessagesUiState,
    onSelectPeer: (ConversationItem) -> Unit,
    onBack: () -> Unit,
    onSendText: (String) -> Unit,
    onSendAttachment: (Uri) -> Unit,
    onOpenAttachment: (String) -> Unit,
    onRetryMessage: (ChatMessage) -> Unit,
    onCancelTransfer: () -> Unit,
    onReconnect: () -> Unit,
) {
    BackHandler(enabled = state.selectedPeerKey != null, onBack = onBack)
    var sheetOpen by remember { mutableStateOf(false) }
    val picker = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) onSendAttachment(uri)
    }

    if (state.selectedPeerKey == null) {
        ConversationList(
            state = state,
            onSelectPeer = onSelectPeer,
            onReconnect = onReconnect,
        )
    } else {
        ChatThread(
            state = state,
            onBack = onBack,
            onSendText = onSendText,
            onOpenAttachment = onOpenAttachment,
            onRetryMessage = onRetryMessage,
            onCancelTransfer = onCancelTransfer,
            onReconnect = onReconnect,
            onAddAttachment = { sheetOpen = true },
        )
    }

    if (sheetOpen) {
        ModalBottomSheet(
            onDismissRequest = { sheetOpen = false },
            containerColor = MaterialTheme.colorScheme.surface,
            shape = RoundedCornerShape(topStart = 26.dp, topEnd = 26.dp),
        ) {
            AttachmentSheet(
                onPick = { mime ->
                    sheetOpen = false
                    picker.launch(arrayOf(mime))
                },
                onDismiss = { sheetOpen = false },
            )
        }
    }
}

/* ================================================================ 会话列表 */

private enum class ConversationFilter(val label: String) {
    ALL("全部"),
    UNREAD("未读"),
    FILES("文件"),
}

@Composable
private fun ConversationList(
    state: MessagesUiState,
    onSelectPeer: (ConversationItem) -> Unit,
    onReconnect: () -> Unit,
) {
    var filter by rememberSaveable { mutableIntStateOf(0) }
    val unreadTotal = state.conversations.sumOf { it.unreadCount }
    val visible = remember(state.conversations, filter) {
        when (ConversationFilter.entries[filter]) {
            ConversationFilter.ALL -> state.conversations
            ConversationFilter.UNREAD -> state.conversations.filter { it.unreadCount > 0 }
            ConversationFilter.FILES -> state.conversations.filter { it.hasFiles }
        }
    }

    Column(
        modifier = Modifier
            .fillMaxSize()
            .padding(
                start = MiDimens.PageHorizontal,
                end = MiDimens.PageHorizontal,
                top = 8.dp,
                bottom = MiDimens.PageBottom,
            ),
    ) {
        if (state.conversations.isEmpty()) {
            InboxEmpty(connected = state.connected, onReconnect = onReconnect)
            return@Column
        }

        Row(
            modifier = Modifier
                .fillMaxWidth()
                .padding(top = 4.dp, bottom = 12.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(7.dp),
        ) {
            ConversationFilter.entries.forEachIndexed { index, option ->
                MiChip(
                    text = option.label,
                    selected = filter == index,
                    onClick = { filter = index },
                    count = if (option == ConversationFilter.UNREAD && unreadTotal > 0) unreadTotal else null,
                )
            }
            Spacer(Modifier.weight(1f))
            Text(
                text = "${visible.size} 个会话",
                style = MaterialTheme.typography.labelSmall.copy(fontSize = 11.sp),
                color = MiExt.textTertiary,
            )
        }

        Column(
            modifier = Modifier
                .fillMaxWidth()
                .weight(1f)
                .verticalScroll(rememberScrollState()),
        ) {
            if (visible.isEmpty()) {
                Text(
                    text = "没有匹配的会话",
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(vertical = 28.dp),
                    style = MaterialTheme.typography.bodySmall,
                    color = MiExt.textTertiary,
                    textAlign = TextAlign.Center,
                )
            } else {
                MiCard(Modifier.fillMaxWidth()) {
                    visible.forEachIndexed { index, conversation ->
                        if (index > 0) MiDivider(startIndent = 74.dp, endIndent = 15.dp)
                        ConversationRow(conversation, state.connected) {
                            onSelectPeer(conversation)
                        }
                    }
                }
            }
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(top = 14.dp),
                horizontalArrangement = Arrangement.Center,
                verticalAlignment = Alignment.CenterVertically,
            ) {
                MiIcon(
                    icon = MiIcons.Shield,
                    contentDescription = null,
                    modifier = Modifier.size(13.dp),
                    tint = MiExt.textTertiary,
                )
                Spacer(Modifier.width(5.dp))
                Text(
                    text = "消息与文件仅保存在本机",
                    style = MaterialTheme.typography.labelSmall.copy(fontSize = 10.5.sp),
                    color = MiExt.textTertiary,
                )
            }
        }
    }
}

@Composable
private fun ConversationRow(
    conversation: ConversationItem,
    connected: Boolean,
    onClick: () -> Unit,
) {
    val online = conversation.online && connected
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clickable(onClick = onClick)
            .padding(horizontal = 15.dp, vertical = 13.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        Box(
            modifier = Modifier.size(48.dp),
            contentAlignment = Alignment.Center,
        ) {
            Box(
                modifier = Modifier
                    .fillMaxSize()
                    .clip(CircleShape)
                    .background(
                        if (online) MiTokens.AccentTint else MaterialTheme.colorScheme.surfaceVariant,
                    ),
                contentAlignment = Alignment.Center,
            ) {
                MiIcon(
                    icon = MiIcons.Monitor,
                    contentDescription = null,
                    modifier = Modifier.size(22.dp),
                    tint = if (online) MiTokens.Accent else MiExt.textTertiary,
                )
            }
            if (online) {
                Box(
                    modifier = Modifier
                        .size(12.dp)
                        .align(Alignment.BottomEnd)
                        .clip(CircleShape)
                        .background(MiTokens.OkSolid)
                        .padding(2.dp),
                )
            }
        }
        Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(4.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(
                    text = conversation.peerName,
                    modifier = Modifier.weight(1f, fill = false),
                    style = MaterialTheme.typography.bodyMedium.copy(
                        fontSize = 15.sp,
                        fontWeight = FontWeight.SemiBold,
                    ),
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
                if (online) {
                    Spacer(Modifier.width(6.dp))
                    Text(
                        text = "在线",
                        modifier = Modifier
                            .clip(CircleShape)
                            .background(MiTokens.OkTint)
                            .padding(horizontal = 6.dp, vertical = 2.dp),
                        style = MaterialTheme.typography.labelSmall.copy(
                            fontSize = 9.5.sp,
                            fontWeight = FontWeight.SemiBold,
                        ),
                        color = MiExt.success,
                    )
                }
                Spacer(Modifier.weight(1f))
                Text(
                    text = MessageTimeline.conversationTimeLabel(
                        conversation.lastMessageAtMs,
                        System.currentTimeMillis(),
                    ),
                    style = MaterialTheme.typography.labelSmall.copy(fontSize = 11.sp),
                    color = MiExt.textTertiary,
                )
            }
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(
                    text = conversation.preview,
                    modifier = Modifier.weight(1f),
                    style = MaterialTheme.typography.bodySmall.copy(
                        fontSize = 12.5.sp,
                        fontWeight = if (conversation.unreadCount > 0) {
                            FontWeight.Medium
                        } else {
                            FontWeight.Normal
                        },
                    ),
                    color = if (conversation.unreadCount > 0) {
                        MaterialTheme.colorScheme.onSurface
                    } else {
                        MaterialTheme.colorScheme.onSurfaceVariant
                    },
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
                if (conversation.unreadCount > 0) {
                    Spacer(Modifier.width(8.dp))
                    Box(
                        modifier = Modifier
                            .clip(CircleShape)
                            .background(MiTokens.Danger)
                            .padding(horizontal = 5.dp, vertical = 1.dp),
                        contentAlignment = Alignment.Center,
                    ) {
                        Text(
                            text = if (conversation.unreadCount > 99) {
                                "99+"
                            } else {
                                conversation.unreadCount.toString()
                            },
                            style = MaterialTheme.typography.labelSmall.copy(
                                fontSize = 10.sp,
                                fontWeight = FontWeight.Bold,
                            ),
                            color = Color.White,
                        )
                    }
                }
            }
        }
    }
}

@Composable
private fun InboxEmpty(connected: Boolean, onReconnect: () -> Unit) {
    Column(
        modifier = Modifier
            .fillMaxSize()
            .padding(horizontal = 28.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.Center,
    ) {
        Box(
            modifier = Modifier
                .size(72.dp)
                .clip(RoundedCornerShape(24.dp))
                .background(MiTokens.AccentTint),
            contentAlignment = Alignment.Center,
        ) {
            MiIcon(
                icon = MiIcons.Chat,
                contentDescription = null,
                modifier = Modifier.size(34.dp),
                tint = MiTokens.Accent,
            )
        }
        Spacer(Modifier.height(16.dp))
        Text("还没有消息", style = MaterialTheme.typography.titleMedium, fontWeight = FontWeight.SemiBold)
        Text(
            text = "连接 PC 后会自动建立会话，手机与电脑之间可互发文本和文件。",
            modifier = Modifier.padding(top = 7.dp, bottom = 22.dp),
            style = MaterialTheme.typography.bodySmall.copy(lineHeight = 20.sp),
            color = MaterialTheme.colorScheme.onSurfaceVariant,
            textAlign = TextAlign.Center,
        )
        if (!connected) {
            MiButton(text = "去连接", onClick = onReconnect)
        }
    }
}

/* ================================================================ 会话 */

@Composable
private fun ChatThread(
    state: MessagesUiState,
    onBack: () -> Unit,
    onSendText: (String) -> Unit,
    onOpenAttachment: (String) -> Unit,
    onRetryMessage: (ChatMessage) -> Unit,
    onCancelTransfer: () -> Unit,
    onReconnect: () -> Unit,
    onAddAttachment: () -> Unit,
) {
    var tab by remember(state.selectedPeerKey) { mutableIntStateOf(0) }
    val fileCount = remember(state.messages) {
        state.messages.count { it.kind == MessageKind.FILE }
    }

    Column(Modifier.fillMaxSize()) {
        ChatHeader(
            state = state,
            fileCount = fileCount,
            onBack = onBack,
            onOpenFiles = { tab = 1 },
        )
        ChatTabs(selected = tab, onSelect = { tab = it })
        if (!state.connected) {
            OfflineBanner(onReconnect = onReconnect)
        }

        if (tab == 0) {
            ChatTimeline(
                state = state,
                modifier = Modifier.weight(1f),
                onOpenAttachment = onOpenAttachment,
                onRetryMessage = onRetryMessage,
                onCancelTransfer = onCancelTransfer,
            )
            Composer(
                canSend = state.canSend,
                peerKey = state.selectedPeerKey,
                onSendText = onSendText,
                onAddAttachment = onAddAttachment,
            )
        } else {
            ConversationFiles(
                state = state,
                modifier = Modifier.weight(1f),
                onOpenAttachment = onOpenAttachment,
                onRetryMessage = onRetryMessage,
            )
        }
    }
}

@Composable
private fun ChatHeader(
    state: MessagesUiState,
    fileCount: Int,
    onBack: () -> Unit,
    onOpenFiles: () -> Unit,
) {
    val online = state.canSend
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .padding(start = 8.dp, end = 14.dp, top = 8.dp, bottom = 8.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        IconCircleButton(MiIcons.ArrowLeft, "返回会话列表", onBack)
        Box(modifier = Modifier.size(38.dp), contentAlignment = Alignment.Center) {
            Box(
                modifier = Modifier
                    .fillMaxSize()
                    .clip(CircleShape)
                    .background(MiTokens.AccentTint),
                contentAlignment = Alignment.Center,
            ) {
                MiIcon(
                    icon = MiIcons.Monitor,
                    contentDescription = null,
                    modifier = Modifier.size(19.dp),
                    tint = MiTokens.Accent,
                )
            }
            if (online) {
                Box(
                    modifier = Modifier
                        .size(11.dp)
                        .align(Alignment.BottomEnd)
                        .clip(CircleShape)
                        .background(MiTokens.OkSolid),
                )
            }
        }
        Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(1.dp)) {
            Text(
                text = state.selectedPeerName.ifBlank { "未知设备" },
                style = MaterialTheme.typography.titleMedium.copy(
                    fontSize = 16.sp,
                    fontWeight = FontWeight.SemiBold,
                ),
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
            Text(
                text = when {
                    state.canSend -> "在线 · ${state.transportLabel.ifBlank { "已连接" }} · 附件自动接收"
                    state.connected -> "该会话未连接，可查看历史"
                    else -> "离线 · 仅可查看历史"
                },
                style = MaterialTheme.typography.labelSmall.copy(fontSize = 10.5.sp),
                color = MiExt.textTertiary,
            )
        }
        Box {
            IconCircleButton(
                MiIcons.Folder,
                "查看会话文件",
                onOpenFiles,
                tint = MaterialTheme.colorScheme.onSurfaceVariant,
            )
            if (fileCount > 0) {
                Box(
                    modifier = Modifier
                        .align(Alignment.TopEnd)
                        .clip(CircleShape)
                        .background(MiTokens.Accent)
                        .padding(horizontal = 4.dp, vertical = 1.dp),
                    contentAlignment = Alignment.Center,
                ) {
                    Text(
                        text = fileCount.coerceAtMost(99).toString(),
                        style = MaterialTheme.typography.labelSmall.copy(
                            fontSize = 8.sp,
                            fontWeight = FontWeight.Bold,
                        ),
                        color = Color.White,
                    )
                }
            }
        }
    }
}

@Composable
private fun IconCircleButton(
    icon: Int,
    contentDescription: String,
    onClick: () -> Unit,
    tint: Color = MaterialTheme.colorScheme.onSurface,
) {
    Box(
        modifier = Modifier
            .size(40.dp)
            .clip(CircleShape)
            .clickable(onClick = onClick),
        contentAlignment = Alignment.Center,
    ) {
        MiIcon(
            icon = icon,
            contentDescription = contentDescription,
            modifier = Modifier.size(22.dp),
            tint = tint,
        )
    }
}

@Composable
private fun ChatTabs(selected: Int, onSelect: (Int) -> Unit) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .padding(horizontal = 22.dp),
        horizontalArrangement = Arrangement.spacedBy(26.dp),
    ) {
        listOf("聊天", "文件").forEachIndexed { index, label ->
            Column(
                modifier = Modifier.clickable { onSelect(index) },
                horizontalAlignment = Alignment.CenterHorizontally,
            ) {
                Text(
                    text = label,
                    modifier = Modifier.padding(top = 9.dp, bottom = 7.dp),
                    style = MaterialTheme.typography.bodyMedium.copy(
                        fontSize = 14.sp,
                        fontWeight = if (selected == index) FontWeight.SemiBold else FontWeight.Medium,
                    ),
                    color = if (selected == index) {
                        MaterialTheme.colorScheme.onSurface
                    } else {
                        MaterialTheme.colorScheme.onSurfaceVariant
                    },
                )
                Box(
                    modifier = Modifier
                        .width(18.dp)
                        .height(3.dp)
                        .clip(CircleShape)
                        .background(if (selected == index) MiTokens.Accent else Color.Transparent),
                )
            }
        }
    }
    MiDivider()
}

@Composable
private fun OfflineBanner(onReconnect: () -> Unit) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .padding(horizontal = 14.dp, vertical = 8.dp)
            .clip(RoundedCornerShape(12.dp))
            .background(MiTokens.WarnTint)
            .padding(horizontal = 12.dp, vertical = 9.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(7.dp),
    ) {
        MiIcon(
            icon = MiIcons.Alert,
            contentDescription = null,
            modifier = Modifier.size(15.dp),
            tint = MiTokens.Warn,
        )
        Text(
            text = "连接已断开 · 可查看历史，重连后可发送",
            modifier = Modifier.weight(1f),
            style = MaterialTheme.typography.labelSmall.copy(fontSize = 11.5.sp, lineHeight = 16.sp),
            color = if (MaterialTheme.colorScheme.background.luminance() < 0.5f) {
                Color(0xFFFFC06A)
            } else {
                Color(0xFFA86100)
            },
        )
        Text(
            text = "重连",
            modifier = Modifier
                .clip(CircleShape)
                .clickable(onClick = onReconnect)
                .padding(horizontal = 4.dp, vertical = 2.dp),
            style = MaterialTheme.typography.labelSmall.copy(
                fontSize = 11.5.sp,
                fontWeight = FontWeight.SemiBold,
            ),
            color = MiTokens.Accent,
        )
    }
}

/* ================================================================ 时间线 */

@Composable
private fun ChatTimeline(
    state: MessagesUiState,
    modifier: Modifier,
    onOpenAttachment: (String) -> Unit,
    onRetryMessage: (ChatMessage) -> Unit,
    onCancelTransfer: () -> Unit,
) {
    val timeline = remember(state.messages, state.unreadCountOnOpen, state.selectedPeerKey) {
        MessageTimeline.build(
            messages = state.messages,
            unreadCountOnOpen = state.unreadCountOnOpen,
            nowMs = System.currentTimeMillis(),
        )
    }
    if (timeline.isEmpty()) {
        Box(modifier.fillMaxWidth(), contentAlignment = Alignment.Center) {
            Text(
                "还没有消息，发第一条吧。",
                style = MaterialTheme.typography.bodySmall,
                color = MiExt.textTertiary,
            )
        }
        return
    }

    val listState = rememberLazyListState()
    val scope = rememberCoroutineScope()
    val atBottom by remember {
        derivedStateOf {
            val info = listState.layoutInfo
            val last = info.visibleItemsInfo.lastOrNull() ?: return@derivedStateOf false
            last.index >= info.totalItemsCount - 1
        }
    }
    var initialScrollDone by remember(state.selectedPeerKey) { mutableStateOf(false) }
    LaunchedEffect(state.selectedPeerKey, timeline.size) {
        if (timeline.isEmpty()) return@LaunchedEffect
        if (!initialScrollDone) {
            listState.scrollToItem(timeline.lastIndex)
            initialScrollDone = true
        } else if (atBottom) {
            listState.animateScrollToItem(timeline.lastIndex)
        }
    }

    Box(modifier.fillMaxWidth(), contentAlignment = Alignment.TopCenter) {
        Box(
            modifier = Modifier
                .widthIn(max = 680.dp)
                .fillMaxHeight()
                .fillMaxWidth(),
        ) {
            LazyColumn(
                state = listState,
                modifier = Modifier.fillMaxSize(),
                contentPadding = PaddingValues(
                    start = MiDimens.PageHorizontal,
                    end = MiDimens.PageHorizontal,
                    top = 8.dp,
                    bottom = 18.dp,
                ),
            ) {
                items(
                    items = timeline,
                    key = { entry ->
                        when (entry) {
                            is TimelineEntry.Day -> "day-" + entry.date
                            TimelineEntry.Unread -> "unread"
                            is TimelineEntry.Item -> "msg-" + entry.message.id
                        }
                    },
                ) { entry ->
                    when (entry) {
                        is TimelineEntry.Day -> MessageDayDivider(entry.label)
                        TimelineEntry.Unread -> UnreadDivider()
                        is TimelineEntry.Item -> MessageRow(
                            message = entry.message,
                            grouped = entry.grouped,
                            transferProgress = state.transferProgress[entry.message.id],
                            onOpenAttachment = onOpenAttachment,
                            onRetryMessage = onRetryMessage,
                            onCancelTransfer = onCancelTransfer,
                        )
                    }
                }
            }
            if (!atBottom) {
                Box(
                    modifier = Modifier
                        .align(Alignment.BottomEnd)
                        .padding(end = 16.dp, bottom = 12.dp)
                        .size(38.dp)
                        .clip(CircleShape)
                        .background(MaterialTheme.colorScheme.surface)
                        .clickable {
                            scope.launch { listState.animateScrollToItem(timeline.lastIndex) }
                        },
                    contentAlignment = Alignment.Center,
                ) {
                    MiIcon(
                        icon = MiIcons.ChevronDown,
                        contentDescription = "回到底部",
                        modifier = Modifier.size(18.dp),
                        tint = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                }
            }
        }
    }
}

/* ================================================================ 输入区 */

@Composable
private fun Composer(
    canSend: Boolean,
    peerKey: String?,
    onSendText: (String) -> Unit,
    onAddAttachment: () -> Unit,
) {
    var draft by rememberSaveable(peerKey) { mutableStateOf("") }
    val sendEnabled = canSend && draft.isNotBlank()
    Box(
        modifier = Modifier.fillMaxWidth(),
        contentAlignment = Alignment.BottomCenter,
    ) {
        Row(
            modifier = Modifier
                .widthIn(max = 680.dp)
                .fillMaxWidth()
                .padding(start = 14.dp, end = 14.dp, top = 8.dp, bottom = 16.dp),
            verticalAlignment = Alignment.Bottom,
            horizontalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            Box(
                modifier = Modifier
                    .size(40.dp)
                    .clip(CircleShape)
                    .background(MaterialTheme.colorScheme.surfaceVariant)
                    .clickable(enabled = canSend, onClick = onAddAttachment),
                contentAlignment = Alignment.Center,
            ) {
                MiIcon(
                    icon = MiIcons.Plus,
                    contentDescription = "添加附件",
                    modifier = Modifier.size(22.dp),
                    tint = if (canSend) {
                        MaterialTheme.colorScheme.onSurface
                    } else {
                        MiExt.textTertiary
                    },
                )
            }
            TextField(
                value = draft,
                onValueChange = { draft = it },
                modifier = Modifier.weight(1f),
                enabled = canSend,
                placeholder = {
                    Text(
                        text = if (canSend) "发消息…" else "连接后可发送",
                        style = MaterialTheme.typography.bodySmall,
                        color = MiExt.textTertiary,
                    )
                },
                shape = RoundedCornerShape(20.dp),
                maxLines = 4,
                colors = TextFieldDefaults.colors(
                    focusedContainerColor = MaterialTheme.colorScheme.surface,
                    unfocusedContainerColor = MaterialTheme.colorScheme.surface,
                    disabledContainerColor = MaterialTheme.colorScheme.surfaceVariant,
                    focusedIndicatorColor = Color.Transparent,
                    unfocusedIndicatorColor = Color.Transparent,
                    disabledIndicatorColor = Color.Transparent,
                ),
            )
            Box(
                modifier = Modifier
                    .size(40.dp)
                    .clip(CircleShape)
                    .background(
                        if (sendEnabled) MiTokens.Accent else MaterialTheme.colorScheme.surfaceVariant,
                    )
                    .clickable(enabled = sendEnabled) {
                        val text = draft.trim()
                        if (text.isNotEmpty()) {
                            onSendText(text)
                            draft = ""
                        }
                    },
                contentAlignment = Alignment.Center,
            ) {
                MiIcon(
                    icon = MiIcons.Send,
                    contentDescription = "发送消息",
                    modifier = Modifier.size(20.dp),
                    tint = if (sendEnabled) Color.White else MiExt.textTertiary,
                )
            }
        }
    }
}

/* ================================================================ 文件 Tab */

private enum class FileFilter(val label: String) {
    ALL("全部"),
    IMAGE("图片"),
    DOC("文档"),
    OTHER("其他"),
}

@Composable
private fun ConversationFiles(
    state: MessagesUiState,
    modifier: Modifier,
    onOpenAttachment: (String) -> Unit,
    onRetryMessage: (ChatMessage) -> Unit,
) {
    var filter by rememberSaveable(state.selectedPeerKey) { mutableIntStateOf(0) }
    val files = remember(state.messages, filter) {
        state.messages
            .filter { it.kind == MessageKind.FILE && it.attachment != null }
            .filter { message ->
                when (FileFilter.entries[filter]) {
                    FileFilter.ALL -> true
                    FileFilter.IMAGE -> message.attachment?.category() == FileCategory.IMAGE
                    FileFilter.DOC -> message.attachment?.category() == FileCategory.DOC
                    FileFilter.OTHER -> message.attachment?.category() == FileCategory.OTHER
                }
            }
            .reversed()
    }
    val groups = remember(files) {
        val today = LocalDate.now()
        val grouped = LinkedHashMap<LocalDate, MutableList<ChatMessage>>()
        files.forEach { message ->
            val date = Instant.ofEpochMilli(message.sentAtMs).atZone(ZoneId.systemDefault()).toLocalDate()
            grouped.getOrPut(date) { mutableListOf() }.add(message)
        }
        grouped.map { (date, messages) -> MessageTimeline.fileDayLabel(date, today) to messages }
    }

    Box(modifier.fillMaxWidth(), contentAlignment = Alignment.TopCenter) {
        Column(
            modifier = Modifier
                .widthIn(max = 680.dp)
                .fillMaxHeight()
                .fillMaxWidth(),
        ) {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .padding(horizontal = MiDimens.PageHorizontal, vertical = 10.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(7.dp),
        ) {
            Text(
                text = "共 ${state.messages.count { it.kind == MessageKind.FILE }} 个文件",
                style = MaterialTheme.typography.labelSmall.copy(fontSize = 11.5.sp),
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
            Spacer(Modifier.weight(1f))
            FileFilter.entries.forEachIndexed { index, option ->
                Box(
                    modifier = Modifier
                        .clip(CircleShape)
                        .background(
                            if (filter == index) MiTokens.AccentTint else MaterialTheme.colorScheme.surfaceVariant,
                        )
                        .clickable { filter = index }
                        .padding(horizontal = 11.dp, vertical = 6.dp),
                ) {
                    Text(
                        text = option.label,
                        style = MaterialTheme.typography.labelSmall.copy(
                            fontSize = 11.5.sp,
                            fontWeight = if (filter == index) FontWeight.SemiBold else FontWeight.Medium,
                        ),
                        color = if (filter == index) {
                            MiTokens.Accent
                        } else {
                            MaterialTheme.colorScheme.onSurfaceVariant
                        },
                    )
                }
            }
        }

        if (files.isEmpty()) {
            Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
                Text(
                    text = "还没有文件。",
                    style = MaterialTheme.typography.bodySmall,
                    color = MiExt.textTertiary,
                )
            }
            return@Column
        }

        LazyColumn(
            modifier = Modifier.fillMaxWidth().weight(1f),
            contentPadding = PaddingValues(
                start = MiDimens.PageHorizontal,
                end = MiDimens.PageHorizontal,
                bottom = 16.dp,
            ),
            verticalArrangement = Arrangement.spacedBy(14.dp),
        ) {
            items(groups, key = { it.first }) { (label, messages) ->
                Column(verticalArrangement = Arrangement.spacedBy(7.dp)) {
                    Text(
                        text = label,
                        modifier = Modifier.padding(start = 4.dp),
                        style = MaterialTheme.typography.labelSmall.copy(fontSize = 10.5.sp),
                        color = MiExt.textTertiary,
                    )
                    MiCard(Modifier.fillMaxWidth()) {
                        messages.forEachIndexed { index, message ->
                            if (index > 0) MiDivider(startIndent = 69.dp, endIndent = 14.dp)
                            FileHistoryRow(
                                message = message,
                                progress = state.transferProgress[message.id],
                                onOpen = {
                                    onOpenAttachment(message.attachment?.localPath.orEmpty())
                                },
                                onRetry = { onRetryMessage(message) },
                            )
                        }
                    }
                }
            }
            item {
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(top = 2.dp),
                    horizontalArrangement = Arrangement.Center,
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    MiIcon(
                        icon = MiIcons.Info,
                        contentDescription = null,
                        modifier = Modifier.size(13.dp),
                        tint = MiExt.textTertiary,
                    )
                    Spacer(Modifier.width(5.dp))
                    Text(
                        text = "文件自动接收，完成后可在本机打开",
                        style = MaterialTheme.typography.labelSmall.copy(fontSize = 10.5.sp),
                        color = MiExt.textTertiary,
                    )
                }
            }
        }
    }
    }
}

@Composable
private fun FileHistoryRow(
    message: ChatMessage,
    progress: Int?,
    onOpen: () -> Unit,
    onRetry: () -> Unit,
) {
    val attachment = message.attachment ?: return
    val category = attachment.category()
    val opened = attachment.localPath.isNotBlank()
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clickable(enabled = opened, onClick = onOpen)
            .padding(horizontal = 14.dp, vertical = 11.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(11.dp),
    ) {
        Box(
            modifier = Modifier
                .size(44.dp)
                .clip(RoundedCornerShape(13.dp))
                .background(
                    when (category) {
                        FileCategory.IMAGE -> MiTokens.AccentTint
                        FileCategory.DOC -> MiTokens.OkTint
                        FileCategory.OTHER -> MiTokens.AccentTint
                    },
                ),
            contentAlignment = Alignment.Center,
        ) {
            if (category == FileCategory.IMAGE && opened) {
                AttachmentThumbnail(
                    path = attachment.localPath,
                    modifier = Modifier.fillMaxSize(),
                )
            } else {
                MiIcon(
                    icon = when (category) {
                        FileCategory.IMAGE -> MiIcons.Image
                        FileCategory.DOC -> MiIcons.Doc
                        FileCategory.OTHER -> if (attachment.mime.startsWith("video/")) {
                            MiIcons.Play
                        } else {
                            MiIcons.Folder
                        }
                    },
                    contentDescription = null,
                    modifier = Modifier.size(21.dp),
                    tint = if (category == FileCategory.DOC) MiTokens.Ok else MiTokens.Accent,
                )
            }
        }
        Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(2.dp)) {
            Text(
                text = attachment.name,
                style = MaterialTheme.typography.bodyMedium.copy(fontSize = 13.5.sp),
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
            Text(
                text = buildString {
                    append(formatBytes(attachment.size))
                    append(" · ")
                    append(attachment.typeLabel())
                    append(" · ")
                    append(
                        when {
                            message.transfer == TransferState.COMPLETED ->
                                if (message.direction == MessageDirection.OUT) {
                                    "已送达"
                                } else {
                                    "已接收"
                                }
                            message.transfer == TransferState.FAILED -> "发送失败"
                            message.transfer == TransferState.CANCELLED -> "已取消"
                            message.transfer == TransferState.NONE -> ""
                            else -> transferText(message.transfer)
                        },
                    )
                    append(" · ")
                    append(MessageTimeline.clockLabel(message.sentAtMs))
                },
                style = MaterialTheme.typography.labelSmall.copy(fontSize = 10.5.sp),
                color = MiExt.textTertiary,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
        }
        when {
            message.transfer == TransferState.SENDING ||
                message.transfer == TransferState.RECEIVING -> {
                Text(
                    text = (progress ?: 0).toString() + "%",
                    style = MaterialTheme.typography.labelSmall.copy(
                        fontSize = 10.sp,
                        fontWeight = FontWeight.Bold,
                    ),
                    color = MiTokens.Accent,
                )
            }
            message.transfer == TransferState.FAILED ||
                message.transfer == TransferState.CANCELLED -> {
                Box(
                    modifier = Modifier
                        .size(19.dp)
                        .clip(CircleShape)
                        .background(MiTokens.Danger)
                        .clickable(onClick = onRetry),
                    contentAlignment = Alignment.Center,
                ) {
                    MiIcon(
                        icon = MiIcons.Alert,
                        contentDescription = "重试",
                        modifier = Modifier.size(12.dp),
                        tint = Color.White,
                    )
                }
            }
            else -> {
                Box(
                    modifier = Modifier
                        .size(19.dp)
                        .clip(CircleShape)
                        .background(MiTokens.OkSolid),
                    contentAlignment = Alignment.Center,
                ) {
                    MiIcon(
                        icon = if (message.direction == MessageDirection.IN) {
                            MiIcons.Download
                        } else {
                            MiIcons.Check
                        },
                        contentDescription = "已完成",
                        modifier = Modifier.size(11.dp),
                        tint = Color.White,
                    )
                }
            }
        }
    }
}

/* ================================================================ 附件面板 */

@Composable
private fun AttachmentSheet(onPick: (String) -> Unit, onDismiss: () -> Unit) {
    Column(
        modifier = Modifier
            .fillMaxWidth()
            .padding(horizontal = 16.dp, vertical = 8.dp),
    ) {
        Text(
            text = "发送附件",
            modifier = Modifier.padding(start = 4.dp, bottom = 12.dp),
            style = MaterialTheme.typography.titleMedium.copy(
                fontSize = 16.sp,
                fontWeight = FontWeight.SemiBold,
            ),
        )
        AttachmentOption(
            icon = MiIcons.Folder,
            tint = MiTokens.Accent,
            tintBackground = MiTokens.AccentTint,
            title = "文件",
            subtitle = "任意类型，自动接收",
            onClick = { onPick("*/*") },
        )
        Spacer(Modifier.height(8.dp))
        AttachmentOption(
            icon = MiIcons.Image,
            tint = MiExt.success,
            tintBackground = MiTokens.OkTint,
            title = "图片",
            subtitle = "相册选择，带缩略图",
            onClick = { onPick("image/*") },
        )
        Spacer(Modifier.height(10.dp))
        Surface(
            modifier = Modifier
                .fillMaxWidth()
                .clickable(onClick = onDismiss),
            shape = RoundedCornerShape(16.dp),
            color = MaterialTheme.colorScheme.surfaceVariant,
        ) {
            Text(
                text = "取消",
                modifier = Modifier.padding(vertical = 13.dp),
                style = MaterialTheme.typography.bodyMedium.copy(
                    fontSize = 14.sp,
                    fontWeight = FontWeight.SemiBold,
                ),
                color = MiTokens.Accent,
                textAlign = TextAlign.Center,
            )
        }
        Spacer(Modifier.height(14.dp))
    }
}

@Composable
private fun AttachmentOption(
    icon: Int,
    tint: Color,
    tintBackground: Color,
    title: String,
    subtitle: String,
    onClick: () -> Unit,
) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(16.dp))
            .background(MaterialTheme.colorScheme.surfaceVariant)
            .clickable(onClick = onClick)
            .padding(horizontal = 13.dp, vertical = 11.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        Box(
            modifier = Modifier
                .size(40.dp)
                .clip(RoundedCornerShape(12.dp))
                .background(tintBackground),
            contentAlignment = Alignment.Center,
        ) {
            MiIcon(
                icon = icon,
                contentDescription = null,
                modifier = Modifier.size(23.dp),
                tint = tint,
            )
        }
        Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(2.dp)) {
            Text(
                text = title,
                style = MaterialTheme.typography.bodyMedium.copy(
                    fontSize = 14.sp,
                    fontWeight = FontWeight.SemiBold,
                ),
            )
            Text(
                text = subtitle,
                style = MaterialTheme.typography.labelSmall.copy(fontSize = 11.sp),
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
        MiIcon(
            icon = MiIcons.ChevronRight,
            contentDescription = null,
            modifier = Modifier.size(17.dp),
            tint = MiExt.textTertiary,
        )
    }
}
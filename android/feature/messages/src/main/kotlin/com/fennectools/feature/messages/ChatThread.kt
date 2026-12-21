package com.fennectools.feature.messages

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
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
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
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
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlinx.coroutines.launch
import com.fennectools.core.chat.*
import com.fennectools.core.designsystem.MiDimens
import com.fennectools.core.designsystem.MiExt
import com.fennectools.core.designsystem.MiIcon
import com.fennectools.core.designsystem.MiIcons
import com.fennectools.core.designsystem.MiTokens
import com.fennectools.core.designsystem.components.MiDivider
import com.fennectools.core.message.ChatMessage
import com.fennectools.core.message.MessageKind

/* ================================================================ 会话 */

@Composable
internal fun ChatThread(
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


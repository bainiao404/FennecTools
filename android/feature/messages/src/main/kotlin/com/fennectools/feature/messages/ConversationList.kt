package com.fennectools.feature.messages

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.fennectools.core.chat.*
import com.fennectools.core.designsystem.MiDimens
import com.fennectools.core.designsystem.MiExt
import com.fennectools.core.designsystem.MiIcon
import com.fennectools.core.designsystem.MiIcons
import com.fennectools.core.designsystem.MiTokens
import com.fennectools.core.designsystem.components.MiButton
import com.fennectools.core.designsystem.components.MiCard
import com.fennectools.core.designsystem.components.MiChip
import com.fennectools.core.designsystem.components.MiDivider

/* ================================================================ 会话列表 */

private enum class ConversationFilter(val label: String) {
    ALL("全部"),
    UNREAD("未读"),
    FILES("文件"),
}

@Composable
internal fun ConversationList(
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


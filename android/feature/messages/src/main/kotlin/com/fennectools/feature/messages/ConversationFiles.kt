package com.fennectools.feature.messages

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
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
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
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId
import com.fennectools.core.chat.*
import com.fennectools.core.designsystem.MiDimens
import com.fennectools.core.designsystem.MiExt
import com.fennectools.core.designsystem.MiIcon
import com.fennectools.core.designsystem.MiIcons
import com.fennectools.core.designsystem.MiTokens
import com.fennectools.core.designsystem.components.MiCard
import com.fennectools.core.designsystem.components.MiDivider
import com.fennectools.core.message.ChatMessage
import com.fennectools.core.message.MessageDirection
import com.fennectools.core.message.MessageKind
import com.fennectools.core.message.TransferState

/* ================================================================ 文件 Tab */

private enum class FileFilter(val label: String) {
    ALL("全部"),
    IMAGE("图片"),
    DOC("文档"),
    OTHER("其他"),
}

@Composable
internal fun ConversationFiles(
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


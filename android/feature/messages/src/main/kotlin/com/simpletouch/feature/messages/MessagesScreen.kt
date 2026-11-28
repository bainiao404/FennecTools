package com.simpletouch.feature.messages

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.net.Uri
import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.animateScrollBy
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
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Tab
import androidx.compose.material3.TabRow
import androidx.compose.material3.Text
import androidx.compose.material3.TextField
import androidx.compose.material3.TextFieldDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.simpletouch.designsystem.MiDimens
import com.simpletouch.designsystem.MiExt
import com.simpletouch.designsystem.MiIcon
import com.simpletouch.designsystem.MiIcons
import com.simpletouch.designsystem.MiTokens
import com.simpletouch.designsystem.components.MiCard
import com.simpletouch.message.AttachmentMeta
import com.simpletouch.message.ChatMessage
import com.simpletouch.message.DeliveryState
import com.simpletouch.message.MessageDirection
import com.simpletouch.message.MessageKind
import com.simpletouch.message.TransferState
import java.io.File
import java.io.FileInputStream
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

/**
 * 消息页（0.40.0）：未选择会话时展示会话列表；选择后进入聊天线程（聊天/文件 tab）。
 * 纯无状态组合：数据由 :app ChatController/Room 提供，回调交由 MainActivity 装配。
 */
@Composable
fun MessagesScreen(
    state: MessagesUiState,
    onSelectPeer: (ConversationItem) -> Unit,
    onBack: () -> Unit,
    onSendText: (String) -> Unit,
    onSendAttachment: (Uri) -> Unit,
    onOpenAttachment: (String) -> Unit,
) {
    BackHandler(enabled = state.selectedPeerKey != null, onBack = onBack)
    if (state.selectedPeerKey == null) {
        ConversationList(state, onSelectPeer)
    } else {
        ChatThread(state, onBack, onSendText, onSendAttachment, onOpenAttachment)
    }
}

@Composable
private fun ConversationList(state: MessagesUiState, onSelectPeer: (ConversationItem) -> Unit) {
    Column(
        modifier = Modifier
            .fillMaxSize()
            .padding(
                start = MiDimens.PageHorizontal,
                end = MiDimens.PageHorizontal,
                top = MiDimens.PageTop,
                bottom = MiDimens.PageBottom,
            ),
        verticalArrangement = Arrangement.spacedBy(MiDimens.CardGap),
    ) {
        if (state.conversations.isEmpty()) {
            MiCard(Modifier.fillMaxWidth()) {
                Column(
                    Modifier
                        .fillMaxWidth()
                        .padding(24.dp),
                    horizontalAlignment = Alignment.CenterHorizontally,
                    verticalArrangement = Arrangement.spacedBy(8.dp),
                ) {
                    MiIcon(
                        MiIcons.Chat,
                        contentDescription = null,
                        tint = MiTokens.Text3,
                        modifier = Modifier.size(36.dp),
                    )
                    Text("暂无会话", style = MaterialTheme.typography.titleSmall)
                    Text(
                        if (state.connected) "连接成功后可在此收发消息与附件。"
                        else "先连接 PC，之后收到的消息会保存在这里。",
                        style = MaterialTheme.typography.bodySmall,
                        color = MiExt.textTertiary,
                        textAlign = TextAlign.Center,
                    )
                }
            }
        } else {
            LazyColumn(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                items(state.conversations, key = { it.peerKey }) { conversation ->
                    ConversationRow(conversation) { onSelectPeer(conversation) }
                }
            }
        }
    }
}

@Composable
private fun ConversationRow(conversation: ConversationItem, onClick: () -> Unit) {
    MiCard(
        Modifier
            .fillMaxWidth()
            .clickable(onClick = onClick),
    ) {
        Row(
            Modifier
                .fillMaxWidth()
                .padding(horizontal = 16.dp, vertical = 13.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(12.dp),
        ) {
            Box(
                Modifier
                    .size(46.dp)
                    .clip(CircleShape)
                    .background(MiTokens.AccentTint),
                contentAlignment = Alignment.Center,
            ) {
                Text(
                    conversation.peerName.take(1).ifBlank { "?" },
                    color = MiTokens.Accent,
                    fontWeight = FontWeight.SemiBold,
                    fontSize = 17.sp,
                )
            }
            Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(2.dp)) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text(
                        conversation.peerName,
                        style = MaterialTheme.typography.titleSmall,
                        fontWeight = FontWeight.SemiBold,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                        modifier = Modifier.weight(1f),
                    )
                    Text(
                        formatConversationTime(conversation.lastMessageAtMs),
                        style = MaterialTheme.typography.labelSmall,
                        color = MiExt.textTertiary,
                    )
                }
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text(
                        conversation.preview,
                        style = MaterialTheme.typography.bodySmall,
                        color = MiExt.textTertiary,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                        modifier = Modifier.weight(1f),
                    )
                    if (conversation.unreadCount > 0) {
                        Spacer(Modifier.width(8.dp))
                        Box(
                            Modifier
                                .size(20.dp)
                                .clip(CircleShape)
                                .background(MiTokens.Danger),
                            contentAlignment = Alignment.Center,
                        ) {
                            Text(
                                if (conversation.unreadCount > 99) "99"
                                else conversation.unreadCount.toString(),
                                color = Color.White,
                                fontSize = 10.sp,
                                fontWeight = FontWeight.SemiBold,
                            )
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun ChatThread(
    state: MessagesUiState,
    onBack: () -> Unit,
    onSendText: (String) -> Unit,
    onSendAttachment: (Uri) -> Unit,
    onOpenAttachment: (String) -> Unit,
) {
    var tab by remember(state.selectedPeerKey) { mutableIntStateOf(0) }
    val picker = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) onSendAttachment(uri)
    }

    Column(Modifier.fillMaxSize()) {
        Row(
            Modifier
                .fillMaxWidth()
                .padding(start = 8.dp, end = MiDimens.PageHorizontal, top = MiDimens.PageTop),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            IconButton(onClick = onBack) {
                MiIcon(MiIcons.ArrowLeft, contentDescription = "返回会话列表")
            }
            Box(
                Modifier
                    .size(38.dp)
                    .clip(CircleShape)
                    .background(MiTokens.AccentTint),
                contentAlignment = Alignment.Center,
            ) {
                Text(
                    state.selectedPeerName.take(1).ifBlank { "?" },
                    color = MiTokens.Accent,
                    fontWeight = FontWeight.SemiBold,
                )
            }
            Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(1.dp)) {
                Text(
                    state.selectedPeerName,
                    style = MaterialTheme.typography.titleMedium,
                    fontWeight = FontWeight.SemiBold,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
                Text(
                    if (state.canSend) "在线 · 附件自动接收"
                    else if (state.connected) "该会话未连接，可查看历史"
                    else "离线 · 连接后可发送",
                    style = MaterialTheme.typography.labelSmall,
                    color = MiExt.textTertiary,
                )
            }
        }

        TabRow(
            selectedTabIndex = tab,
            containerColor = Color.Transparent,
            divider = {},
            modifier = Modifier.padding(horizontal = MiDimens.PageHorizontal),
        ) {
            Tab(selected = tab == 0, onClick = { tab = 0 }) {
                Text(
                    "聊天",
                    modifier = Modifier.padding(vertical = 10.dp),
                    fontWeight = if (tab == 0) FontWeight.SemiBold else FontWeight.Normal,
                )
            }
            Tab(selected = tab == 1, onClick = { tab = 1 }) {
                Text(
                    "文件",
                    modifier = Modifier.padding(vertical = 10.dp),
                    fontWeight = if (tab == 1) FontWeight.SemiBold else FontWeight.Normal,
                )
            }
        }

        if (tab == 0) {
            ChatMessages(state, onOpenAttachment, Modifier.weight(1f))
            Composer(state, onSendText, onSendAttachment, picker::launch)
        } else {
            FileHistory(state, onOpenAttachment, Modifier.weight(1f))
        }
    }
}

@Composable
private fun ChatMessages(
    state: MessagesUiState,
    onOpenAttachment: (String) -> Unit,
    modifier: Modifier,
) {
    if (state.messages.isEmpty()) {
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
    LaunchedEffect(state.messages.size, state.selectedPeerKey) {
        if (state.messages.isNotEmpty()) {
            listState.animateScrollToItem(state.messages.lastIndex)
            listState.animateScrollBy(2000f)
        }
    }
    LazyColumn(
        modifier = modifier
            .fillMaxWidth()
            .padding(horizontal = MiDimens.PageHorizontal),
        state = listState,
        verticalArrangement = Arrangement.spacedBy(10.dp),
        contentPadding = androidx.compose.foundation.layout.PaddingValues(top = 8.dp, bottom = 20.dp),
    ) {
        items(state.messages, key = { it.id }) { message ->
            MessageRow(message, onOpenAttachment)
        }
    }
}

@Composable
private fun MessageRow(message: ChatMessage, onOpenAttachment: (String) -> Unit) {
    val outgoing = message.direction == MessageDirection.OUT
    Row(
        Modifier.fillMaxWidth(),
        horizontalArrangement = if (outgoing) Arrangement.End else Arrangement.Start,
    ) {
        Column(
            modifier = Modifier.widthIn(max = 330.dp),
            horizontalAlignment = if (outgoing) Alignment.End else Alignment.Start,
            verticalArrangement = Arrangement.spacedBy(3.dp),
        ) {
            if (message.kind == MessageKind.FILE && message.attachment != null) {
                FileBubble(message, message.attachment!!, onOpenAttachment)
            } else {
                Surface(
                    shape = RoundedCornerShape(16.dp),
                    color = if (outgoing) MiTokens.Accent else MaterialTheme.colorScheme.surfaceVariant,
                ) {
                    Text(
                        message.text,
                        modifier = Modifier.padding(horizontal = 14.dp, vertical = 10.dp),
                        style = MaterialTheme.typography.bodyMedium,
                        color = if (outgoing) Color.White else MaterialTheme.colorScheme.onSurface,
                    )
                }
            }
            Text(
                messageMeta(message),
                style = MaterialTheme.typography.labelSmall,
                color = MiExt.textTertiary,
                modifier = Modifier.padding(horizontal = 4.dp),
            )
        }
    }
}

@Composable
private fun FileBubble(
    message: ChatMessage,
    attachment: AttachmentMeta,
    onOpenAttachment: (String) -> Unit,
) {
    val path = attachment.localPath
    MiCard(
        Modifier
            .widthIn(min = 220.dp, max = 320.dp)
            .clickable(enabled = path.isNotBlank()) { onOpenAttachment(path) },
    ) {
        if (isImage(attachment) && path.isNotBlank()) {
            AttachmentThumbnail(
                path,
                Modifier
                    .fillMaxWidth()
                    .height(150.dp),
            )
        }
        Column(Modifier.padding(horizontal = 14.dp, vertical = 11.dp)) {
            Text(
                attachment.name,
                style = MaterialTheme.typography.bodyMedium,
                fontWeight = FontWeight.Medium,
                maxLines = 2,
                overflow = TextOverflow.Ellipsis,
            )
            Spacer(Modifier.height(3.dp))
            Text(
                formatBytes(attachment.size) + fileStatusSuffix(message),
                style = MaterialTheme.typography.labelSmall,
                color = MiExt.textTertiary,
            )
        }
    }
}

@Composable
private fun Composer(
    state: MessagesUiState,
    onSendText: (String) -> Unit,
    onSendAttachment: (Uri) -> Unit,
    pickAttachment: (Array<String>) -> Unit,
) {
    var draft by remember(state.selectedPeerKey) { mutableStateOf("") }
    val canSend = state.canSend && draft.isNotBlank()
    Row(
        Modifier
            .fillMaxWidth()
            .padding(
                start = MiDimens.PageHorizontal,
                end = MiDimens.PageHorizontal,
                top = 6.dp,
                bottom = MiDimens.PageBottom,
            ),
        verticalAlignment = Alignment.Bottom,
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        TextField(
            value = draft,
            onValueChange = { draft = it },
            modifier = Modifier.weight(1f),
            enabled = state.canSend,
            placeholder = {
                Text(
                    if (state.canSend) "输入消息…" else "连接该会话后可发送",
                    style = MaterialTheme.typography.bodySmall,
                    color = MiExt.textTertiary,
                )
            },
            shape = RoundedCornerShape(20.dp),
            maxLines = 4,
            colors = TextFieldDefaults.colors(
                focusedContainerColor = MaterialTheme.colorScheme.surfaceVariant,
                unfocusedContainerColor = MaterialTheme.colorScheme.surfaceVariant,
                disabledContainerColor = MaterialTheme.colorScheme.surfaceVariant,
                focusedIndicatorColor = Color.Transparent,
                unfocusedIndicatorColor = Color.Transparent,
                disabledIndicatorColor = Color.Transparent,
            ),
        )
        IconButton(
            onClick = { pickAttachment(arrayOf("*/*")) },
            enabled = state.canSend,
        ) {
            MiIcon(
                MiIcons.Folder,
                contentDescription = "发送附件",
                tint = if (state.canSend) MaterialTheme.colorScheme.onSurfaceVariant else MiTokens.Text3,
            )
        }
        IconButton(
            onClick = {
                val text = draft.trim()
                if (text.isNotEmpty()) {
                    onSendText(text)
                    draft = ""
                }
            },
            enabled = canSend,
        ) {
            MiIcon(
                MiIcons.Send,
                contentDescription = "发送消息",
                tint = if (canSend) MiTokens.Accent else MiTokens.Text3,
            )
        }
    }
}

@Composable
private fun FileHistory(
    state: MessagesUiState,
    onOpenAttachment: (String) -> Unit,
    modifier: Modifier,
) {
    val files = state.messages.filter {
        it.kind == MessageKind.FILE && it.attachment != null
    }.reversed()
    if (files.isEmpty()) {
        Box(modifier.fillMaxWidth(), contentAlignment = Alignment.Center) {
            Text(
                "还没有文件。",
                style = MaterialTheme.typography.bodySmall,
                color = MiExt.textTertiary,
            )
        }
        return
    }
    LazyColumn(
        modifier = modifier
            .fillMaxWidth()
            .padding(horizontal = MiDimens.PageHorizontal),
        verticalArrangement = Arrangement.spacedBy(10.dp),
        contentPadding = androidx.compose.foundation.layout.PaddingValues(top = 8.dp, bottom = 20.dp),
    ) {
        items(files, key = { it.id }) { message ->
            val attachment = message.attachment ?: return@items
            MiCard(
                Modifier
                    .fillMaxWidth()
                    .clickable(enabled = attachment.localPath.isNotBlank()) {
                        onOpenAttachment(attachment.localPath)
                    },
            ) {
                Row(
                    Modifier.padding(horizontal = 15.dp, vertical = 12.dp),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(12.dp),
                ) {
                    Box(
                        Modifier
                            .size(40.dp)
                            .clip(RoundedCornerShape(12.dp))
                            .background(MiTokens.AccentTint),
                        contentAlignment = Alignment.Center,
                    ) {
                        MiIcon(
                            if (isImage(attachment)) MiIcons.Image else MiIcons.Doc,
                            contentDescription = null,
                            tint = MiTokens.Accent,
                        )
                    }
                    Column(Modifier.weight(1f)) {
                        Text(
                            attachment.name,
                            style = MaterialTheme.typography.bodyMedium,
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis,
                        )
                        Text(
                            formatConversationTime(message.sentAtMs) + " · " +
                                formatBytes(attachment.size) + fileStatusSuffix(message),
                            style = MaterialTheme.typography.labelSmall,
                            color = MiExt.textTertiary,
                        )
                    }
                }
            }
        }
    }
}

@Composable
private fun AttachmentThumbnail(path: String, modifier: Modifier) {
    val context = LocalContext.current
    val bitmap by produceState<ImageBitmap?>(initialValue = null, path) {
        value = withContext(Dispatchers.IO) { loadThumbnail(context, path) }
    }
    val image = bitmap
    if (image != null) {
        Image(
            bitmap = image,
            contentDescription = null,
            modifier = modifier,
            contentScale = ContentScale.Crop,
        )
    }
}

private fun loadThumbnail(context: Context, path: String): ImageBitmap? {
    return try {
        val uri = Uri.parse(path)
        val opener: () -> java.io.InputStream = {
            if (uri.scheme == "content") {
                context.contentResolver.openInputStream(uri)
                    ?: throw java.io.IOException("无法打开 $path")
            } else {
                FileInputStream(File(path))
            }
        }
        val bounds = BitmapFactory.Options().apply { inJustDecodeBounds = true }
        opener().use { BitmapFactory.decodeStream(it, null, bounds) }
        if (bounds.outWidth <= 0 || bounds.outHeight <= 0) return null
        var sample = 1
        while (bounds.outWidth / sample > 1024 || bounds.outHeight / sample > 1024) {
            sample *= 2
        }
        val options = BitmapFactory.Options().apply { inSampleSize = sample }
        val bitmap: Bitmap? = opener().use { BitmapFactory.decodeStream(it, null, options) }
        bitmap?.asImageBitmap()
    } catch (_: Exception) {
        null
    }
}

private fun isImage(attachment: AttachmentMeta): Boolean {
    if (attachment.mime.startsWith("image/")) return true
    val extension = attachment.name.substringAfterLast('.', "").lowercase()
    return extension in setOf("png", "jpg", "jpeg", "webp", "gif", "bmp")
}

private fun fileStatusSuffix(message: ChatMessage): String = when (message.transfer) {
    TransferState.COMPLETED ->
        if (message.direction == MessageDirection.OUT) " · 已送达" else " · 已接收"
    TransferState.NONE -> ""
    else -> " · " + transferText(message.transfer)
}

private fun messageMeta(message: ChatMessage): String {
    val time = formatClock(message.sentAtMs)
    return if (message.kind == MessageKind.FILE) {
        when (message.transfer) {
            TransferState.COMPLETED ->
                time + if (message.direction == MessageDirection.OUT) " · 已送达" else " · 已接收"
            TransferState.NONE -> time
            else -> time + " · " + transferText(message.transfer)
        }
    } else if (message.direction == MessageDirection.OUT) {
        time + " · " + when (message.delivery) {
            DeliveryState.SENT -> "已发送"
            DeliveryState.DELIVERED -> "已送达"
            DeliveryState.FAILED -> "发送失败"
        }
    } else {
        time + " · 已接收"
    }
}

private fun transferText(state: TransferState): String = when (state) {
    TransferState.QUEUED -> "排队中"
    TransferState.SENDING -> "发送中"
    TransferState.WAIT_ACCEPT -> "等待接收"
    TransferState.RECEIVING -> "接收中"
    TransferState.COMPLETED -> "已完成"
    TransferState.FAILED -> "失败"
    TransferState.CANCELLED -> "已取消"
    TransferState.NONE -> ""
}

private fun formatConversationTime(ms: Long): String {
    if (ms <= 0) return ""
    return SimpleDateFormat("MM-dd HH:mm", Locale.getDefault()).format(Date(ms))
}

private fun formatClock(ms: Long): String =
    SimpleDateFormat("HH:mm", Locale.getDefault()).format(Date(ms))

private fun formatBytes(bytes: Long): String {
    if (bytes < 1024) return "$bytes B"
    val kb = bytes / 1024.0
    if (kb < 1024) return "%.1f KB".format(kb)
    val mb = kb / 1024.0
    if (mb < 1024) return "%.2f MB".format(mb)
    return "%.2f GB".format(mb / 1024.0)
}
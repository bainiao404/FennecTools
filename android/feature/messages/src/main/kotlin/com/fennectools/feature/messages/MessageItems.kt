package com.fennectools.feature.messages

import com.fennectools.core.chat.*

import android.content.Context
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.net.Uri
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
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
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.fennectools.core.designsystem.MiExt
import com.fennectools.core.designsystem.MiIcon
import com.fennectools.core.designsystem.MiIcons
import com.fennectools.core.designsystem.MiTokens
import com.fennectools.core.message.AttachmentMeta
import com.fennectools.core.message.ChatMessage
import com.fennectools.core.message.DeliveryState
import com.fennectools.core.message.MessageDirection
import com.fennectools.core.message.MessageKind
import com.fennectools.core.message.TransferState
import java.io.File
import java.io.FileInputStream
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

/** 文件类别（文件 Tab 筛选与类型图标）。 */
internal enum class FileCategory { IMAGE, DOC, OTHER }

internal val IMAGE_EXTENSIONS = setOf("png", "jpg", "jpeg", "webp", "gif", "bmp", "heic")
private val DOC_EXTENSIONS = setOf(
    "pdf", "doc", "docx", "txt", "md", "rtf", "csv", "xls", "xlsx", "ppt", "pptx",
)

internal fun AttachmentMeta.category(): FileCategory {
    val extension = name.substringAfterLast('.', "").lowercase()
    if (mime.startsWith("image/") || extension in IMAGE_EXTENSIONS) return FileCategory.IMAGE
    if (mime.startsWith("text/") || extension in DOC_EXTENSIONS) return FileCategory.DOC
    return FileCategory.OTHER
}

internal fun AttachmentMeta.typeLabel(): String = when (category()) {
    FileCategory.IMAGE -> "图片"
    FileCategory.DOC -> "文档"
    FileCategory.OTHER -> when {
        mime.startsWith("video/") -> "视频"
        mime.startsWith("audio/") -> "音频"
        else -> "文件"
    }
}

internal fun formatBytes(bytes: Long): String {
    if (bytes < 1024) return "$bytes B"
    val kb = bytes / 1024.0
    if (kb < 1024) return "%.1f KB".format(kb)
    val mb = kb / 1024.0
    if (mb < 1024) return "%.2f MB".format(mb)
    return "%.2f GB".format(mb / 1024.0)
}

internal fun transferText(state: TransferState): String = when (state) {
    TransferState.QUEUED -> "排队中"
    TransferState.SENDING -> "发送中"
    TransferState.WAIT_ACCEPT -> "等待对方接收"
    TransferState.RECEIVING -> "接收中"
    TransferState.COMPLETED -> "已完成"
    TransferState.FAILED -> "失败"
    TransferState.CANCELLED -> "已取消"
    TransferState.NONE -> ""
}

/** 日期分隔胶囊（今天/昨天/日期）。 */
@Composable
internal fun MessageDayDivider(label: String) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .padding(top = 12.dp, bottom = 10.dp),
        horizontalArrangement = Arrangement.Center,
    ) {
        Text(
            text = label,
            modifier = Modifier
                .clip(CircleShape)
                .background(MaterialTheme.colorScheme.surfaceVariant)
                .padding(horizontal = 10.dp, vertical = 3.dp),
            style = MaterialTheme.typography.labelSmall.copy(fontSize = 10.sp),
            color = MiExt.textTertiary,
        )
    }
}

/** 「以下是新消息」分隔线。 */
@Composable
internal fun UnreadDivider() {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .padding(top = 10.dp, bottom = 12.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(10.dp),
    ) {
        Box(
            Modifier
                .weight(1f)
                .height(1.dp)
                .background(MiTokens.Accent.copy(alpha = 0.22f)),
        )
        Text(
            text = "以下是新消息",
            style = MaterialTheme.typography.labelSmall.copy(
                fontSize = 10.sp,
                fontWeight = FontWeight.SemiBold,
            ),
            color = MiTokens.Accent,
        )
        Box(
            Modifier
                .weight(1f)
                .height(1.dp)
                .background(MiTokens.Accent.copy(alpha = 0.22f)),
        )
    }
}

/** 文本/文件气泡行（方向对齐 + 组内间距 + 元信息）。 */
@Composable
internal fun MessageRow(
    message: ChatMessage,
    grouped: Boolean,
    transferProgress: Int?,
    onOpenAttachment: (String) -> Unit,
    onRetryMessage: (ChatMessage) -> Unit,
    onCancelTransfer: () -> Unit,
) {
    val outgoing = message.direction == MessageDirection.OUT
    Column(
        modifier = Modifier
            .fillMaxWidth()
            .padding(top = if (grouped) 4.dp else 12.dp),
        horizontalAlignment = if (outgoing) Alignment.End else Alignment.Start,
    ) {
        if (message.kind == MessageKind.FILE && message.attachment != null) {
            FileBubble(
                message = message,
                attachment = message.attachment!!,
                progress = transferProgress,
                onOpen = { onOpenAttachment(message.attachment!!.localPath) },
                onRetry = { onRetryMessage(message) },
                onCancel = onCancelTransfer,
            )
        } else {
            TextBubble(message, outgoing)
        }
        MessageMeta(message, outgoing, onRetry = { onRetryMessage(message) })
    }
}

@Composable
private fun TextBubble(message: ChatMessage, outgoing: Boolean) {
    val shape = RoundedCornerShape(
        topStart = 18.dp,
        topEnd = 18.dp,
        bottomEnd = if (outgoing) 6.dp else 18.dp,
        bottomStart = if (outgoing) 18.dp else 6.dp,
    )
    Surface(
        modifier = Modifier.widthIn(max = 330.dp),
        shape = shape,
        color = if (outgoing) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.surface,
        contentColor = if (outgoing) Color.White else MaterialTheme.colorScheme.onSurface,
        border = if (outgoing) null else BorderStroke(1.dp, MiExt.divider),
        shadowElevation = if (outgoing) 0.dp else 1.dp,
        tonalElevation = 0.dp,
    ) {
        Text(
            text = message.text,
            modifier = Modifier.padding(horizontal = 14.dp, vertical = 10.dp),
            style = MaterialTheme.typography.bodyMedium.copy(fontSize = 14.5.sp, lineHeight = 21.sp),
        )
    }
}

/** 元信息：时间 + 送达勾 + 失败重试。 */
@Composable
private fun MessageMeta(message: ChatMessage, outgoing: Boolean, onRetry: () -> Unit) {
    Row(
        modifier = Modifier.padding(top = 4.dp, start = 3.dp, end = 3.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(3.dp),
    ) {
        Text(
            text = MessageTimeline.clockLabel(message.sentAtMs),
            style = MaterialTheme.typography.labelSmall.copy(fontSize = 10.sp),
            color = MiExt.textTertiary,
        )
        if (message.kind == MessageKind.TEXT && outgoing) {
            when (message.delivery) {
                DeliveryState.SENT -> DeliveryTicks("已发送", MiIcons.Check, MiTokens.Accent)
                DeliveryState.DELIVERED -> DeliveryTicks("已送达", MiIcons.Checks, MiTokens.Accent)
                DeliveryState.FAILED -> {
                    Text(
                        text = "发送失败 · 重试",
                        modifier = Modifier
                            .clip(CircleShape)
                            .clickable(onClick = onRetry)
                            .padding(horizontal = 4.dp, vertical = 2.dp),
                        style = MaterialTheme.typography.labelSmall.copy(
                            fontSize = 10.sp,
                            fontWeight = FontWeight.SemiBold,
                        ),
                        color = MiTokens.Danger,
                    )
                }
            }
        }
    }
}

@Composable
private fun DeliveryTicks(label: String, icon: Int, tint: Color) {
    MiIcon(
        icon = icon,
        contentDescription = label,
        modifier = Modifier
            .size(12.dp)
            .semantics { contentDescription = label },
        tint = tint,
    )
}

/** 文件气泡（图片缩略图 / 文件卡 + 进度 + 就地操作）。 */
@Composable
private fun FileBubble(
    message: ChatMessage,
    attachment: AttachmentMeta,
    progress: Int?,
    onOpen: () -> Unit,
    onRetry: () -> Unit,
    onCancel: () -> Unit,
) {
    val category = attachment.category()
    val opened = attachment.localPath.isNotBlank()
    val shape = RoundedCornerShape(16.dp)
    Surface(
        modifier = Modifier
            .width(282.dp)
            .then(if (opened) Modifier.clickable(onClick = onOpen) else Modifier),
        shape = shape,
        color = MaterialTheme.colorScheme.surface,
        contentColor = MaterialTheme.colorScheme.onSurface,
        border = BorderStroke(1.dp, MiExt.divider),
        shadowElevation = 1.dp,
        tonalElevation = 0.dp,
    ) {
        Column {
            if (category == FileCategory.IMAGE) {
                ImagePreview(attachment.localPath)
            }
            Row(
                modifier = Modifier.padding(horizontal = 13.dp, vertical = 11.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(10.dp),
            ) {
                if (category != FileCategory.IMAGE) {
                    Box(
                        modifier = Modifier
                            .size(40.dp)
                            .clip(RoundedCornerShape(12.dp))
                            .background(
                                when (category) {
                                    FileCategory.DOC -> MiTokens.OkTint
                                    FileCategory.OTHER -> MiTokens.AccentTint
                                    FileCategory.IMAGE -> MiTokens.AccentTint
                                },
                            ),
                        contentAlignment = Alignment.Center,
                    ) {
                        MiIcon(
                            icon = when (category) {
                                FileCategory.DOC -> MiIcons.Doc
                                FileCategory.OTHER -> if (attachment.mime.startsWith("video/")) {
                                    MiIcons.Play
                                } else {
                                    MiIcons.Folder
                                }
                                FileCategory.IMAGE -> MiIcons.Image
                            },
                            contentDescription = null,
                            modifier = Modifier.size(21.dp),
                            tint = if (category == FileCategory.DOC) MiTokens.Ok else MiTokens.Accent,
                        )
                    }
                }
                Column(Modifier.weight(1f)) {
                    Text(
                        text = attachment.name,
                        style = MaterialTheme.typography.bodyMedium.copy(
                            fontSize = 13.5.sp,
                            fontWeight = FontWeight.SemiBold,
                        ),
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                    if (attachment.caption.isNotBlank()) {
                        Text(
                            text = attachment.caption,
                            style = MaterialTheme.typography.bodySmall.copy(fontSize = 11.5.sp),
                            color = MaterialTheme.colorScheme.onSurfaceVariant,
                            maxLines = 2,
                            overflow = TextOverflow.Ellipsis,
                        )
                    }
                    Text(
                        text = formatBytes(attachment.size) + " · " + attachment.typeLabel(),
                        style = MaterialTheme.typography.labelSmall.copy(fontSize = 10.5.sp),
                        color = MiExt.textTertiary,
                        maxLines = 1,
                    )
                }
            }
            TransferSection(message, progress, onRetry, onCancel)
        }
    }
}

@Composable
private fun ImagePreview(path: String) {
    Box(
        modifier = Modifier
            .fillMaxWidth()
            .height(138.dp)
            .background(MiTokens.AccentTint),
    ) {
        if (path.isNotBlank()) {
            AttachmentThumbnail(
                path = path,
                modifier = Modifier.fillMaxWidth(),
            )
        } else {
            MiIcon(
                icon = MiIcons.Image,
                contentDescription = null,
                modifier = Modifier
                    .size(34.dp)
                    .align(Alignment.Center),
                tint = MiTokens.Accent.copy(alpha = 0.5f),
            )
        }
    }
}

@Composable
private fun TransferSection(
    message: ChatMessage,
    progress: Int?,
    onRetry: () -> Unit,
    onCancel: () -> Unit,
) {
    val transfer = message.transfer
    val active = transfer in setOf(
        TransferState.QUEUED,
        TransferState.SENDING,
        TransferState.WAIT_ACCEPT,
        TransferState.RECEIVING,
    )
    if (!active && transfer != TransferState.FAILED && transfer != TransferState.CANCELLED) {
        return
    }
    Column(Modifier.padding(start = 13.dp, end = 13.dp, bottom = 11.dp)) {
        if (active) {
            val determinate = transfer == TransferState.SENDING ||
                transfer == TransferState.RECEIVING
            val percent = (progress ?: 0).coerceIn(0, 100)
            if (determinate) {
                LinearProgressIndicator(
                    progress = { percent / 100f },
                    modifier = Modifier
                        .fillMaxWidth()
                        .height(3.dp)
                        .clip(CircleShape),
                    color = MiTokens.Accent,
                    trackColor = MiExt.track,
                )
            }
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(top = if (determinate) 6.dp else 0.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text(
                    text = when {
                        transfer == TransferState.QUEUED -> "排队中"
                        transfer == TransferState.WAIT_ACCEPT -> "等待对方接收"
                        progress != null -> "$percent% · " + transferText(transfer)
                        else -> transferText(transfer)
                    },
                    style = MaterialTheme.typography.labelSmall.copy(fontSize = 10.5.sp),
                    color = MiExt.textTertiary,
                    modifier = Modifier.weight(1f),
                )
                if (transfer != TransferState.QUEUED && transfer != TransferState.WAIT_ACCEPT) {
                    TextAction("取消", MiTokens.Accent, onCancel)
                }
            }
        } else {
            Row(
                modifier = Modifier.fillMaxWidth(),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text(
                    text = if (transfer == TransferState.FAILED) "发送失败" else "已取消",
                    style = MaterialTheme.typography.labelSmall.copy(fontSize = 10.5.sp),
                    color = MiTokens.Danger,
                    modifier = Modifier.weight(1f),
                )
                TextAction("重试", MiTokens.Danger, onRetry)
            }
        }
    }
}

@Composable
private fun TextAction(text: String, color: Color, onClick: () -> Unit) {
    Text(
        text = text,
        modifier = Modifier
            .clip(CircleShape)
            .clickable(onClick = onClick)
            .padding(horizontal = 4.dp, vertical = 2.dp),
        style = MaterialTheme.typography.labelSmall.copy(
            fontSize = 11.5.sp,
            fontWeight = FontWeight.SemiBold,
        ),
        color = color,
    )
}

/** 附件缩略图（content:// 或普通文件；1024 采样上限）。 */
@Composable
internal fun AttachmentThumbnail(
    path: String,
    modifier: Modifier = Modifier,
    height: Int? = null,
) {
    val context = LocalContext.current
    var bitmap by remember(path) { mutableStateOf<ImageBitmap?>(null) }
    LaunchedEffect(path) {
        bitmap = withContext(Dispatchers.IO) { loadThumbnail(context, path) }
    }
    val image = bitmap
    if (image != null) {
        Image(
            bitmap = image,
            contentDescription = null,
            modifier = if (height != null) modifier.height(height.dp) else modifier,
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
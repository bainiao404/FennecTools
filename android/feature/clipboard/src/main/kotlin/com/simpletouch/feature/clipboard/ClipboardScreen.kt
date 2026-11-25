package com.simpletouch.feature.clipboard

import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.testTag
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
import com.simpletouch.designsystem.components.MiButton
import com.simpletouch.designsystem.components.MiButtonKind
import com.simpletouch.designsystem.components.MiCard
import com.simpletouch.designsystem.components.MiChip
import com.simpletouch.designsystem.components.MiDivider
import kotlin.math.roundToInt
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/** 空态提示 testTag（androidTest 断言空列表现象）。 */
const val CLIPBOARD_EMPTY_TAG = "clipboard_empty"

/** 条目行 testTag 前缀（`clipboard_item_<id>`）。 */
const val CLIPBOARD_ITEM_TAG_PREFIX = "clipboard_item_"

/** 「全部清空」按钮 testTag。 */
const val CLIPBOARD_CLEAR_TAG = "clipboard_clear"

/** 清空确认对话框 testTag。 */
const val CLIPBOARD_CLEAR_CONFIRM_TAG = "clipboard_clear_confirm"

/** 快捷粘贴进度区 testTag。 */
const val CLIPBOARD_PASTING_TAG = "clipboard_pasting"

/** 快捷粘贴「取消」按钮 testTag。 */
const val CLIPBOARD_CANCEL_PASTE_TAG = "clipboard_cancel_paste"

/** 长按菜单：复制到手机 testTag 前缀（`clipboard_menu_copy_<id>`）。 */
const val CLIPBOARD_MENU_COPY_TAG_PREFIX = "clipboard_menu_copy_"

/** 长按菜单：保存到相册 testTag 前缀（`clipboard_menu_save_<id>`）。 */
const val CLIPBOARD_MENU_SAVE_TAG_PREFIX = "clipboard_menu_save_"

/** 长按菜单：删除 testTag 前缀（`clipboard_menu_delete_<id>`）。 */
const val CLIPBOARD_MENU_DELETE_TAG_PREFIX = "clipboard_menu_delete_"

private enum class ClipboardFilter { All, Text, Image }

/**
 * 剪贴板页（0.32.0 P3 MIUI 单卡列表版）：活动进度卡 → 历史标题/清空 → 类型筛选 chips →
 * 单卡历史列表（分隔线对齐缩略位）→ 页脚一次性操作说明。
 *
 * 行为与 0.31.0 完全一致：
 * - 点按条目 = 快捷粘贴到 PC；长按 = 复制/存相册/删除
 * - 清空二次确认；粘贴发送中显示进度与取消
 * - caps/开关门控说明、接收进度、空态文案与全部 testTag 保持不变
 * - 筛选仅前端过滤已加载列表，不改 ClipboardController/历史结构
 */
@Composable
fun ClipboardScreen(
    ui: ClipboardUiState,
    onCopyText: (ClipboardItem) -> Unit,
    onSaveImage: (ClipboardItem) -> Unit,
    onDelete: (ClipboardItem) -> Unit,
    onClearAll: () -> Unit,
    onPasteToPc: (ClipboardItem) -> Unit = {},
    onCancelPaste: () -> Unit = {},
) {
    var confirmClear by remember { mutableStateOf(false) }
    var filter by remember { mutableStateOf(ClipboardFilter.All) }

    val textCount = ui.items.count { it.kind == ClipboardItem.Kind.TEXT }
    val imageCount = ui.items.count { it.kind == ClipboardItem.Kind.IMAGE }
    val shown = when (filter) {
        ClipboardFilter.All -> ui.items
        ClipboardFilter.Text -> ui.items.filter { it.kind == ClipboardItem.Kind.TEXT }
        ClipboardFilter.Image -> ui.items.filter { it.kind == ClipboardItem.Kind.IMAGE }
    }
    val latestId = ui.items.firstOrNull()?.id

    Column(
        modifier = Modifier
            .fillMaxSize()
            .padding(
                start = MiDimens.PageHorizontal,
                end = MiDimens.PageHorizontal,
                top = MiDimens.PageTop,
                bottom = 16.dp,
            ),
        verticalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        // 活动进度：接收图片 / 快捷粘贴发送（可同时存在）
        ui.receiving?.let { recv ->
            ActivityCard(
                icon = MiIcons.Download,
                iconTint = MiTokens.IconAccent,
                title = "正在接收图片… ${recv.bytesDone / 1024}KB / ${recv.totalBytes / 1024}KB",
                subtitle = "来自 PC · 完成后自动入库",
                fraction = recv.fraction,
            )
        }
        ui.pasting?.let { pasting ->
            val title = when {
                pasting.waitingAck -> "等待 PC 确认粘贴…"
                pasting.totalBytes <= 0 -> "正在发送到 PC…"
                pasting.kind == ClipboardItem.Kind.IMAGE ->
                    "正在发送图片到 PC… ${pasting.bytesDone / 1024}KB / ${pasting.totalBytes / 1024}KB"
                else -> "正在发送文本到 PC… ${pasting.bytesDone} / ${pasting.totalBytes} 字节"
            }
            ActivityCard(
                icon = MiIcons.Send,
                iconTint = MiTokens.IconAccent,
                title = title,
                subtitle = if (pasting.waitingAck) "已发送，等待 PC 写入剪贴板" else "发送到 PC 剪贴板",
                fraction = pasting.fraction,
                onCancel = if (pasting.waitingAck) null else onCancelPaste,
                cancelTag = if (pasting.waitingAck) null else CLIPBOARD_CANCEL_PASTE_TAG,
                modifier = Modifier.testTag(CLIPBOARD_PASTING_TAG),
            )
        }

        // 能力门控/开关状态说明（文案与旧版逐字一致，全开时不显示）
        val notes = buildList {
            if (!ui.enabled) add("本机剪贴板同步已关闭（设置页可开启）")
            if (ui.connected) {
                if (!ui.peerTextSupported) add("PC 未声明剪贴板能力（旧版 Agent）")
                if (!ui.peerImageSupported) add("PC 未声明图片同步（需 Agent ≥ 0.30.0）")
            }
            if (!ui.connected) {
                add("PC 未连接，快捷粘贴不可用（长按条目可复制/存相册）")
            } else if (!ui.peerPasteSupported) {
                add("PC 版本不支持快捷粘贴（需 Agent ≥ 0.31.0；长按条目可复制/存相册）")
            }
        }
        if (notes.isNotEmpty()) {
            Text(
                text = notes.joinToString("；"),
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.error,
            )
        }

        // 历史标题 + 清空
        Row(
            modifier = Modifier.fillMaxWidth(),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Column(modifier = Modifier.weight(1f)) {
                Text("剪贴板历史", style = MaterialTheme.typography.titleSmall)
                Text(
                    text = "共 ${ui.items.size} 条 · 最多保留 ${ClipboardHistoryOps.MAX_ITEMS} 条",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
            }
            MiButton(
                text = "清空",
                onClick = { confirmClear = true },
                kind = MiButtonKind.GhostDanger,
                iconRes = MiIcons.Trash,
                enabled = ui.items.isNotEmpty(),
                modifier = Modifier.testTag(CLIPBOARD_CLEAR_TAG),
            )
        }

        // 类型筛选（仅前端过滤）
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            MiChip("全部", filter == ClipboardFilter.All, { filter = ClipboardFilter.All }, count = ui.items.size)
            MiChip("文本", filter == ClipboardFilter.Text, { filter = ClipboardFilter.Text }, count = textCount)
            MiChip("图片", filter == ClipboardFilter.Image, { filter = ClipboardFilter.Image }, count = imageCount)
        }

        // 单卡历史列表
        MiCard(modifier = Modifier.weight(1f).fillMaxWidth()) {
            if (shown.isEmpty()) {
                Box(
                    modifier = Modifier.fillMaxSize().testTag(CLIPBOARD_EMPTY_TAG),
                    contentAlignment = Alignment.Center,
                ) {
                    Text(
                        text = if (ui.items.isEmpty()) {
                            "暂无内容\n在 PC 上复制文本或图片即可同步到这里"
                        } else {
                            "该分类暂无记录\nPC 复制后会自动出现在这里"
                        },
                        style = MaterialTheme.typography.bodyMedium,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                        textAlign = TextAlign.Center,
                    )
                }
            } else {
                LazyColumn(modifier = Modifier.fillMaxSize()) {
                    itemsIndexed(
                        items = shown,
                        key = { _, item -> "${item.kind.name}_${item.id}" },
                    ) { index, item ->
                        Column {
                            if (index > 0) {
                                MiDivider(startIndent = 84.dp, endIndent = 16.dp)
                            }
                            ClipboardItemRow(
                                item = item,
                                latest = item.id == latestId,
                                onPaste = { onPasteToPc(item) },
                                onCopyText = { onCopyText(item) },
                                onSaveImage = { onSaveImage(item) },
                                onDelete = { onDelete(item) },
                            )
                        }
                    }
                }
            }
        }

        // 页脚一次性操作说明（旧版逐条重复提示收敛到此处）
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.Center,
            verticalAlignment = Alignment.CenterVertically,
        ) {
            MiIcon(
                icon = MiIcons.Clipboard,
                contentDescription = null,
                modifier = Modifier.size(15.dp),
                tint = MiExt.textTertiary,
            )
            Spacer(modifier = Modifier.width(6.dp))
            Text(
                text = "点按粘贴到 PC 光标处 · 长按更多操作",
                style = MaterialTheme.typography.bodySmall.copy(fontSize = 11.5.sp),
                color = MiExt.textTertiary,
            )
        }
    }

    if (confirmClear) {
        AlertDialog(
            onDismissRequest = { confirmClear = false },
            shape = MaterialTheme.shapes.large,
            title = { Text("清空剪贴板历史？") },
            text = { Text("将删除全部 ${ui.items.size} 条记录与已保存的图片副本（相册里的图片不受影响）。") },
            confirmButton = {
                TextButton(
                    onClick = { confirmClear = false; onClearAll() },
                    modifier = Modifier.testTag(CLIPBOARD_CLEAR_CONFIRM_TAG),
                ) { Text("清空") }
            },
            dismissButton = {
                TextButton(onClick = { confirmClear = false }) { Text("取消") }
            },
        )
    }
}

/** 顶部活动卡：图标 + 标题/副行 + 百分比 + 可选纯红取消 + 4dp 进度条。 */
@Composable
private fun ActivityCard(
    icon: Int,
    iconTint: Color,
    title: String,
    subtitle: String,
    fraction: Float?,
    onCancel: (() -> Unit)? = null,
    cancelTag: String? = null,
    modifier: Modifier = Modifier,
) {
    MiCard(modifier = modifier.fillMaxWidth()) {
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .padding(horizontal = 16.dp, vertical = 12.dp),
        ) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Box(modifier = Modifier.size(26.dp), contentAlignment = Alignment.Center) {
                    MiIcon(
                        icon = icon,
                        contentDescription = null,
                        modifier = Modifier.size(22.dp),
                        tint = iconTint,
                    )
                }
                Spacer(modifier = Modifier.width(12.dp))
                Column(modifier = Modifier.weight(1f)) {
                    Text(
                        text = title,
                        style = MaterialTheme.typography.bodyMedium.copy(
                            fontSize = 13.5.sp,
                            fontWeight = FontWeight.SemiBold,
                        ),
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                    Text(
                        text = subtitle,
                        style = MaterialTheme.typography.bodySmall.copy(fontSize = 11.5.sp),
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                }
                if (fraction != null) {
                    Text(
                        text = "${(fraction * 100).roundToInt()}%",
                        style = MaterialTheme.typography.bodySmall.copy(
                            fontSize = 12.5.sp,
                            fontWeight = FontWeight.SemiBold,
                        ),
                        color = MaterialTheme.colorScheme.primary,
                    )
                }
                if (onCancel != null) {
                    Spacer(modifier = Modifier.width(4.dp))
                    MiButton(
                        text = "取消",
                        onClick = onCancel,
                        kind = MiButtonKind.GhostDanger,
                        modifier = if (cancelTag != null) Modifier.testTag(cancelTag) else Modifier,
                    )
                }
            }
            Spacer(modifier = Modifier.height(10.dp))
            if (fraction != null) {
                LinearProgressIndicator(
                    progress = { fraction },
                    modifier = Modifier.fillMaxWidth().height(4.dp),
                    color = MaterialTheme.colorScheme.primary,
                    trackColor = MiExt.track,
                )
            } else {
                LinearProgressIndicator(
                    modifier = Modifier.fillMaxWidth().height(4.dp),
                    color = MaterialTheme.colorScheme.primary,
                    trackColor = MiExt.track,
                )
            }
        }
    }
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun ClipboardItemRow(
    item: ClipboardItem,
    latest: Boolean,
    onPaste: () -> Unit,
    onCopyText: () -> Unit,
    onSaveImage: () -> Unit,
    onDelete: () -> Unit,
) {
    var menuOpen by remember(item.id) { mutableStateOf(false) }
    val link = item.kind == ClipboardItem.Kind.TEXT && isLink(item.text)

    Box {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .heightIn(min = 78.dp)
                .testTag(CLIPBOARD_ITEM_TAG_PREFIX + item.id)
                .combinedClickable(onClick = onPaste, onLongClick = { menuOpen = true })
                .padding(horizontal = 16.dp, vertical = 11.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            when (item.kind) {
                ClipboardItem.Kind.TEXT -> {
                    Box(modifier = Modifier.size(56.dp), contentAlignment = Alignment.Center) {
                        MiIcon(
                            icon = if (link) MiIcons.Link else MiIcons.Text,
                            contentDescription = null,
                            modifier = Modifier.size(25.dp),
                            tint = if (link) MiTokens.IconAccent else MiTokens.IconText,
                        )
                    }
                    Spacer(modifier = Modifier.width(12.dp))
                    Column(modifier = Modifier.weight(1f)) {
                        Text(
                            text = item.preview(),
                            style = MaterialTheme.typography.bodyMedium.copy(
                                fontSize = 14.sp,
                                lineHeight = 20.sp,
                            ),
                            color = if (link) MaterialTheme.colorScheme.primary
                            else MaterialTheme.colorScheme.onSurface,
                            maxLines = 2,
                            overflow = TextOverflow.Ellipsis,
                        )
                        Row(
                            modifier = Modifier.padding(top = 4.dp),
                            verticalAlignment = Alignment.CenterVertically,
                        ) {
                            Text(
                                text = "${item.text?.length ?: 0} 字符 · ${formatTime(item.receivedAtMs)}",
                                modifier = Modifier.weight(1f, fill = false),
                                style = MaterialTheme.typography.bodySmall.copy(fontSize = 11.5.sp),
                                color = MiExt.textTertiary,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis,
                            )
                            if (latest) {
                                Spacer(modifier = Modifier.width(7.dp))
                                LatestTag()
                            }
                        }
                    }
                }
                ClipboardItem.Kind.IMAGE -> {
                    Thumbnail(item)
                    Spacer(modifier = Modifier.width(12.dp))
                    Column(modifier = Modifier.weight(1f)) {
                        Text(
                            text = "图片 ${item.width}×${item.height}",
                            style = MaterialTheme.typography.bodyMedium.copy(
                                fontSize = 14.sp,
                                lineHeight = 20.sp,
                            ),
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis,
                        )
                        Row(
                            modifier = Modifier.padding(top = 4.dp),
                            verticalAlignment = Alignment.CenterVertically,
                        ) {
                            Text(
                                text = "${item.byteSize / 1024}KB · ${formatTime(item.receivedAtMs)}",
                                modifier = Modifier.weight(1f, fill = false),
                                style = MaterialTheme.typography.bodySmall.copy(fontSize = 11.5.sp),
                                color = MiExt.textTertiary,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis,
                            )
                            if (latest) {
                                Spacer(modifier = Modifier.width(7.dp))
                                LatestTag()
                            }
                        }
                    }
                }
            }
        }

        // 长按菜单（0.31.0）：点按已用于快捷粘贴，复制/存相册/删除收敛到长按
        DropdownMenu(expanded = menuOpen, onDismissRequest = { menuOpen = false }) {
            when (item.kind) {
                ClipboardItem.Kind.TEXT -> DropdownMenuItem(
                    text = { Text("复制到手机剪贴板") },
                    onClick = { menuOpen = false; onCopyText() },
                    modifier = Modifier.testTag(CLIPBOARD_MENU_COPY_TAG_PREFIX + item.id),
                )
                ClipboardItem.Kind.IMAGE -> DropdownMenuItem(
                    text = { Text("保存到相册") },
                    onClick = { menuOpen = false; onSaveImage() },
                    modifier = Modifier.testTag(CLIPBOARD_MENU_SAVE_TAG_PREFIX + item.id),
                )
            }
            DropdownMenuItem(
                text = { Text("删除") },
                onClick = { menuOpen = false; onDelete() },
                modifier = Modifier.testTag(CLIPBOARD_MENU_DELETE_TAG_PREFIX + item.id),
            )
        }
    }
}

@Composable
private fun LatestTag() {
    Text(
        text = "最新",
        modifier = Modifier
            .clip(CircleShape)
            .background(MaterialTheme.colorScheme.primaryContainer)
            .padding(horizontal = 8.dp, vertical = 2.dp),
        style = MaterialTheme.typography.labelSmall.copy(fontSize = 10.sp),
        color = MaterialTheme.colorScheme.primary,
    )
}

/** 图片缩略图（解码失败/文件缺失时退化为图片图标）。 */
@Composable
private fun Thumbnail(item: ClipboardItem) {
    val bitmap = remember(item.id) { ThumbnailLoader.load(item.imagePath, 96) }
    Box(
        modifier = Modifier
            .size(56.dp)
            .clip(RoundedCornerShape(MiDimens.RInner))
            .background(MaterialTheme.colorScheme.surfaceVariant),
        contentAlignment = Alignment.Center,
    ) {
        if (bitmap != null) {
            Image(
                bitmap = bitmap.asImageBitmap(),
                contentDescription = "剪贴板图片缩略图",
                contentScale = ContentScale.Crop,
                modifier = Modifier.fillMaxSize(),
            )
        } else {
            MiIcon(
                icon = MiIcons.Image,
                contentDescription = null,
                modifier = Modifier.size(22.dp),
                tint = MiExt.textTertiary,
            )
        }
    }
}

/** URL 文本按链接语义着色/换图标（纯展示；模型仍为 TEXT）。 */
private fun isLink(text: String?): Boolean {
    val trimmed = text?.trimStart() ?: return false
    return trimmed.startsWith("http://") || trimmed.startsWith("https://") || trimmed.startsWith("www.")
}

/**
 * 缩略图解码器（可替换：androidTest 注入内存图，避免依赖真实文件）。
 * 默认实现按 inSampleSize 采样解码，避免大图 OOM。
 */
object ThumbnailLoader {
    var load: (path: String?, sampleSize: Int) -> android.graphics.Bitmap? = ::decodeSampled
}

/** 默认解码实现：[sampleSize]=目标边长像素（0=不采样）。 */
internal fun decodeSampled(path: String?, sampleSize: Int): android.graphics.Bitmap? {
    if (path == null) return null
    return runCatching {
        val bounds = android.graphics.BitmapFactory.Options().apply { inJustDecodeBounds = true }
        android.graphics.BitmapFactory.decodeFile(path, bounds)
        if (bounds.outWidth <= 0 || bounds.outHeight <= 0) return null
        var scale = 1
        if (sampleSize > 0) {
            while (bounds.outWidth / (scale * 2) >= sampleSize && bounds.outHeight / (scale * 2) >= sampleSize) {
                scale *= 2
            }
        }
        android.graphics.BitmapFactory.decodeFile(path, android.graphics.BitmapFactory.Options().apply {
            inSampleSize = scale
        })
    }.getOrNull()
}

private fun formatTime(epochMs: Long): String {
    if (epochMs <= 0L) return "—"
    return SimpleDateFormat("HH:mm:ss", Locale.US).format(Date(epochMs))
}
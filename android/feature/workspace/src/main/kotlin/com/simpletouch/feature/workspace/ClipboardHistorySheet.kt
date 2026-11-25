package com.simpletouch.feature.workspace

import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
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
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.BottomSheetDefaults
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.simpletouch.designsystem.MiDimens
import com.simpletouch.designsystem.MiIcon
import com.simpletouch.designsystem.MiIcons
import com.simpletouch.designsystem.components.MiDivider
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/** 剪贴板历史弹层 testTag（androidTest 定位）。 */
const val WORKSPACE_CLIPBOARD_SHEET_TAG = "workspace_clipboard_sheet"

/** 空态 testTag。 */
const val WORKSPACE_CLIPBOARD_EMPTY_TAG = "workspace_clipboard_empty"

/** 历史条目行 testTag 前缀（完整 tag=前缀+条目 id）。 */
const val WORKSPACE_CLIPBOARD_ITEM_TAG_PREFIX = "workspace_clipboard_item_"

/** 粘贴进度区 testTag。 */
const val WORKSPACE_CLIPBOARD_PASTING_TAG = "workspace_clipboard_pasting"

/** 粘贴取消按钮 testTag。 */
const val WORKSPACE_CLIPBOARD_CANCEL_TAG = "workspace_clipboard_cancel_paste"

/** 长按菜单 testTag 前缀（copy/save/delete + 条目 id）。 */
const val WORKSPACE_CLIPBOARD_MENU_COPY_PREFIX = "workspace_clipboard_menu_copy_"
const val WORKSPACE_CLIPBOARD_MENU_SAVE_PREFIX = "workspace_clipboard_menu_save_"
const val WORKSPACE_CLIPBOARD_MENU_DELETE_PREFIX = "workspace_clipboard_menu_delete_"

/** 列表行高度估值（内容定高：LazyColumn 按条数取高，少量条目不撑满弹层）。 */
private val CLIPBOARD_ROW_HEIGHT = 78.dp

/**
 * 剪贴板历史弹层（0.35.0）：画布剪贴板组件的运行态主界面。
 *
 * - 点按条目=粘贴到 PC 光标处并关闭弹层（调用方关闭）；长按=复制到手机/存相册/删除
 * - [pasteEnabled]（caps.clipboardPaste）：false 时点按不粘贴，顶部说明，条目半透明，
 *   长按菜单仍可用（本地能力）
 * - [pasting]：发送中/等待 ACK 横幅 + 取消（等待 ACK 阶段不提供取消，同剪贴板页）
 * - 图片缩略图经 [thumbnail] 纯缓存查询（app 层 LRU + 采样解码）
 *
 * 与剪贴板页的分工：本弹层只服务快速粘贴与单条处置；筛选/清空全部仍在「剪贴板」页。
 */
@OptIn(ExperimentalMaterial3Api::class, ExperimentalFoundationApi::class)
@Composable
internal fun ClipboardHistorySheet(
    entries: List<ClipboardEntry>,
    pasting: ClipboardPasteInfo?,
    pasteEnabled: Boolean,
    thumbnail: (ClipboardEntry) -> ImageBitmap?,
    onPaste: (Long) -> Unit,
    onCancelPaste: () -> Unit,
    onCopyText: (Long) -> Unit,
    onSaveImage: (Long) -> Unit,
    onDelete: (Long) -> Unit,
    onDismiss: () -> Unit,
) {
    ModalBottomSheet(
        onDismissRequest = onDismiss,
        shape = RoundedCornerShape(topStart = MiDimens.RSheet, topEnd = MiDimens.RSheet),
        containerColor = MaterialTheme.colorScheme.surface,
        dragHandle = { BottomSheetDefaults.DragHandle() },
        modifier = Modifier.testTag(WORKSPACE_CLIPBOARD_SHEET_TAG),
    ) {
        // 新条目到达时自动回顶（仅在用户仍停留在列表顶部附近时；E2E 实测：
        // LazyColumn 按旧首项 key 锚定会把 prepend 的新条目藏在视口上方）
        val listState = rememberLazyListState()
        val newestKey = entries.firstOrNull()?.let { "${it.kind.name}_${it.id}" }
        LaunchedEffect(newestKey) {
            if (newestKey != null && listState.firstVisibleItemIndex <= 1) {
                listState.scrollToItem(0)
            }
        }
        BoxWithConstraints(modifier = Modifier.fillMaxWidth()) {
            // 列表高度按条数取高，且不超过弹层可用高度的剩余部分（手机横屏不越界）
            val listCap = (maxHeight - 180.dp).coerceIn(120.dp, 420.dp)
            val listHeight = (CLIPBOARD_ROW_HEIGHT * entries.size).coerceIn(96.dp, listCap)
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(horizontal = MiDimens.PageHorizontal, vertical = 8.dp),
                verticalArrangement = Arrangement.spacedBy(8.dp),
            ) {
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Text("剪贴板历史", style = MaterialTheme.typography.titleMedium)
                    Spacer(modifier = Modifier.width(8.dp))
                    Text(
                        "共 ${entries.size} 条 · 来自 PC 同步",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                }

                if (!pasteEnabled) {
                    Text(
                        "PC 未连接或 Agent < 0.31.0，暂不能粘贴到 PC；长按条目仍可复制/删除",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.error,
                    )
                }

                pasting?.let { info ->
                    Row(
                        modifier = Modifier
                            .fillMaxWidth()
                            .clip(RoundedCornerShape(10.dp))
                            .background(MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.5f))
                            .padding(horizontal = 12.dp, vertical = 8.dp)
                            .testTag(WORKSPACE_CLIPBOARD_PASTING_TAG),
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        Column(modifier = Modifier.weight(1f)) {
                            Text(
                                text = if (info.waitingAck) "等待 PC 确认粘贴…" else "正在发送到 PC…",
                                style = MaterialTheme.typography.bodyMedium.copy(fontWeight = FontWeight.SemiBold),
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis,
                            )
                            Spacer(modifier = Modifier.height(6.dp))
                            if (info.fraction != null) {
                                LinearProgressIndicator(
                                    progress = { info.fraction },
                                    modifier = Modifier.fillMaxWidth().height(4.dp),
                                )
                            } else {
                                LinearProgressIndicator(modifier = Modifier.fillMaxWidth().height(4.dp))
                            }
                        }
                        if (!info.waitingAck) {
                            TextButton(
                                onClick = onCancelPaste,
                                modifier = Modifier.testTag(WORKSPACE_CLIPBOARD_CANCEL_TAG),
                            ) { Text("取消") }
                        }
                    }
                }

                if (entries.isEmpty()) {
                    Box(
                        modifier = Modifier
                            .fillMaxWidth()
                            .height(150.dp)
                            .testTag(WORKSPACE_CLIPBOARD_EMPTY_TAG),
                        contentAlignment = Alignment.Center,
                    ) {
                        Text(
                            text = "暂无剪贴板内容\n在 PC 上复制文本或图片后自动同步到这里",
                            style = MaterialTheme.typography.bodyMedium,
                            color = MaterialTheme.colorScheme.onSurfaceVariant,
                            textAlign = TextAlign.Center,
                        )
                    }
                } else {
                    LazyColumn(
                        state = listState,
                        modifier = Modifier
                            .fillMaxWidth()
                            .height(listHeight),
                    ) {
                        itemsIndexed(
                            items = entries,
                            key = { _, entry -> "${entry.kind.name}_${entry.id}" },
                        ) { index, entry ->
                            Column {
                                if (index > 0) {
                                    MiDivider(startIndent = 80.dp, endIndent = 12.dp)
                                }
                                ClipboardEntryRow(
                                    entry = entry,
                                    latest = index == 0,
                                    pasteEnabled = pasteEnabled,
                                    thumbnail = thumbnail,
                                    onPaste = { onPaste(entry.id) },
                                    onCopyText = { onCopyText(entry.id) },
                                    onSaveImage = { onSaveImage(entry.id) },
                                    onDelete = { onDelete(entry.id) },
                                )
                            }
                        }
                    }
                }

                Text(
                    text = "点按条目=粘贴到 PC 光标处 · 长按=复制/存相册/删除",
                    modifier = Modifier.fillMaxWidth(),
                    style = MaterialTheme.typography.bodySmall.copy(fontSize = 11.5.sp),
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                    textAlign = TextAlign.Center,
                )
                Spacer(modifier = Modifier.height(4.dp))
            }
        }
    }
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun ClipboardEntryRow(
    entry: ClipboardEntry,
    latest: Boolean,
    pasteEnabled: Boolean,
    thumbnail: (ClipboardEntry) -> ImageBitmap?,
    onPaste: () -> Unit,
    onCopyText: () -> Unit,
    onSaveImage: () -> Unit,
    onDelete: () -> Unit,
) {
    var menuOpen by remember(entry.id) { mutableStateOf(false) }
    val link = entry.kind == ClipboardEntryKind.TEXT && isClipboardLink(entry.preview)

    Box {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .heightIn(min = 72.dp)
                .alpha(if (pasteEnabled) 1f else 0.55f)
                .testTag(WORKSPACE_CLIPBOARD_ITEM_TAG_PREFIX + entry.id)
                .combinedClickable(
                    // 不可粘贴时点按无操作；长按菜单（本地复制/删除）始终可用
                    onClick = { if (pasteEnabled) onPaste() },
                    onLongClick = { menuOpen = true },
                )
                .padding(horizontal = 16.dp, vertical = 8.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            ClipboardEntryThumbnail(entry = entry, link = link, thumbnail = thumbnail)
            Spacer(modifier = Modifier.width(12.dp))
            Column(modifier = Modifier.weight(1f)) {
                Text(
                    text = entry.preview,
                    style = MaterialTheme.typography.bodyMedium.copy(fontSize = 14.sp, lineHeight = 20.sp),
                    color = if (link) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.onSurface,
                    maxLines = 2,
                    overflow = TextOverflow.Ellipsis,
                )
                Row(
                    modifier = Modifier.padding(top = 4.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Text(
                        text = when (entry.kind) {
                            ClipboardEntryKind.TEXT -> "${entry.charCount} 字符 · ${clipboardFormatTime(entry.receivedAtMs)}"
                            ClipboardEntryKind.IMAGE -> "${entry.byteSize / 1024}KB · ${clipboardFormatTime(entry.receivedAtMs)}"
                        },
                        modifier = Modifier.weight(1f, fill = false),
                        style = MaterialTheme.typography.bodySmall.copy(fontSize = 11.5.sp),
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                    if (latest) {
                        Spacer(modifier = Modifier.width(7.dp))
                        ClipboardLatestTag()
                    }
                }
            }
        }

        DropdownMenu(expanded = menuOpen, onDismissRequest = { menuOpen = false }) {
            when (entry.kind) {
                ClipboardEntryKind.TEXT -> DropdownMenuItem(
                    text = { Text("复制到手机剪贴板") },
                    onClick = { menuOpen = false; onCopyText() },
                    modifier = Modifier.testTag(WORKSPACE_CLIPBOARD_MENU_COPY_PREFIX + entry.id),
                )
                ClipboardEntryKind.IMAGE -> DropdownMenuItem(
                    text = { Text("保存到相册") },
                    onClick = { menuOpen = false; onSaveImage() },
                    modifier = Modifier.testTag(WORKSPACE_CLIPBOARD_MENU_SAVE_PREFIX + entry.id),
                )
            }
            DropdownMenuItem(
                text = { Text("删除") },
                onClick = { menuOpen = false; onDelete() },
                modifier = Modifier.testTag(WORKSPACE_CLIPBOARD_MENU_DELETE_PREFIX + entry.id),
            )
        }
    }
}

@Composable
private fun ClipboardEntryThumbnail(
    entry: ClipboardEntry,
    link: Boolean,
    thumbnail: (ClipboardEntry) -> ImageBitmap?,
) {
    Box(
        modifier = Modifier
            .size(52.dp)
            .clip(RoundedCornerShape(10.dp))
            .background(MaterialTheme.colorScheme.surfaceVariant),
        contentAlignment = Alignment.Center,
    ) {
        when (entry.kind) {
            ClipboardEntryKind.TEXT -> MiIcon(
                icon = if (link) MiIcons.Link else MiIcons.Text,
                contentDescription = null,
                modifier = Modifier.size(24.dp),
                tint = if (link) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.onSurfaceVariant,
            )
            ClipboardEntryKind.IMAGE -> {
                val bitmap = remember(entry.id, entry.receivedAtMs, entry.byteSize) { thumbnail(entry) }
                if (bitmap != null) {
                    Image(
                        bitmap = bitmap,
                        contentDescription = "剪贴板图片缩略图",
                        contentScale = ContentScale.Crop,
                        modifier = Modifier.fillMaxSize(),
                    )
                } else {
                    MiIcon(
                        icon = MiIcons.Image,
                        contentDescription = null,
                        modifier = Modifier.size(22.dp),
                        tint = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                }
            }
        }
    }
}

@Composable
private fun ClipboardLatestTag() {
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

/** URL 文本按链接语义着色/换图标（纯展示；模型仍为 TEXT）。 */
private fun isClipboardLink(text: String): Boolean {
    val trimmed = text.trimStart()
    return trimmed.startsWith("http://") || trimmed.startsWith("https://") || trimmed.startsWith("www.")
}

private fun clipboardFormatTime(epochMs: Long): String {
    if (epochMs <= 0L) return "—"
    return SimpleDateFormat("HH:mm:ss", Locale.US).format(Date(epochMs))
}
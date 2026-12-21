package com.fennectools.feature.workspace

import com.fennectools.core.workspace.*

import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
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
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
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
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.fennectools.core.designsystem.LocalCanvasColors
import com.fennectools.core.designsystem.MiIcon
import com.fennectools.core.designsystem.MiIcons
import com.fennectools.core.designsystem.components.MiDivider
import com.fennectools.core.protocol.ProtocolConsts
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/** 空态 testTag。 */
const val WORKSPACE_CLIPBOARD_EMPTY_TAG = "workspace_clipboard_empty"

/** 历史条目行 testTag 前缀（完整 tag=前缀+条目 id）。 */
const val WORKSPACE_CLIPBOARD_ITEM_TAG_PREFIX = "workspace_clipboard_item_"

/** 粘贴状态文本 testTag。 */
const val WORKSPACE_CLIPBOARD_PASTING_TAG = "workspace_clipboard_pasting"

/** 粘贴取消按钮 testTag。 */
const val WORKSPACE_CLIPBOARD_CANCEL_TAG = "workspace_clipboard_cancel_paste"

/** 长按菜单 testTag 前缀（copy/save/delete + 条目 id）。 */
const val WORKSPACE_CLIPBOARD_MENU_COPY_PREFIX = "workspace_clipboard_menu_copy_"
const val WORKSPACE_CLIPBOARD_MENU_SAVE_PREFIX = "workspace_clipboard_menu_save_"
const val WORKSPACE_CLIPBOARD_MENU_DELETE_PREFIX = "workspace_clipboard_menu_delete_"
const val WORKSPACE_CLIPBOARD_MENU_PIN_PREFIX = "workspace_clipboard_menu_pin_"

/** 表切换 chips testTag。 */
const val WORKSPACE_CLIPBOARD_TABLE_ANDROID_TAG = "workspace_clipboard_table_android"
const val WORKSPACE_CLIPBOARD_TABLE_PC_TAG = "workspace_clipboard_table_pc"

/** 表头高度 / 历史行高（组件内紧凑行，弹层 78dp 行的压缩版）。 */
private val CLIPBOARD_HEADER_HEIGHT = 28.dp
private val CLIPBOARD_ROW_HEIGHT = 44.dp

/**
 * 剪贴板画布组件（0.35.0；0.38.0 改版内嵌列表）：组件面直接渲染 PC → 手机同步的剪贴板
 * 历史列表（表头「剪贴板 · N 条」+ 粘贴状态 / 可滚动条目），点按条目即粘贴到 PC 光标处
 * （复用 `CLIPBOARD_PASTE`）、长按条目=复制/存相册/删除菜单——不再打开二级历史弹层。
 *
 * 状态（见开发期设计归档 _dev/docs/clipboard-widget-plan.md）：
 * - 编辑态：固定「剪贴板」占位（与任务栏/文件夹同语义，不读实时数据）
 * - 灰显（caps.clipboardPaste=false）：图标降级 + 「PC 不支持快捷粘贴」，不渲染列表
 * - 运行·空历史：「暂无内容」空态；运行·有历史：表头 + 条目列表（最新在前）
 * - 粘贴中：表头右侧状态文本 + 2dp 进度条 + 取消（等待 ACK 阶段不提供取消，同剪贴板页）
 * - 紧凑（宽 < 120dp）：隐藏 meta 行与缩略图降级，防文字挤压
 *
 * 交互走 folder inline 同款模式（0.36.0 经验 #71）：运行态外层不挂 clickable，
 * 点按/长按由条目行自行处理；数据经 [ClipboardPort] 注入（本组件不依赖 feature:clipboard）。
 */
@OptIn(ExperimentalFoundationApi::class)
@Composable
internal fun ClipboardWidget(
    widget: Clipboard,
    canvasW: Float,
    canvasH: Float,
    editing: Boolean,
    selected: Boolean,
    enabled: Boolean,
    port: ClipboardPort,
    onSelect: () -> Unit,
    onDrag: (Offset) -> Unit,
) {
    val canvas = LocalCanvasColors.current
    val active = editing || enabled || port.items.isNotEmpty() || port.pasting != null
    LaunchedEffect(widget.id, widget.table) { port.selectTable(widget.table) }

    Box(
        modifier = Modifier
            .canvasNode(
                widget = widget,
                canvasW = canvasW,
                canvasH = canvasH,
                editing = editing,
                enabled = enabled,
                onSelect = onSelect,
                onDrag = onDrag,
                // 0.38.0 内嵌列表：运行态由条目行自行处理点按，外层不挂 clickable 防止吞掉子级
                clickable = editing,
            )
            .buttonChrome(widget.shape, filled = active, selected = selected),
    ) {
        when {
            editing -> ClipboardEditPlaceholder()
            else -> ClipboardInlineList(port = port, pasteEnabled = enabled)
        }
    }
}

/** 编辑态固定占位：不读实时数据（任务栏/文件夹同语义）。 */
@Composable
private fun ClipboardEditPlaceholder() {
    val canvas = LocalCanvasColors.current
    Box(modifier = Modifier.fillMaxSize().padding(8.dp), contentAlignment = Alignment.Center) {
        Column(
            horizontalAlignment = Alignment.CenterHorizontally,
            verticalArrangement = Arrangement.spacedBy(3.dp),
        ) {
            MiIcon(
                icon = MiIcons.Clipboard,
                contentDescription = null,
                modifier = Modifier.size(20.dp),
                tint = canvas.textDim,
            )
            Text(
                text = "剪贴板 · 历史列表",
                color = canvas.textDim,
                style = MaterialTheme.typography.labelSmall,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
        }
    }
}

@Composable
private fun ClipboardHint(text: String) {
    val canvas = LocalCanvasColors.current
    Box(modifier = Modifier.fillMaxSize().padding(8.dp), contentAlignment = Alignment.Center) {
        Text(
            text = text,
            color = canvas.textDim,
            style = MaterialTheme.typography.labelSmall,
            maxLines = 2,
            textAlign = TextAlign.Center,
        )
    }
}

/** 内嵌列表主体：表头（条数+粘贴状态）+ 条目 LazyColumn / 空态。 */
@Composable
private fun ClipboardInlineList(port: ClipboardPort, pasteEnabled: Boolean) {
    val canvas = LocalCanvasColors.current
    val entries = port.items

    BoxWithConstraints(modifier = Modifier.fillMaxSize().padding(horizontal = 6.dp, vertical = 4.dp)) {
        val compact = maxWidth < 120.dp
        Column(modifier = Modifier.fillMaxSize()) {
            ClipboardHeader(
                count = entries.size,
                selectedTable = port.selectedTable,
                onSelectTable = port::selectTable,
                pasting = port.pasting,
                onCancelPaste = port::cancelPaste,
            )
            Box(modifier = Modifier.weight(1f).fillMaxWidth()) {
                if (entries.isEmpty()) {
                    Box(
                        modifier = Modifier
                            .fillMaxSize()
                            .testTag(WORKSPACE_CLIPBOARD_EMPTY_TAG),
                        contentAlignment = Alignment.Center,
                    ) {
                        Text(
                            text = if (port.selectedTable == ProtocolConsts.ClipboardTable.TABLE_PC) {
                                "PC 表暂无内容\n在 PC 上复制后自动同步"
                            } else {
                                "安卓表暂无内容\n在手机上复制后自动记录"
                            },
                            color = canvas.textDim,
                            style = MaterialTheme.typography.labelSmall,
                            textAlign = TextAlign.Center,
                        )
                    }
                } else {
                    ClipboardEntryList(
                        entries = entries,
                        compact = compact,
                        pasteEnabled = pasteEnabled,
                        thumbnail = port::thumbnail,
                        onPaste = port::paste,
                        onCopyText = port::copyTextToPhone,
                        onSaveImage = port::saveImageToGallery,
                        onDelete = port::delete,
                        onPin = port::pin,
                    )
                }
            }
        }
    }
}

/** 表头（0.38.0 D1：无点按动作，纯标题+条数；粘贴中追加状态文本+进度条+取消）。 */
@Composable
private fun ClipboardHeader(
    count: Int,
    selectedTable: Int,
    onSelectTable: (Int) -> Unit,
    pasting: ClipboardPasteInfo?,
    onCancelPaste: () -> Unit,
) {
    val canvas = LocalCanvasColors.current
    Column(modifier = Modifier.fillMaxWidth()) {
        Row(
            modifier = Modifier.fillMaxWidth().height(CLIPBOARD_HEADER_HEIGHT),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Text(
                text = "安卓",
                color = if (selectedTable == ProtocolConsts.ClipboardTable.TABLE_ANDROID) canvas.accent
                else canvas.textDim,
                style = MaterialTheme.typography.labelSmall.copy(
                    fontSize = 10.sp,
                    fontWeight = FontWeight.SemiBold,
                ),
                maxLines = 1,
                modifier = Modifier
                    .clip(RoundedCornerShape(5.dp))
                    .clickable {
                        onSelectTable(ProtocolConsts.ClipboardTable.TABLE_ANDROID)
                    }
                    .testTag(WORKSPACE_CLIPBOARD_TABLE_ANDROID_TAG)
                    .padding(horizontal = 5.dp, vertical = 3.dp),
            )
            Text(
                text = "PC",
                color = if (selectedTable == ProtocolConsts.ClipboardTable.TABLE_PC) canvas.accent
                else canvas.textDim,
                style = MaterialTheme.typography.labelSmall.copy(
                    fontSize = 10.sp,
                    fontWeight = FontWeight.SemiBold,
                ),
                maxLines = 1,
                modifier = Modifier
                    .clip(RoundedCornerShape(5.dp))
                    .clickable { onSelectTable(ProtocolConsts.ClipboardTable.TABLE_PC) }
                    .testTag(WORKSPACE_CLIPBOARD_TABLE_PC_TAG)
                    .padding(horizontal = 5.dp, vertical = 3.dp),
            )
            Spacer(modifier = Modifier.width(4.dp))
            Text(
                text = "· $count 条",
                color = canvas.textDim,
                style = MaterialTheme.typography.labelSmall.copy(fontSize = 10.sp),
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
                modifier = Modifier.weight(1f),
            )
            if (pasting != null) {
                Text(
                    text = if (pasting.waitingAck) "等待 PC 确认…" else "正在粘贴…",
                    color = canvas.accent,
                    style = MaterialTheme.typography.labelSmall.copy(fontSize = 10.sp),
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.testTag(WORKSPACE_CLIPBOARD_PASTING_TAG),
                )
                if (!pasting.waitingAck) {
                    Text(
                        text = "取消",
                        color = canvas.accent,
                        style = MaterialTheme.typography.labelSmall.copy(
                            fontSize = 10.sp,
                            fontWeight = FontWeight.SemiBold,
                        ),
                        modifier = Modifier
                            .clip(RoundedCornerShape(6.dp))
                            .clickable(onClick = onCancelPaste)
                            .testTag(WORKSPACE_CLIPBOARD_CANCEL_TAG)
                            .padding(horizontal = 8.dp, vertical = 4.dp),
                    )
                }
            }
        }
        if (pasting != null) {
            val fraction = pasting.fraction
            if (fraction != null) {
                LinearProgressIndicator(
                    progress = { fraction },
                    color = canvas.accent,
                    trackColor = canvas.line,
                    modifier = Modifier.fillMaxWidth().height(2.dp),
                )
            } else {
                LinearProgressIndicator(
                    color = canvas.accent,
                    trackColor = canvas.line,
                    modifier = Modifier.fillMaxWidth().height(2.dp),
                )
            }
        }
    }
}

/** 条目列表：新条目到达自动回顶（0.35.0 E2E 修复沿用——LazyColumn 旧首项 key 锚定会把 prepend 藏在视口上方）。 */
@Composable
private fun ClipboardEntryList(
    entries: List<ClipboardEntry>,
    compact: Boolean,
    pasteEnabled: Boolean,
    thumbnail: (ClipboardEntry) -> ImageBitmap?,
    onPaste: (Long) -> Unit,
    onCopyText: (Long) -> Unit,
    onSaveImage: (Long) -> Unit,
    onDelete: (Long) -> Unit,
    onPin: (Long) -> Unit,
) {
    val listState = rememberLazyListState()
    val latestId = entries.maxByOrNull { it.receivedAtMs }?.id
    val newestIndex = entries.indexOfFirst { !it.pinned }.coerceAtLeast(0)
    val newestKey = entries.getOrNull(newestIndex)?.let { "${it.kind.name}_${it.id}" }
    LaunchedEffect(newestKey) {
        if (newestKey != null && listState.firstVisibleItemIndex <= 1) {
            listState.scrollToItem(newestIndex)
        }
    }
    LazyColumn(state = listState, modifier = Modifier.fillMaxSize()) {
        itemsIndexed(
            items = entries,
            key = { _, entry -> "${entry.kind.name}_${entry.id}" },
        ) { index, entry ->
            Column {
                if (index > 0) {
                    MiDivider(startIndent = 6.dp, endIndent = 6.dp)
                }
                ClipboardEntryRow(
                    entry = entry,
                    latest = entry.id == latestId,
                    compact = compact,
                    pasteEnabled = pasteEnabled,
                    thumbnail = thumbnail,
                    onPaste = { onPaste(entry.id) },
                    onCopyText = { onCopyText(entry.id) },
                    onSaveImage = { onSaveImage(entry.id) },
                    onDelete = { onDelete(entry.id) },
                    onPin = { onPin(entry.id) },
                )
            }
        }
    }
}

/** 历史条目紧凑行（44dp）：缩略图/图标 + 单行预览 + meta；点按=粘贴，长按=复制/存相册/删除菜单。 */
@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun ClipboardEntryRow(
    entry: ClipboardEntry,
    latest: Boolean,
    compact: Boolean,
    pasteEnabled: Boolean,
    thumbnail: (ClipboardEntry) -> ImageBitmap?,
    onPaste: () -> Unit,
    onCopyText: () -> Unit,
    onSaveImage: () -> Unit,
    onDelete: () -> Unit,
    onPin: () -> Unit,
) {
    var menuOpen by remember(entry.id) { mutableStateOf(false) }
    val canvas = LocalCanvasColors.current
    val link = entry.kind == ClipboardEntryKind.TEXT && isClipboardLink(entry.preview)

    Box {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .heightIn(min = CLIPBOARD_ROW_HEIGHT)
                .clip(RoundedCornerShape(6.dp))
                .combinedClickable(
                    onClick = { if (pasteEnabled) onPaste() },
                    onLongClick = { menuOpen = true },
                )
                .testTag(WORKSPACE_CLIPBOARD_ITEM_TAG_PREFIX + entry.id)
                .padding(horizontal = 4.dp, vertical = 4.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            ClipboardEntryThumbnail(entry = entry, link = link, thumbnail = thumbnail)
            Spacer(modifier = Modifier.width(8.dp))
            Column(
                modifier = Modifier.weight(1f),
                verticalArrangement = Arrangement.spacedBy(1.dp),
            ) {
                Text(
                    text = entry.preview,
                    style = MaterialTheme.typography.bodySmall.copy(fontSize = 11.sp),
                    color = if (link) canvas.accent else canvas.text,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
                if (!compact) {
                    Text(
                        text = when (entry.kind) {
                            ClipboardEntryKind.TEXT ->
                                "${entry.charCount} 字符 · ${clipboardFormatTime(entry.receivedAtMs)}"
                            ClipboardEntryKind.IMAGE ->
                                if (!entry.contentReady) {
                                    "同步中… · ${clipboardFormatTime(entry.receivedAtMs)}"
                                } else {
                                    "${entry.byteSize / 1024}KB · ${clipboardFormatTime(entry.receivedAtMs)}"
                                }
                        },
                        style = MaterialTheme.typography.labelSmall.copy(fontSize = 9.sp),
                        color = canvas.textDim,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                }
            }
            if (entry.pinned) {
                Spacer(modifier = Modifier.width(5.dp))
                Text(
                    text = "置顶",
                    modifier = Modifier
                        .clip(CircleShape)
                        .background(canvas.accent.copy(alpha = 0.10f))
                        .padding(horizontal = 5.dp, vertical = 2.dp),
                    style = MaterialTheme.typography.labelSmall.copy(fontSize = 9.sp),
                    color = canvas.textDim,
                )
            }
            if (latest) {
                Spacer(modifier = Modifier.width(6.dp))
                Text(
                    text = "最新",
                    modifier = Modifier
                        .clip(CircleShape)
                        .background(canvas.accent.copy(alpha = 0.14f))
                        .padding(horizontal = 6.dp, vertical = 2.dp),
                    style = MaterialTheme.typography.labelSmall.copy(fontSize = 9.sp),
                    color = canvas.accent,
                )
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
                text = { Text(if (entry.pinned) "取消置顶" else "置顶") },
                onClick = { menuOpen = false; onPin() },
                modifier = Modifier.testTag(WORKSPACE_CLIPBOARD_MENU_PIN_PREFIX + entry.id),
            )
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
    val canvas = LocalCanvasColors.current
    Box(
        modifier = Modifier
            .size(32.dp)
            .clip(RoundedCornerShape(8.dp))
            .background(canvas.line.copy(alpha = 0.35f)),
        contentAlignment = Alignment.Center,
    ) {
        when (entry.kind) {
            ClipboardEntryKind.TEXT -> MiIcon(
                icon = if (link) MiIcons.Link else MiIcons.Text,
                contentDescription = null,
                modifier = Modifier.size(16.dp),
                tint = if (link) canvas.accent else canvas.textDim,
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
                        modifier = Modifier.size(16.dp),
                        tint = canvas.textDim,
                    )
                }
            }
        }
    }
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

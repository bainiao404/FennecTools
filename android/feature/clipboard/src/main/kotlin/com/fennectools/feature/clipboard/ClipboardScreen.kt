package com.fennectools.feature.clipboard

import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.horizontalScroll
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
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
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
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Dialog
import androidx.compose.ui.window.DialogProperties
import com.fennectools.core.designsystem.MiDimens
import com.fennectools.core.designsystem.MiExt
import com.fennectools.core.designsystem.MiIcon
import com.fennectools.core.designsystem.MiIcons
import com.fennectools.core.designsystem.MiTokens
import com.fennectools.core.designsystem.components.MiButton
import com.fennectools.core.designsystem.components.MiButtonKind
import com.fennectools.core.designsystem.components.MiCard
import com.fennectools.core.designsystem.components.MiChip
import com.fennectools.core.designsystem.components.MiDivider
import com.fennectools.core.designsystem.components.MiSegmented
import com.fennectools.core.protocol.ProtocolConsts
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

/** 长按菜单：置顶/取消置顶 testTag 前缀。 */
const val CLIPBOARD_MENU_PIN_TAG_PREFIX = "clipboard_menu_pin_"

/** 长按菜单：查看大图 testTag 前缀。 */
const val CLIPBOARD_MENU_VIEW_TAG_PREFIX = "clipboard_menu_view_"

/** 行内「更多操作」按钮 testTag 前缀。 */
const val CLIPBOARD_ROW_MENU_TAG_PREFIX = "clipboard_row_menu_"

/** 搜索框 testTag。 */
const val CLIPBOARD_SEARCH_TAG = "clipboard_search"

/** 「重新同步」按钮 testTag。 */
const val CLIPBOARD_RESYNC_TAG = "clipboard_resync"

/** 大图预览 testTag。 */
const val CLIPBOARD_IMAGE_PREVIEW_TAG = "clipboard_image_preview"

/** 「清除筛选」按钮 testTag。 */
const val CLIPBOARD_CLEAR_FILTER_TAG = "clipboard_clear_filter"

/** 筛选 chips testTag。 */
const val CLIPBOARD_FILTER_ALL_TAG = "clipboard_filter_all"
const val CLIPBOARD_FILTER_TEXT_TAG = "clipboard_filter_text"
const val CLIPBOARD_FILTER_IMAGE_TAG = "clipboard_filter_image"
const val CLIPBOARD_FILTER_PINNED_TAG = "clipboard_filter_pinned"

private enum class ClipboardFilter { All, Text, Image, Pinned }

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
    onSelectTable: (Int) -> Unit = {},
    onPin: (ClipboardItem) -> Unit = {},
    onResync: () -> Unit = {},
) {
    var confirmClear by remember { mutableStateOf(false) }
    var filter by remember { mutableStateOf(ClipboardFilter.All) }
    var query by remember { mutableStateOf("") }
    val listState = rememberLazyListState()

    val textCount = ui.items.count { it.kind == ClipboardItem.Kind.TEXT }
    val imageCount = ui.items.count { it.kind == ClipboardItem.Kind.IMAGE }
    val pinnedCount = ui.items.count { it.pinned }
    val filtered = when (filter) {
        ClipboardFilter.All -> ui.items
        ClipboardFilter.Text -> ui.items.filter { it.kind == ClipboardItem.Kind.TEXT }
        ClipboardFilter.Image -> ui.items.filter { it.kind == ClipboardItem.Kind.IMAGE }
        ClipboardFilter.Pinned -> ui.items.filter { it.pinned }
    }
    val normalizedQuery = query.trim()
    val shown = if (normalizedQuery.isEmpty()) {
        filtered
    } else {
        filtered.filter { it.preview().contains(normalizedQuery, ignoreCase = true) }
    }
    val latestId = ui.items.maxByOrNull { it.receivedAtMs }?.id

    LaunchedEffect(ui.selectedTable, filter, normalizedQuery) {
        if (shown.isNotEmpty()) listState.scrollToItem(0)
    }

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

        // 双表切换（协议 v3）：安卓表 / PC 表完全独立，仅切换展示
        if (ui.tablesReady) {
            MiSegmented(
                options = listOf("安卓剪贴板", "PC 剪贴板"),
                selectedIndex = if (ui.selectedTable == ProtocolConsts.ClipboardTable.TABLE_PC) 1 else 0,
                onSelect = {
                    onSelectTable(
                        if (it == 0) ProtocolConsts.ClipboardTable.TABLE_ANDROID
                        else ProtocolConsts.ClipboardTable.TABLE_PC,
                    )
                },
                modifier = Modifier.testTag("clipboard_table_switch"),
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

        // 历史标题 + 同步/清空
        Row(
            modifier = Modifier.fillMaxWidth(),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Column(modifier = Modifier.weight(1f)) {
                Text(
                    text = if (ui.selectedTable == ProtocolConsts.ClipboardTable.TABLE_PC)
                        "PC 剪贴板历史" else "安卓剪贴板历史",
                    style = MaterialTheme.typography.titleSmall,
                )
                Text(
                    text = "共 ${ui.items.size} 条 · 最多保留 ${ProtocolConsts.ClipboardTable.MAX_ENTRIES} 条",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
            }
            if (ui.selectedTable == ProtocolConsts.ClipboardTable.TABLE_PC) {
                Box(
                    modifier = Modifier
                        .size(34.dp)
                        .clip(CircleShape)
                        .clickable(enabled = ui.connected) { onResync() }
                        .testTag(CLIPBOARD_RESYNC_TAG),
                    contentAlignment = Alignment.Center,
                ) {
                    MiIcon(
                        icon = MiIcons.Refresh,
                        contentDescription = "重新同步",
                        modifier = Modifier.size(18.dp),
                        tint = if (ui.connected) MiTokens.IconAccent else MiExt.textTertiary,
                    )
                }
                Spacer(modifier = Modifier.width(4.dp))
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

        // 搜索 + 类型筛选（仅前端过滤）
        ClipboardSearchField(query = query, onQueryChange = { query = it })
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .horizontalScroll(rememberScrollState()),
            horizontalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            MiChip("全部", filter == ClipboardFilter.All, { filter = ClipboardFilter.All }, count = ui.items.size,
                modifier = Modifier.testTag(CLIPBOARD_FILTER_ALL_TAG))
            MiChip("文本", filter == ClipboardFilter.Text, { filter = ClipboardFilter.Text }, count = textCount,
                modifier = Modifier.testTag(CLIPBOARD_FILTER_TEXT_TAG))
            MiChip("图片", filter == ClipboardFilter.Image, { filter = ClipboardFilter.Image }, count = imageCount,
                modifier = Modifier.testTag(CLIPBOARD_FILTER_IMAGE_TAG))
            MiChip("置顶", filter == ClipboardFilter.Pinned, { filter = ClipboardFilter.Pinned }, count = pinnedCount,
                modifier = Modifier.testTag(CLIPBOARD_FILTER_PINNED_TAG))
        }

        // 单卡历史列表
        MiCard(modifier = Modifier.weight(1f).fillMaxWidth()) {
            if (shown.isEmpty()) {
                Box(
                    modifier = Modifier.fillMaxSize().testTag(CLIPBOARD_EMPTY_TAG),
                    contentAlignment = Alignment.Center,
                ) {
                    if (ui.items.isEmpty()) {
                        Text(
                            text = if (ui.selectedTable == ProtocolConsts.ClipboardTable.TABLE_PC) {
                                "PC 表暂无内容\n在 PC 上复制文本或图片即可同步到这里"
                            } else {
                                "安卓表暂无内容\n在手机上复制文本或图片即可记录"
                            },
                            style = MaterialTheme.typography.bodyMedium,
                            color = MaterialTheme.colorScheme.onSurfaceVariant,
                            textAlign = TextAlign.Center,
                        )
                    } else {
                        Column(horizontalAlignment = Alignment.CenterHorizontally) {
                            Text(
                                text = "没有匹配的记录",
                                style = MaterialTheme.typography.bodyMedium,
                                color = MaterialTheme.colorScheme.onSurfaceVariant,
                            )
                            TextButton(
                                onClick = {
                                    query = ""
                                    filter = ClipboardFilter.All
                                },
                                modifier = Modifier.testTag(CLIPBOARD_CLEAR_FILTER_TAG),
                            ) { Text("清除筛选") }
                        }
                    }
                }
            } else {
                LazyColumn(state = listState, modifier = Modifier.fillMaxSize()) {
                    itemsIndexed(
                        items = shown,
                        key = { _, item -> "${item.kind.name}_${item.id}" },
                    ) { index, item ->
                        Column {
                            if (index > 0) {
                                MiDivider(startIndent = 92.dp, endIndent = 12.dp)
                            }
                            ClipboardItemRow(
                                item = item,
                                latest = item.id == latestId,
                                onPaste = { onPasteToPc(item) },
                                onCopyText = { onCopyText(item) },
                                onSaveImage = { onSaveImage(item) },
                                onPin = { onPin(item) },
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
                text = "点按粘贴到 PC 光标处 · 长按或 ⋯ 更多操作",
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
            text = {
                Text(
                    "将只清空当前表（${if (ui.selectedTable == ProtocolConsts.ClipboardTable.TABLE_PC) "PC 剪贴板" else "安卓剪贴板"}）的 ${ui.items.size} 条记录；" +
                        "不影响另一张表，也不改动系统剪贴板。",
                )
            },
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
    onPin: () -> Unit,
    onDelete: () -> Unit,
) {
    var menuOpen by remember(item.id) { mutableStateOf(false) }
    var previewOpen by remember(item.id) { mutableStateOf(false) }
    val link = item.kind == ClipboardItem.Kind.TEXT && isLink(item.text)
    val syncing = item.kind == ClipboardItem.Kind.IMAGE && !item.contentReady

    Box {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .heightIn(min = 88.dp)
                .testTag(CLIPBOARD_ITEM_TAG_PREFIX + item.id)
                .combinedClickable(onClick = onPaste, onLongClick = { menuOpen = true })
                .padding(horizontal = 16.dp, vertical = 11.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            when (item.kind) {
                ClipboardItem.Kind.TEXT -> {
                    Box(modifier = Modifier.size(64.dp), contentAlignment = Alignment.Center) {
                        MiIcon(
                            icon = if (link) MiIcons.Link else MiIcons.Text,
                            contentDescription = null,
                            modifier = Modifier.size(26.dp),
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
                        Spacer(modifier = Modifier.height(4.dp))
                        EntryMetaRow(
                            item = item,
                            latest = latest,
                            meta = "${item.text?.length ?: 0} 字符 · ${formatTime(item.receivedAtMs)}",
                            syncing = false,
                        )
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
                        Spacer(modifier = Modifier.height(4.dp))
                        EntryMetaRow(
                            item = item,
                            latest = latest,
                            meta = if (syncing) {
                                "同步中… · ${formatTime(item.receivedAtMs)}"
                            } else {
                                "${item.byteSize / 1024}KB · ${formatTime(item.receivedAtMs)}"
                            },
                            syncing = syncing,
                        )
                    }
                }
            }
            Box(
                modifier = Modifier
                    .size(32.dp)
                    .clip(CircleShape)
                    .clickable { menuOpen = true }
                    .testTag(CLIPBOARD_ROW_MENU_TAG_PREFIX + item.id),
                contentAlignment = Alignment.Center,
            ) {
                MiIcon(
                    icon = MiIcons.More,
                    contentDescription = "更多操作",
                    modifier = Modifier.size(18.dp),
                    tint = MiExt.textTertiary,
                )
            }
        }

        // 菜单（点按已用于快捷粘贴）：复制/存相册/查看大图/置顶/删除
        DropdownMenu(expanded = menuOpen, onDismissRequest = { menuOpen = false }) {
            when (item.kind) {
                ClipboardItem.Kind.TEXT -> DropdownMenuItem(
                    text = { Text("复制到手机剪贴板") },
                    onClick = { menuOpen = false; onCopyText() },
                    modifier = Modifier.testTag(CLIPBOARD_MENU_COPY_TAG_PREFIX + item.id),
                )
                ClipboardItem.Kind.IMAGE -> {
                    if (item.contentReady) {
                        DropdownMenuItem(
                            text = { Text("查看大图") },
                            onClick = { menuOpen = false; previewOpen = true },
                            modifier = Modifier.testTag(CLIPBOARD_MENU_VIEW_TAG_PREFIX + item.id),
                        )
                    }
                    DropdownMenuItem(
                        text = { Text("保存到相册") },
                        onClick = { menuOpen = false; onSaveImage() },
                        modifier = Modifier.testTag(CLIPBOARD_MENU_SAVE_TAG_PREFIX + item.id),
                    )
                }
            }
            DropdownMenuItem(
                text = { Text(if (item.pinned) "取消置顶" else "置顶") },
                onClick = { menuOpen = false; onPin() },
                modifier = Modifier.testTag(CLIPBOARD_MENU_PIN_TAG_PREFIX + item.id),
            )
            DropdownMenuItem(
                text = { Text("删除") },
                onClick = { menuOpen = false; onDelete() },
                modifier = Modifier.testTag(CLIPBOARD_MENU_DELETE_TAG_PREFIX + item.id),
            )
        }
    }

    if (previewOpen) {
        ImagePreviewDialog(
            item = item,
            onDismiss = { previewOpen = false },
            onSave = { onSaveImage(); previewOpen = false },
        )
    }
}

@Composable
private fun EntryMetaRow(
    item: ClipboardItem,
    latest: Boolean,
    meta: String,
    syncing: Boolean,
) {
    Row(verticalAlignment = Alignment.CenterVertically) {
        Text(
            text = meta,
            modifier = Modifier.weight(1f, fill = false),
            style = MaterialTheme.typography.bodySmall.copy(fontSize = 11.5.sp),
            color = if (syncing) MaterialTheme.colorScheme.primary else MiExt.textTertiary,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
        )
        if (latest) {
            Spacer(modifier = Modifier.width(7.dp))
            LatestTag()
        }
        if (item.pinned) {
            Spacer(modifier = Modifier.width(5.dp))
            PinnedTag()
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

@Composable
private fun PinnedTag() {
    Text(
        text = "置顶",
        modifier = Modifier
            .clip(CircleShape)
            .background(MaterialTheme.colorScheme.tertiaryContainer)
            .padding(horizontal = 8.dp, vertical = 2.dp),
        style = MaterialTheme.typography.labelSmall.copy(fontSize = 10.sp),
        color = MaterialTheme.colorScheme.onTertiaryContainer,
    )
}

/** 图片缩略图（异步采样解码 + LRU；文件缺失/解码失败时退化为图片图标）。 */
@Composable
private fun Thumbnail(item: ClipboardItem) {
    val bitmap = rememberClipboardThumbnail(item, 192)
    Box(
        modifier = Modifier
            .size(64.dp)
            .clip(RoundedCornerShape(MiDimens.RInner))
            .background(MaterialTheme.colorScheme.surfaceVariant),
        contentAlignment = Alignment.Center,
    ) {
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
                modifier = Modifier.size(24.dp),
                tint = MiExt.textTertiary,
            )
        }
    }
}

/** 圆角搜索框；输入即过滤已加载历史（纯前端）。 */
@Composable
private fun ClipboardSearchField(query: String, onQueryChange: (String) -> Unit) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .height(40.dp)
            .clip(RoundedCornerShape(12.dp))
            .background(MaterialTheme.colorScheme.surfaceVariant)
            .padding(horizontal = 12.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        MiIcon(
            icon = MiIcons.Search,
            contentDescription = null,
            modifier = Modifier.size(16.dp),
            tint = MiExt.textTertiary,
        )
        Spacer(modifier = Modifier.width(8.dp))
        BasicTextField(
            value = query,
            onValueChange = onQueryChange,
            singleLine = true,
            textStyle = MaterialTheme.typography.bodyMedium.copy(
                fontSize = 13.sp,
                color = MaterialTheme.colorScheme.onSurface,
            ),
            cursorBrush = SolidColor(MaterialTheme.colorScheme.primary),
            modifier = Modifier.weight(1f).testTag(CLIPBOARD_SEARCH_TAG),
            decorationBox = { innerTextField ->
                Box(contentAlignment = Alignment.CenterStart) {
                    if (query.isEmpty()) {
                        Text(
                            text = "搜索剪贴板内容",
                            style = MaterialTheme.typography.bodyMedium.copy(fontSize = 13.sp),
                            color = MiExt.textTertiary,
                        )
                    }
                    innerTextField()
                }
            },
        )
        if (query.isNotEmpty()) {
            Box(
                modifier = Modifier
                    .size(24.dp)
                    .clip(CircleShape)
                    .clickable { onQueryChange("") },
                contentAlignment = Alignment.Center,
            ) {
                MiIcon(
                    icon = MiIcons.Close,
                    contentDescription = "清除搜索",
                    modifier = Modifier.size(14.dp),
                    tint = MiExt.textTertiary,
                )
            }
        }
    }
}

/** 图片大图预览：全屏半透明背景，底部保存/关闭。 */
@Composable
private fun ImagePreviewDialog(
    item: ClipboardItem,
    onDismiss: () -> Unit,
    onSave: () -> Unit,
) {
    val bitmap = rememberClipboardThumbnail(item, 2048)
    Dialog(
        onDismissRequest = onDismiss,
        properties = DialogProperties(usePlatformDefaultWidth = false),
    ) {
        Box(
            modifier = Modifier
                .fillMaxSize()
                .background(Color(0xF2000000))
                .testTag(CLIPBOARD_IMAGE_PREVIEW_TAG),
        ) {
            if (bitmap != null) {
                Image(
                    bitmap = bitmap,
                    contentDescription = "图片大图预览",
                    contentScale = ContentScale.Fit,
                    modifier = Modifier
                        .align(Alignment.Center)
                        .fillMaxWidth()
                        .padding(horizontal = 16.dp, vertical = 64.dp),
                )
            } else {
                CircularProgressIndicator(
                    modifier = Modifier.align(Alignment.Center),
                    color = Color.White,
                )
            }
            Row(
                modifier = Modifier
                    .align(Alignment.BottomCenter)
                    .padding(bottom = 28.dp),
                horizontalArrangement = Arrangement.spacedBy(18.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                TextButton(onClick = onSave) { Text("保存到相册", color = Color.White) }
                TextButton(onClick = onDismiss) { Text("关闭", color = Color.White) }
            }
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
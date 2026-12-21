package com.fennectools.feature.workspace

import com.fennectools.core.workspace.*

import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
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
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Dialog
import com.fennectools.core.designsystem.LocalCanvasColors
import com.fennectools.core.designsystem.MiIcon
import com.fennectools.core.designsystem.MiIcons
import com.fennectools.core.protocol.ProtocolConsts
import kotlin.math.max

/** 文件夹磁贴 testTag 前缀（完整 tag=前缀+root 下标；dock/card/shortcut 共用）。 */
const val FOLDER_TILE_TAG_PREFIX = "workspace_folder_tile_"

/** inline 行 testTag 前缀（完整 tag=前缀+行下标）。 */
const val FOLDER_INLINE_ROW_TAG_PREFIX = "workspace_folder_inline_row_"

const val FOLDER_INLINE_TITLE_TAG = "workspace_folder_inline_title"
const val FOLDER_INLINE_UP_TAG = "workspace_folder_inline_up"
const val FOLDER_INLINE_REFRESH_MENU_TAG = "workspace_folder_inline_refresh_menu"
const val FOLDER_INLINE_MORE_TAG = "workspace_folder_inline_more"
const val FOLDER_INLINE_EMPTY_TAG = "workspace_folder_inline_empty"
const val FOLDER_INLINE_ERROR_TAG = "workspace_folder_inline_error"

/** 大文件下载确认弹层 testTag。 */
const val FOLDER_DOWNLOAD_CONFIRM_TAG = "workspace_folder_download_confirm"

/**
 * PC 共享文件夹画布组件（0.36.0）——四种呈现方式（[FolderConfig.mode]）：
 * - dock：全部文件夹磁贴（横向滚动）；点按=打开浏览弹层、长按=PC 资源管理器打开
 * - card：绑定文件夹卡片（folderId 或第一个）；点按=浏览、长按=PC 资源管理器打开
 * - inline：组件内嵌可滚动列表（表头返回/root 下拉/刷新；文件点按按 tapAction，长按动作菜单）
 * - shortcut：文件夹磁贴；点按=PC 资源管理器打开（无浏览）
 *
 * 数据经 [FolderPort] 注入（app 层实现）；编辑态占位；caps.folder/断线/空配置均有提示。
 * 预览使用同一 Dialog（port.preview 状态单一来源）；大文件下载先确认。
 */
@OptIn(ExperimentalFoundationApi::class)
@Composable
internal fun FolderWidget(
    widget: Folder,
    canvasW: Float,
    canvasH: Float,
    editing: Boolean,
    selected: Boolean,
    enabled: Boolean,
    supported: Boolean,
    roots: List<FolderRoot>,
    port: FolderPort,
    onSelect: () -> Unit,
    onDrag: (Offset) -> Unit,
    onOpenSheet: (rootId: String) -> Unit,
) {
    val canvas = LocalCanvasColors.current
    val active = editing || enabled
    // card 严格按绑定（folderId 失效=NULL=「文件夹不可用」）；inline 允许回退第一个以便浏览
    val configuredRoot = if (widget.config.folderId == null) {
        roots.firstOrNull()
    } else {
        roots.firstOrNull { it.id == widget.config.folderId }
    }
    val boundRoot = configuredRoot ?: roots.firstOrNull()
    val mode = widget.config.mode

    // card/dock 的磁贴点按；shortcut 直接 PC 打开
    val openRoot: (FolderRoot) -> Unit = { root ->
        if (mode == FolderConfig.MODE_SHORTCUT) port.openFolderOnPc(root.id, "")
        else onOpenSheet(root.id)
    }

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
                onClick = if (!editing && mode == FolderConfig.MODE_CARD && supported && configuredRoot != null) {
                    { onOpenSheet(configuredRoot.id) }
                } else {
                    null
                },
                onLongClick = if (!editing && mode == FolderConfig.MODE_CARD && supported && configuredRoot != null) {
                    { port.openFolderOnPc(configuredRoot.id, "") }
                } else {
                    null
                },
                // inline 运行态由表头/行自行处理点按，外层不挂 clickable 防止吞掉子级
                clickable = editing || mode != FolderConfig.MODE_INLINE,
            )
            .buttonChrome(widget.shape, filled = active, selected = selected),
    ) {
        when {
            editing -> FolderEditPlaceholder(widget.shape, mode)
            !enabled -> FolderHint("PC 不支持")
            !supported -> FolderHint("未连接")
            roots.isEmpty() -> FolderHint("PC 未配置文件夹")
            mode == FolderConfig.MODE_INLINE -> FolderInline(
                widget = widget,
                roots = roots,
                port = port,
                boundRoot = boundRoot,
            )
            mode == FolderConfig.MODE_CARD -> FolderCard(configuredRoot)
            else -> FolderTiles(
                roots = roots,
                mode = mode,
                port = port,
                onOpenRoot = openRoot,
            )
        }
    }
}

@Composable
private fun FolderHint(text: String) {
    val canvas = LocalCanvasColors.current
    Box(modifier = Modifier.fillMaxSize().padding(8.dp), contentAlignment = Alignment.Center) {
        Text(
            text = text,
            color = canvas.textDim,
            style = MaterialTheme.typography.labelSmall,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
        )
    }
}

@Composable
private fun FolderEditPlaceholder(shape: String, mode: String) {
    val canvas = LocalCanvasColors.current
    Box(
        modifier = Modifier
            .fillMaxSize()
            .padding(3.dp)
            .clip(if (shape == ButtonShape.RECT) RoundedCornerShape(6.dp) else RoundedCornerShape(50))
            .border(1.dp, canvas.lineStrong, if (shape == ButtonShape.RECT) RoundedCornerShape(6.dp) else RoundedCornerShape(50)),
        contentAlignment = Alignment.Center,
    ) {
        Text(
            text = "文件夹 · ${folderModeLabel(mode)}",
            color = canvas.textDim,
            style = MaterialTheme.typography.labelSmall,
        )
    }
}

@Composable
private fun FolderCard(root: FolderRoot?) {
    val canvas = LocalCanvasColors.current
    if (root == null) {
        FolderHint("文件夹不可用")
        return
    }
    BoxWithConstraints(modifier = Modifier.fillMaxSize().padding(horizontal = 10.dp, vertical = 6.dp)) {
        val compact = maxHeight < 44.dp || maxWidth < 140.dp
        val iconSize = (minOf(maxWidth, maxHeight) * 0.4f).coerceIn(20.dp, 34.dp)
        Row(
            modifier = Modifier.fillMaxSize(),
            horizontalArrangement = Arrangement.spacedBy(8.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            MiIcon(
                icon = MiIcons.Folder,
                contentDescription = null,
                modifier = Modifier.size(iconSize).alpha(if (root.available) 1f else 0.45f),
                tint = canvas.accent,
            )
            Column(modifier = Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(1.dp)) {
                Text(
                    text = root.name,
                    color = canvas.text,
                    style = MaterialTheme.typography.bodyMedium.copy(fontWeight = FontWeight.SemiBold),
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
                if (!compact) {
                    Text(
                        text = if (root.available) "PC 文件夹 · ${root.itemCount} 项" else "目录不可用",
                        color = if (root.available) canvas.textDim else canvas.textDim.copy(alpha = 0.7f),
                        style = MaterialTheme.typography.labelSmall,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                }
            }
        }
    }
}

@Composable
private fun FolderTiles(
    roots: List<FolderRoot>,
    mode: String,
    port: FolderPort,
    onOpenRoot: (FolderRoot) -> Unit,
) {
    val canvas = LocalCanvasColors.current
    BoxWithConstraints(modifier = Modifier.fillMaxSize().padding(6.dp)) {
        val tileWidth = when {
            maxWidth < 180.dp -> (maxWidth / 2).coerceAtLeast(64.dp)
            maxWidth < 420.dp -> 102.dp
            else -> 116.dp
        }
        Row(
            modifier = Modifier.fillMaxSize().horizontalScroll(rememberScrollState()),
            horizontalArrangement = Arrangement.spacedBy(6.dp),
        ) {
            roots.forEachIndexed { index, root ->
                FolderTile(
                    root = root,
                    mode = mode,
                    port = port,
                    width = tileWidth,
                    index = index,
                    onClick = { onOpenRoot(root) },
                    onLongClick = if (mode != FolderConfig.MODE_SHORTCUT) {
                        { port.openFolderOnPc(root.id, "") }
                    } else {
                        null
                    },
                )
            }
        }
    }
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun FolderTile(
    root: FolderRoot,
    mode: String,
    port: FolderPort,
    width: Dp,
    index: Int,
    onClick: () -> Unit,
    onLongClick: (() -> Unit)?,
) {
    val canvas = LocalCanvasColors.current
    Column(
        modifier = Modifier
            .width(width)
            .fillMaxHeight()
            .clip(RoundedCornerShape(10.dp))
            .background(canvas.glassPill)
            .combinedClickable(enabled = true, onClick = onClick, onLongClick = onLongClick)
            .testTag(FOLDER_TILE_TAG_PREFIX + index)
            .padding(horizontal = 6.dp, vertical = 5.dp)
            .alpha(if (root.available) 1f else 0.5f),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.Center,
    ) {
        MiIcon(
            icon = MiIcons.Folder,
            contentDescription = null,
            modifier = Modifier.size(24.dp),
            tint = if (mode == FolderConfig.MODE_SHORTCUT) canvas.accent else canvas.text,
        )
        Text(
            text = root.name,
            color = canvas.text,
            style = MaterialTheme.typography.labelSmall.copy(fontSize = 11.sp, fontWeight = FontWeight.Medium),
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
        )
        Text(
            text = if (root.available) "${root.itemCount} 项" else "不可用",
            color = canvas.textDim,
            style = MaterialTheme.typography.labelSmall.copy(fontSize = 9.sp),
            maxLines = 1,
        )
    }
}

/** 内嵌文件列表（inline 模式）。 */
@Composable
private fun FolderInline(
    widget: Folder,
    roots: List<FolderRoot>,
    port: FolderPort,
    boundRoot: FolderRoot?,
) {
    val canvas = LocalCanvasColors.current
    var selectedRootId by remember(widget.id, widget.config.folderId) {
        mutableStateOf(widget.config.folderId)
    }
    val root = roots.firstOrNull { it.id == selectedRootId } ?: boundRoot ?: roots.first()
    var path by remember(widget.id) { mutableStateOf("") }
    var showRoots by remember(widget.id) { mutableStateOf(false) }
    var previewTarget by remember(widget.id) { mutableStateOf<Pair<String, String>?>(null) }
    var pendingDownload by remember(widget.id) { mutableStateOf<FolderEntry?>(null) }
    val listState = rememberLazyListState()

    LaunchedEffect(root.id) {
        if (selectedRootId != root.id) {
            selectedRootId = root.id
            path = ""
        }
    }
    LaunchedEffect(root.id, path) {
        port.ensureListing(root.id, path)
        if (listState.firstVisibleItemIndex > 0) listState.scrollToItem(0)
    }

    fun childPath(entry: FolderEntry) = FolderFormat.childPath(path, entry.name)

    fun startDownload(entry: FolderEntry) {
        if (FolderFormat.isLargeDownload(entry.size)) pendingDownload = entry
        else port.download(root.id, childPath(entry))
    }

    fun startPreview(entry: FolderEntry) {
        val kind = when {
            entry.canPreviewImage -> ProtocolConsts.Folder.PreviewKind.IMAGE
            entry.canPreviewText -> ProtocolConsts.Folder.PreviewKind.TEXT
            else -> return
        }
        val target = root.id to childPath(entry)
        previewTarget = target
        port.requestPreview(target.first, target.second, kind)
    }

    fun fileTap(entry: FolderEntry) {
        when (widget.config.tapAction) {
            FolderConfig.TAP_DOWNLOAD -> startDownload(entry)
            FolderConfig.TAP_PREVIEW -> {
                if (entry.canPreviewImage || entry.canPreviewText) startPreview(entry)
                else port.openOnPc(root.id, childPath(entry))
            }
            else -> port.openOnPc(root.id, childPath(entry))
        }
    }

    Column(modifier = Modifier.fillMaxSize().padding(horizontal = 4.dp, vertical = 2.dp)) {
        // 表头 = 当前文件夹 + root 下拉（点击打开菜单：返回上级 / 切换文件夹 / 刷新）。
        // 单一命中区（标题）在本画布叠放/触摸目标扩张环境下最稳（边缘分体按钮实测收不到点按）
        Row(
            modifier = Modifier.fillMaxWidth().height(32.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Box(modifier = Modifier.fillMaxWidth()) {
                Text(
                    text = buildString {
                        if (path.isNotEmpty()) append("↖ ")
                        append(FolderFormat.currentName(path, root.name))
                        append("  ▾")
                    },
                    color = canvas.text,
                    style = MaterialTheme.typography.labelSmall.copy(fontWeight = FontWeight.SemiBold),
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                    modifier = Modifier
                        .fillMaxWidth()
                        .clip(RoundedCornerShape(6.dp))
                        .clickable { showRoots = true }
                        .testTag(FOLDER_INLINE_TITLE_TAG)
                        .padding(horizontal = 6.dp, vertical = 4.dp),
                )
                DropdownMenu(expanded = showRoots, onDismissRequest = { showRoots = false }) {
                    if (path.isNotEmpty()) {
                        DropdownMenuItem(
                            text = { Text("← 返回上级") },
                            onClick = {
                                showRoots = false
                                path = FolderFormat.parentPath(path)
                            },
                            modifier = Modifier.testTag(FOLDER_INLINE_UP_TAG),
                        )
                    }
                    roots.forEach { r ->
                        DropdownMenuItem(
                            text = {
                                Text(
                                    "${r.name}  (${if (r.available) "${r.itemCount} 项" else "不可用"})",
                                    maxLines = 1,
                                    overflow = TextOverflow.Ellipsis,
                                )
                            },
                            onClick = {
                                showRoots = false
                                selectedRootId = r.id
                                path = ""
                                port.ensureListing(r.id, "")
                            },
                            enabled = r.available,
                        )
                    }
                    DropdownMenuItem(
                        text = { Text("↻ 刷新") },
                        onClick = {
                            showRoots = false
                            port.ensureListing(root.id, path, refresh = true)
                        },
                        modifier = Modifier.testTag(FOLDER_INLINE_REFRESH_MENU_TAG),
                    )
                }
            }
        }

        val listing = port.listing(root.id, path)
        Box(modifier = Modifier.weight(1f).fillMaxWidth()) {
            when {
                listing == null || (listing.loading && listing.entries.isEmpty()) -> Column(
                    modifier = Modifier.fillMaxSize(),
                    horizontalAlignment = Alignment.CenterHorizontally,
                    verticalArrangement = Arrangement.Center,
                ) {
                    CircularProgressIndicator(
                        modifier = Modifier.size(20.dp),
                        color = canvas.accent,
                        strokeWidth = 2.dp,
                    )
                }
                listing.error != null -> Column(
                    modifier = Modifier.fillMaxSize().padding(4.dp),
                    horizontalAlignment = Alignment.CenterHorizontally,
                    verticalArrangement = Arrangement.Center,
                ) {
                    Text(
                        FolderFormat.listErrorText(listing.error!!),
                        color = canvas.textDim,
                        style = MaterialTheme.typography.labelSmall,
                        maxLines = 2,
                        modifier = Modifier.testTag(FOLDER_INLINE_ERROR_TAG),
                    )
                    TextButton(onClick = { port.ensureListing(root.id, path, refresh = true) }) {
                        Text("重试", fontSize = 11.sp)
                    }
                }
                listing.entries.isEmpty() -> Box(
                    modifier = Modifier.fillMaxSize().testTag(FOLDER_INLINE_EMPTY_TAG),
                    contentAlignment = Alignment.Center,
                ) {
                    Text("空文件夹", color = canvas.textDim, style = MaterialTheme.typography.labelSmall)
                }
                else -> LazyColumn(state = listState, modifier = Modifier.fillMaxSize()) {
                    itemsIndexed(listing.entries, key = { _, entry -> "$path/${entry.name}" }) { index, entry ->
                        InlineEntryRow(
                            entry = entry,
                            port = port,
                            compact = false,
                            onTap = {
                                if (entry.isDir) {
                                    path = childPath(entry)
                                } else {
                                    fileTap(entry)
                                }
                            },
                            onEnter = { path = childPath(entry) },
                            onOpen = { port.openOnPc(root.id, childPath(entry)) },
                            onDownload = { startDownload(entry) },
                            onReveal = { port.revealOnPc(root.id, childPath(entry)) },
                            onPreview = { startPreview(entry) },
                            tagIndex = index,
                        )
                    }
                    if (listing.entries.size < listing.total) {
                        item {
                            Row(
                                modifier = Modifier.fillMaxWidth().height(30.dp),
                                horizontalArrangement = Arrangement.Center,
                                verticalAlignment = Alignment.CenterVertically,
                            ) {
                                if (listing.loadingMore) {
                                    CircularProgressIndicator(
                                        modifier = Modifier.size(16.dp),
                                        color = canvas.accent,
                                        strokeWidth = 2.dp,
                                    )
                                } else {
                                    TextButton(
                                        onClick = {
                                            port.ensureListing(root.id, path, startIndex = listing.entries.size)
                                        },
                                        modifier = Modifier.testTag(FOLDER_INLINE_MORE_TAG),
                                    ) { Text("加载更多", fontSize = 11.sp) }
                                }
                            }
                        }
                    }
                    if (listing.truncated) {
                        item {
                            Text(
                                "仅显示前 ${ProtocolConsts.Folder.MAX_ENTRIES} 项",
                                color = canvas.textDim,
                                style = MaterialTheme.typography.labelSmall.copy(fontSize = 9.sp),
                                modifier = Modifier.padding(6.dp),
                            )
                        }
                    }
                }
            }
        }
    }

    pendingDownload?.let { entry ->
        val size = FolderFormat.size(entry.size)
        val minutes = max(1, (entry.size / 95_000L / 60L).toInt())
        AlertDialog(
            onDismissRequest = { pendingDownload = null },
            title = { Text("下载到手机") },
            text = { Text("文件较大（$size），蓝牙传输预计约 $minutes 分钟，继续？") },
            confirmButton = {
                TextButton(onClick = {
                    port.download(root.id, childPath(entry))
                    pendingDownload = null
                }) { Text("下载") }
            },
            dismissButton = {
                TextButton(onClick = { pendingDownload = null }) { Text("取消") }
            },
            modifier = Modifier.testTag(FOLDER_DOWNLOAD_CONFIRM_TAG),
        )
    }

    val preview = port.preview
    if (preview != null && previewTarget != null) {
        Dialog(onDismissRequest = {
            port.cancelPreview()
            previewTarget = null
        }) {
            Surface(
                shape = RoundedCornerShape(22.dp),
                color = MaterialTheme.colorScheme.surface,
                modifier = Modifier.fillMaxWidth().height(520.dp),
            ) {
                FolderPreviewPanel(
                    preview = preview,
                    onBack = {
                        port.cancelPreview()
                        previewTarget = null
                    },
                    onOpenOnPc = {
                        previewTarget?.let { (rootId, p) -> port.openOnPc(rootId, p) }
                    },
                    onDownload = {
                        val target = previewTarget
                        if (target != null) port.download(target.first, target.second)
                    },
                    onRetry = {
                        previewTarget?.let { (rootId, p) ->
                            port.requestPreview(rootId, p, preview.kind)
                        }
                    },
                    modifier = Modifier.fillMaxSize().padding(10.dp),
                )
            }
        }
    }
}

/** inline 列表行（紧凑；长按动作菜单）。 */
@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun InlineEntryRow(
    entry: FolderEntry,
    port: FolderPort,
    compact: Boolean,
    onTap: () -> Unit,
    onEnter: () -> Unit,
    onOpen: () -> Unit,
    onDownload: () -> Unit,
    onReveal: () -> Unit,
    onPreview: () -> Unit,
    tagIndex: Int,
) {
    val canvas = LocalCanvasColors.current
    var menu by remember(entry.name) { mutableStateOf(false) }
    Box {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(6.dp))
                .combinedClickable(onClick = onTap, onLongClick = { menu = true })
                .testTag(FOLDER_INLINE_ROW_TAG_PREFIX + tagIndex)
                .padding(horizontal = 4.dp, vertical = 3.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(6.dp),
        ) {
            FolderEntryThumb(
                entry = entry,
                port = port,
                size = 22.dp,
                folderTint = canvas.accent,
                badgeBg = canvas.placeholder,
                badgeText = canvas.textDim,
                corner = 4.dp,
            )
            Column(modifier = Modifier.weight(1f)) {
                Text(
                    entry.name,
                    color = canvas.text,
                    style = MaterialTheme.typography.labelSmall.copy(fontSize = 11.sp),
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
                if (!compact) {
                    val meta = if (entry.isDir) "文件夹" else buildString {
                        append(FolderFormat.size(entry.size))
                        val t = FolderFormat.time(entry.mtimeSec)
                        if (t.isNotEmpty()) append(" · $t")
                    }
                    Text(
                        meta,
                        color = canvas.textDim,
                        style = MaterialTheme.typography.labelSmall.copy(fontSize = 9.sp),
                        maxLines = 1,
                    )
                }
            }
            if (entry.isDir) Text("›", color = canvas.textDim, fontSize = 13.sp)
        }
        FolderEntryMenu(
            expanded = menu,
            entry = entry,
            onDismiss = { menu = false },
            onEnter = if (entry.isDir) onEnter else null,
            onOpen = onOpen,
            onDownload = if (entry.isDir) null else onDownload,
            onReveal = onReveal,
            onPreview = if (entry.canPreviewImage || entry.canPreviewText) onPreview else null,
        )
    }
}

/** 目录/文件动作菜单（inline 与 sheet 共用条目选项语义）。 */
@Composable
internal fun FolderEntryMenu(
    expanded: Boolean,
    entry: FolderEntry,
    onDismiss: () -> Unit,
    onEnter: (() -> Unit)?,
    onOpen: () -> Unit,
    onDownload: (() -> Unit)?,
    onReveal: () -> Unit,
    onPreview: (() -> Unit)?,
) {
    DropdownMenu(expanded = expanded, onDismissRequest = onDismiss) {
        if (onEnter != null) {
            DropdownMenuItem(text = { Text("进入文件夹") }, onClick = { onDismiss(); onEnter() })
        }
        DropdownMenuItem(text = { Text("在 PC 上打开") }, onClick = { onDismiss(); onOpen() })
        DropdownMenuItem(text = { Text("在资源管理器中定位") }, onClick = { onDismiss(); onReveal() })
        if (onDownload != null) {
            DropdownMenuItem(text = { Text("下载到手机") }, onClick = { onDismiss(); onDownload() })
        }
        if (onPreview != null) {
            DropdownMenuItem(text = { Text("预览") }, onClick = { onDismiss(); onPreview() })
        }
    }
}

/** 文件/目录缩略图或类型徽标（inline 与 sheet 共用）。 */
@Composable
internal fun FolderEntryThumb(
    entry: FolderEntry,
    port: FolderPort,
    size: Dp,
    folderTint: Color,
    badgeBg: Color,
    badgeText: Color,
    corner: Dp,
) {
    if (entry.isDir) {
        MiIcon(
            icon = MiIcons.Folder,
            contentDescription = null,
            modifier = Modifier.size(size),
            tint = folderTint,
        )
        return
    }
    val bitmap: ImageBitmap? = if (entry.hasThumb) port.resolveThumb(entry.thumbId) else null
    if (bitmap != null) {
        Image(
            bitmap = bitmap,
            contentDescription = null,
            contentScale = ContentScale.Crop,
            modifier = Modifier.size(size).clip(RoundedCornerShape(corner)),
        )
    } else {
        Box(
            modifier = Modifier
                .size(size)
                .clip(RoundedCornerShape(corner))
                .background(badgeBg),
            contentAlignment = Alignment.Center,
        ) {
            Text(
                text = FolderFormat.extension(entry.name).ifEmpty { "FILE" },
                color = badgeText,
                fontWeight = FontWeight.Bold,
                fontFamily = FontFamily.Monospace,
                fontSize = (size.value * 0.24f).coerceIn(7f, 11f).sp,
                maxLines = 1,
            )
        }
    }
}

/** 呈现方式中文标签（属性面板/编辑占位共用）。 */
internal fun folderModeLabel(mode: String): String = when (mode) {
    FolderConfig.MODE_CARD -> "单文件夹卡片"
    FolderConfig.MODE_INLINE -> "内嵌列表"
    FolderConfig.MODE_SHORTCUT -> "快捷入口"
    else -> "文件夹坞"
}
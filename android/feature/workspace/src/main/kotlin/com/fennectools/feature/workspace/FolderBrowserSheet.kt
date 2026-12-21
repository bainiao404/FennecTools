package com.fennectools.feature.workspace

import com.fennectools.core.workspace.*

import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.background
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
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
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.BottomSheetDefaults
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilterChip
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.rememberModalBottomSheetState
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
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.fennectools.core.designsystem.MiDimens
import com.fennectools.core.designsystem.MiIcons
import com.fennectools.core.protocol.ProtocolConsts
import kotlin.math.max

/** 文件夹浏览弹层 testTag。 */
const val WORKSPACE_FOLDER_SHEET_TAG = "workspace_folder_sheet"
const val FOLDER_ROOT_TAG_PREFIX = "workspace_folder_root_"
const val FOLDER_SHEET_ROW_TAG_PREFIX = "workspace_folder_sheet_row_"
const val FOLDER_SHEET_BACK_TAG = "workspace_folder_sheet_back"
const val FOLDER_SHEET_REFRESH_TAG = "workspace_folder_sheet_refresh"
const val FOLDER_SHEET_MORE_TAG = "workspace_folder_sheet_more"
const val FOLDER_SHEET_EMPTY_TAG = "workspace_folder_sheet_empty"
const val FOLDER_SHEET_ERROR_TAG = "workspace_folder_sheet_error"

/**
 * 文件夹浏览弹层（0.36.0）：dock/card 组件点按后的主界面。
 * - root chips 切换；面包屑返回/刷新；分页「加载更多」；空/错误/截断提示
 * - 文件点按按 [tapAction]；长按动作菜单（PC 打开/定位/下载/预览）
 * - 预览在同一弹层内切 pane（经验 #36 不叠二级 Dialog）；大文件下载二次确认
 * - 下载进度横幅读取 FileTransferController 的 RECEIVE 状态（可取消）
 */
@OptIn(ExperimentalMaterial3Api::class, ExperimentalFoundationApi::class)
@Composable
internal fun FolderBrowserSheet(
    roots: List<FolderRoot>,
    initialRootId: String?,
    tapAction: String,
    port: FolderPort,
    onDismiss: () -> Unit,
) {
    var rootId by remember(initialRootId, roots) {
        mutableStateOf(
            initialRootId?.takeIf { id -> roots.any { it.id == id } } ?: roots.firstOrNull()?.id,
        )
    }
    var path by remember { mutableStateOf("") }
    var previewPane by remember { mutableStateOf(false) }
    var previewTarget by remember { mutableStateOf<Pair<String, String>?>(null) }
    var pendingDownload by remember { mutableStateOf<FolderEntry?>(null) }
    val listState = rememberLazyListState()
    val root = roots.firstOrNull { it.id == rootId } ?: roots.firstOrNull()

    LaunchedEffect(rootId) {
        if (root == null) return@LaunchedEffect
        path = ""
    }
    LaunchedEffect(rootId, path) {
        if (root != null) {
            port.ensureListing(root.id, path)
            if (listState.firstVisibleItemIndex > 0) listState.scrollToItem(0)
        }
    }
    val preview = port.preview
    LaunchedEffect(previewPane, preview) {
        if (previewPane && preview == null) previewPane = false
    }

    fun childPath(entry: FolderEntry) = FolderFormat.childPath(path, entry.name)

    fun startDownload(entry: FolderEntry) {
        if (root == null) return
        if (FolderFormat.isLargeDownload(entry.size)) pendingDownload = entry
        else port.download(root.id, childPath(entry))
    }

    fun startPreview(entry: FolderEntry) {
        if (root == null) return
        val kind = when {
            entry.canPreviewImage -> ProtocolConsts.Folder.PreviewKind.IMAGE
            entry.canPreviewText -> ProtocolConsts.Folder.PreviewKind.TEXT
            else -> return
        }
        previewTarget = root.id to childPath(entry)
        previewPane = true
        port.requestPreview(root.id, childPath(entry), kind)
    }

    fun fileTap(entry: FolderEntry) {
        if (root == null) return
        when (tapAction) {
            FolderConfig.TAP_DOWNLOAD -> startDownload(entry)
            FolderConfig.TAP_PREVIEW -> {
                if (entry.canPreviewImage || entry.canPreviewText) startPreview(entry)
                else port.openOnPc(root.id, childPath(entry))
            }
            else -> port.openOnPc(root.id, childPath(entry))
        }
    }

    val sheetState = rememberModalBottomSheetState(skipPartiallyExpanded = true)
    ModalBottomSheet(
        onDismissRequest = {
            port.cancelPreview()
            onDismiss()
        },
        sheetState = sheetState,
        shape = RoundedCornerShape(topStart = MiDimens.RSheet, topEnd = MiDimens.RSheet),
        containerColor = MaterialTheme.colorScheme.surface,
        dragHandle = { BottomSheetDefaults.DragHandle() },
        modifier = Modifier.testTag(WORKSPACE_FOLDER_SHEET_TAG),
    ) {
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .fillMaxHeight(0.92f)
                .padding(horizontal = 14.dp)
                .padding(bottom = 10.dp),
        ) {
            if (previewPane && preview != null) {
                FolderPreviewPanel(
                    preview = preview,
                    onBack = {
                        previewPane = false
                        port.cancelPreview()
                    },
                    onOpenOnPc = {
                        previewTarget?.let { (r, p) -> port.openOnPc(r, p) }
                    },
                    onDownload = {
                        previewTarget?.let { (r, p) -> port.download(r, p) }
                    },
                    onRetry = {
                        previewTarget?.let { (r, p) -> port.requestPreview(r, p, preview.kind) }
                    },
                    modifier = Modifier.fillMaxSize(),
                )
                return@Column
            }

            Text(
                "文件夹",
                style = MaterialTheme.typography.titleMedium.copy(fontWeight = FontWeight.SemiBold),
                modifier = Modifier.padding(top = 2.dp, bottom = 6.dp),
            )

            // root chips
            Row(
                modifier = Modifier.fillMaxWidth().horizontalScroll(rememberScrollState()),
                horizontalArrangement = Arrangement.spacedBy(6.dp),
            ) {
                roots.forEachIndexed { index, r ->
                    FilterChip(
                        selected = r.id == root?.id,
                        onClick = {
                            rootId = r.id
                            path = ""
                            port.ensureListing(r.id, "")
                        },
                        label = {
                            Text(
                                if (r.available) "${r.name} (${r.itemCount})" else "${r.name}（不可用）",
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis,
                            )
                        },
                        enabled = r.available || r.id == root?.id,
                        modifier = Modifier.testTag(FOLDER_ROOT_TAG_PREFIX + index),
                    )
                }
            }

            if (roots.isEmpty()) {
                Box(
                    modifier = Modifier.fillMaxSize().testTag(FOLDER_SHEET_EMPTY_TAG),
                    contentAlignment = Alignment.Center,
                ) {
                    Text("PC 未配置文件夹", color = MaterialTheme.colorScheme.onSurfaceVariant)
                }
                return@Column
            }

            // 面包屑 + 刷新
            Row(
                modifier = Modifier.fillMaxWidth().height(36.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                TextButton(
                    onClick = { path = FolderFormat.parentPath(path) },
                    enabled = path.isNotEmpty(),
                    modifier = Modifier.testTag(FOLDER_SHEET_BACK_TAG),
                ) { Text("←") }
                Text(
                    text = if (root == null) "—" else FolderFormat.breadcrumb(root.name, path),
                    style = MaterialTheme.typography.labelLarge,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.weight(1f),
                )
                TextButton(
                    onClick = { root?.let { port.ensureListing(it.id, path, refresh = true) } },
                    modifier = Modifier.testTag(FOLDER_SHEET_REFRESH_TAG),
                ) { Text("↻") }
            }

            port.download?.let { info ->
                DownloadBanner(info) { port.cancelDownload() }
            }

            if (root == null) {
                Box(modifier = Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
                    Text("文件夹不可用", color = MaterialTheme.colorScheme.onSurfaceVariant)
                }
                return@Column
            }

            val listing = port.listing(root.id, path)
            Box(modifier = Modifier.weight(1f).fillMaxWidth()) {
                when {
                    listing == null || (listing.loading && listing.entries.isEmpty()) -> Box(
                        modifier = Modifier.fillMaxSize(),
                        contentAlignment = Alignment.Center,
                    ) {
                        CircularProgressIndicator(modifier = Modifier.size(28.dp), strokeWidth = 2.dp)
                    }
                    listing.error != null -> Column(
                        modifier = Modifier.fillMaxSize().padding(8.dp),
                        horizontalAlignment = Alignment.CenterHorizontally,
                        verticalArrangement = Arrangement.Center,
                    ) {
                        Text(
                            FolderFormat.listErrorText(listing.error!!),
                            style = MaterialTheme.typography.bodyMedium,
                            modifier = Modifier.testTag(FOLDER_SHEET_ERROR_TAG),
                        )
                        TextButton(onClick = { port.ensureListing(root.id, path, refresh = true) }) {
                            Text("重试")
                        }
                    }
                    listing.entries.isEmpty() -> Box(
                        modifier = Modifier.fillMaxSize().testTag(FOLDER_SHEET_EMPTY_TAG),
                        contentAlignment = Alignment.Center,
                    ) {
                        Text("空文件夹", color = MaterialTheme.colorScheme.onSurfaceVariant)
                    }
                    else -> LazyColumn(state = listState, modifier = Modifier.fillMaxSize()) {
                        itemsIndexed(
                            listing.entries,
                            key = { _, entry -> "${root.id}/$path/${entry.name}" },
                        ) { index, entry ->
                            SheetEntryRow(
                                entry = entry,
                                port = port,
                                index = index,
                                onTap = {
                                    if (entry.isDir) path = childPath(entry) else fileTap(entry)
                                },
                                onEnter = { path = childPath(entry) },
                                onOpen = { port.openOnPc(root.id, childPath(entry)) },
                                onDownload = { startDownload(entry) },
                                onReveal = { port.revealOnPc(root.id, childPath(entry)) },
                                onPreview = { startPreview(entry) },
                            )
                        }
                        if (listing.entries.size < listing.total) {
                            item {
                                Box(
                                    modifier = Modifier.fillMaxWidth().height(44.dp),
                                    contentAlignment = Alignment.Center,
                                ) {
                                    if (listing.loadingMore) {
                                        CircularProgressIndicator(
                                            modifier = Modifier.size(20.dp),
                                            strokeWidth = 2.dp,
                                        )
                                    } else {
                                        TextButton(
                                            onClick = {
                                                port.ensureListing(
                                                    root.id, path, startIndex = listing.entries.size,
                                                )
                                            },
                                            modifier = Modifier.testTag(FOLDER_SHEET_MORE_TAG),
                                        ) { Text("加载更多") }
                                    }
                                }
                            }
                        }
                        if (listing.truncated) {
                            item {
                                Text(
                                    "仅显示前 ${ProtocolConsts.Folder.MAX_ENTRIES} 项（PC 端目录条目上限）",
                                    style = MaterialTheme.typography.labelSmall,
                                    color = MaterialTheme.colorScheme.error,
                                    modifier = Modifier.padding(8.dp),
                                )
                            }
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
                    root?.let { port.download(it.id, childPath(entry)) }
                    pendingDownload = null
                }) { Text("下载") }
            },
            dismissButton = {
                TextButton(onClick = { pendingDownload = null }) { Text("取消") }
            },
            modifier = Modifier.testTag(FOLDER_DOWNLOAD_CONFIRM_TAG),
        )
    }
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun SheetEntryRow(
    entry: FolderEntry,
    port: FolderPort,
    index: Int,
    onTap: () -> Unit,
    onEnter: () -> Unit,
    onOpen: () -> Unit,
    onDownload: () -> Unit,
    onReveal: () -> Unit,
    onPreview: () -> Unit,
) {
    var menu by remember(entry.name) { mutableStateOf(false) }
    Box {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(10.dp))
                .combinedClickable(onClick = onTap, onLongClick = { menu = true })
                .testTag(FOLDER_SHEET_ROW_TAG_PREFIX + index)
                .padding(horizontal = 10.dp, vertical = 8.dp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(10.dp),
        ) {
            FolderEntryThumb(
                entry = entry,
                port = port,
                size = 34.dp,
                folderTint = MaterialTheme.colorScheme.primary,
                badgeBg = MaterialTheme.colorScheme.surfaceVariant,
                badgeText = MaterialTheme.colorScheme.onSurfaceVariant,
                corner = 6.dp,
            )
            Column(modifier = Modifier.weight(1f)) {
                Text(
                    entry.name,
                    style = MaterialTheme.typography.bodyMedium,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
                val meta = if (entry.isDir) "文件夹" else buildString {
                    append(FolderFormat.size(entry.size))
                    val t = FolderFormat.time(entry.mtimeSec)
                    if (t.isNotEmpty()) append(" · $t")
                }
                Text(
                    meta,
                    style = MaterialTheme.typography.labelSmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                    maxLines = 1,
                )
            }
            if (entry.isDir) {
                Text("›", color = MaterialTheme.colorScheme.onSurfaceVariant)
            }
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

/** 下载进度横幅（弹层顶部；来自 FileTransferController RECEIVE 状态）。 */
@Composable
private fun DownloadBanner(info: FolderDownloadInfo, onCancel: () -> Unit) {
    val fraction = if (info.total > 0) (info.done.toFloat() / info.total).coerceIn(0f, 1f) else 0f
    Column(
        modifier = Modifier
            .fillMaxWidth()
            .padding(vertical = 4.dp)
            .clip(RoundedCornerShape(10.dp))
            .background(MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.55f))
            .padding(horizontal = 10.dp, vertical = 6.dp),
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text(
                text = "下载中：${info.name}（${(fraction * 100).toInt()}%）",
                style = MaterialTheme.typography.labelSmall,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
                modifier = Modifier.weight(1f),
            )
            TextButton(onClick = onCancel) { Text("取消", fontSize = 11.sp) }
        }
        LinearProgressIndicator(
            progress = { fraction },
            modifier = Modifier.fillMaxWidth().height(3.dp).padding(top = 2.dp),
        )
    }
}
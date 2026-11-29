package com.simpletouch.feature.workspace

import android.os.SystemClock
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.luminance
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.simpletouch.designsystem.LocalCanvasColors

/** 磁贴 testTag 前缀（androidTest 定位；完整 tag=前缀+boardId 前 8 位+"_"+tileId）。 */
const val TILE_BOARD_CELL_TAG_PREFIX = "workspace_tile_"

/**
 * 磁贴板画布组件（0.42.0）：Win10 式自由画布——PC 端 TILE_SYNC 下发扁平磁贴列表
 * （row/col/span 为拖放吸附后的绝对坐标，无分组），手机按坐标直接渲染并保留空格；
 * 点按回发 boardId+tileId，由 PC 执行动作。
 *
 * - 编辑态：纯边框占位（不读实时数据，任务栏/剪贴板/文件夹同语义）
 * - 运行态空态：PC 不支持 / 未连接 / 同步中 / 暂无磁贴板 / 绑定板不存在 / 板为空
 * - 网格：方格 44–96dp 自适应；超宽横向滚动、超高纵向滚动；空格/网格线可见
 * - 磁贴：PC 背景色 + 图标 + 标签；文字颜色按背景亮度自动黑/白；点按 300ms 去抖
 * - 动态样式（0.43）：liveKind/style 已随文档透传，本版本按静态回落
 */
@OptIn(ExperimentalFoundationApi::class)
@Composable
internal fun TileBoardWidget(
    widget: TileBoard,
    canvasW: Float,
    canvasH: Float,
    editing: Boolean,
    selected: Boolean,
    enabled: Boolean,
    port: TileBoardPort,
    onSelect: () -> Unit,
    onDrag: (androidx.compose.ui.geometry.Offset) -> Unit,
) {
    val canvas = LocalCanvasColors.current
    val shape = tileBoardShape(widget.shape)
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
                // 运行态由磁贴自行处理点击；外层 clickable 只用于编辑选中（防吞子级点击）
                clickable = editing,
            )
            .clip(shape)
            .background(canvas.glassStrong)
            .border(1.dp, canvas.line, shape)
            .then(
                if (editing && selected) {
                    Modifier.canvasSelectionFrame(shape = shape, inset = 3.dp)
                } else {
                    Modifier
                }
            ),
    ) {
        when {
            editing -> TileBoardEditPlaceholder()
            !enabled -> TileBoardHint("PC 不支持磁贴板")
            !port.supported -> TileBoardHint("未连接")
            port.syncing -> TileBoardHint("同步中…")
            port.boards.isEmpty() -> TileBoardHint("PC 暂无磁贴板")
            else -> {
                val boardId = widget.config.boardId ?: port.defaultBoardId
                val board = if (widget.config.boardId == null) {
                    port.boards.firstOrNull { it.id == boardId } ?: port.boards.firstOrNull()
                } else {
                    port.boards.firstOrNull { it.id == boardId }
                }
                when {
                    board == null -> TileBoardHint("磁贴板不存在")
                    board.tiles.isEmpty() -> TileBoardHint("磁贴板为空")
                    else -> TileBoardContent(board = board, port = port)
                }
            }
        }
    }
}

/** 编辑态固定占位（纯边框+标签，不读实时数据）。 */
@Composable
private fun TileBoardEditPlaceholder() {
    val canvas = LocalCanvasColors.current
    Box(
        modifier = Modifier
            .fillMaxSize()
            .border(2.dp, canvas.lineStrong, RoundedCornerShape(10.dp)),
        contentAlignment = Alignment.Center,
    ) {
        Text(
            "磁贴板",
            style = MaterialTheme.typography.labelMedium,
            color = canvas.textDim,
        )
    }
}

/** 空态/不支持提示（居中灰字，外层面板已绘制玻璃底）。 */
@Composable
private fun TileBoardHint(text: String) {
    val canvas = LocalCanvasColors.current
    Box(modifier = Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
        Text(text, style = MaterialTheme.typography.labelMedium, color = canvas.textDim)
    }
}

@Composable
private fun TileBoardContent(board: TileBoardView, port: TileBoardPort) {
    val canvas = LocalCanvasColors.current
    BoxWithConstraints(modifier = Modifier.fillMaxSize()) {
        val columns = board.columns.coerceIn(2, 6)
        val padding = 8.dp
        val gap = 6.dp
        val available = maxWidth - padding * 2
        val rawCell = (available - gap * (columns - 1)) / columns
        // 磁贴最小 44dp（低于则横向滚动），最大 96dp（宽屏不无限拉伸）
        val cell = rawCell.coerceIn(44.dp, 96.dp)
        val boardWidth = cell * columns + gap * (columns - 1)
        val rows = board.tiles.maxOfOrNull { it.row + it.spanH }?.coerceAtLeast(1) ?: 1
        val boardHeight = cell * rows + gap * (rows - 1)
        val gridColor = canvas.line.copy(alpha = 0.35f)

        Column(
            modifier = Modifier
                .fillMaxSize()
                .verticalScroll(rememberScrollState())
                .padding(horizontal = padding, vertical = 6.dp),
        ) {
            Box(modifier = Modifier.fillMaxWidth().horizontalScroll(rememberScrollState())) {
                // 自由画布：磁贴按 PC 拖放吸附的 row/col 绝对定位；空格保留，不重排
                Box(
                    modifier = Modifier
                        .width(boardWidth)
                        .height(boardHeight)
                        .drawBehind {
                            val cellPx = cell.toPx()
                            val gapPx = gap.toPx()
                            for (c in 1 until columns) {
                                val x = c * (cellPx + gapPx) - gapPx / 2
                                drawLine(gridColor, Offset(x, 0f), Offset(x, size.height), 1f)
                            }
                            for (r in 1 until rows) {
                                val y = r * (cellPx + gapPx) - gapPx / 2
                                drawLine(gridColor, Offset(0f, y), Offset(size.width, y), 1f)
                            }
                        },
                ) {
                    board.tiles.forEach { tile ->
                        Box(
                            modifier = Modifier
                                .offset(x = (cell + gap) * tile.col, y = (cell + gap) * tile.row)
                                .size(
                                    width = cell * tile.spanW + gap * (tile.spanW - 1),
                                    height = cell * tile.spanH + gap * (tile.spanH - 1),
                                ),
                        ) {
                            TileCell(tile = tile, boardId = board.id, port = port)
                        }
                    }
                }
            }
        }
    }
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun TileCell(tile: TileView, boardId: String, port: TileBoardPort) {
    val background = Color(tile.colorArgb)
    val foreground = if (background.luminance() > 0.55f) Color(0xFF1A1A1A) else Color.White
    var lastTap by remember(tile.id) { mutableLongStateOf(0L) }
    val icon = tile.iconId?.let(port::resolveIcon)
    Box(
        modifier = Modifier
            .fillMaxSize()
            .clip(RoundedCornerShape(6.dp))
            .background(background)
            .testTag(TILE_BOARD_CELL_TAG_PREFIX + boardId.take(8) + "_" + tile.id)
            .combinedClickable(
                onClick = {
                    val now = SystemClock.elapsedRealtime()
                    if (now - lastTap < 300L) return@combinedClickable
                    lastTap = now
                    port.sendAction(boardId, tile.id)
                },
                onLongClick = null,
            )
            .padding(6.dp),
        contentAlignment = Alignment.Center,
    ) {
        if (tile.spanW >= 2) {
            Row(
                modifier = Modifier.fillMaxSize(),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(8.dp),
            ) {
                TileIcon(icon = icon, label = tile.label, tint = foreground, size = 34.dp)
                Column(modifier = Modifier.weight(1f)) {
                    Text(
                        tile.label.ifEmpty { " " },
                        style = MaterialTheme.typography.bodyMedium.copy(fontWeight = FontWeight.SemiBold),
                        color = foreground,
                        maxLines = if (tile.spanH > 1) 3 else 2,
                        overflow = TextOverflow.Ellipsis,
                    )
                }
            }
        } else {
            Column(
                modifier = Modifier.fillMaxSize(),
                horizontalAlignment = Alignment.CenterHorizontally,
                verticalArrangement = Arrangement.Center,
            ) {
                if (icon != null) {
                    Image(
                        bitmap = icon,
                        contentDescription = tile.label.ifEmpty { null },
                        contentScale = ContentScale.Fit,
                        modifier = Modifier.size(34.dp),
                    )
                    if (tile.label.isNotEmpty()) Spacer(modifier = Modifier.height(4.dp))
                }
                if (tile.label.isNotEmpty()) {
                    Text(
                        tile.label,
                        style = MaterialTheme.typography.labelSmall.copy(
                            fontWeight = FontWeight.Medium,
                            fontSize = 11.sp,
                        ),
                        color = foreground,
                        maxLines = 2,
                        overflow = TextOverflow.Ellipsis,
                        textAlign = androidx.compose.ui.text.style.TextAlign.Center,
                    )
                }
            }
        }
    }
}

@Composable
private fun TileIcon(icon: ImageBitmap?, label: String, tint: Color, size: Dp) {
    if (icon != null) {
        Image(
            bitmap = icon,
            contentDescription = label.ifEmpty { null },
            contentScale = ContentScale.Fit,
            modifier = Modifier.size(size),
        )
    } else if (label.isNotEmpty()) {
        Box(
            modifier = Modifier.size(size),
            contentAlignment = Alignment.Center,
        ) {
            Text(
                label.take(1),
                style = MaterialTheme.typography.titleMedium,
                color = tint,
            )
        }
    }
}

/** 磁贴板外形：胶囊=18dp、方角=10dp（与任务栏/剪贴板面板观感一致）。 */
private fun tileBoardShape(shape: String) =
    if (shape == ButtonShape.RECT) RoundedCornerShape(10.dp) else RoundedCornerShape(18.dp)
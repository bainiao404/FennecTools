package com.fennectools.feature.workspace

import com.fennectools.core.workspace.*

import android.os.SystemClock
import androidx.annotation.DrawableRes
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.tween
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.Image
import androidx.compose.foundation.LocalIndication
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsPressedAsState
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
import androidx.compose.foundation.shape.CircleShape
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
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.graphics.luminance
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.fennectools.core.designsystem.LocalCanvasColors
import com.fennectools.core.designsystem.MiIcon
import com.fennectools.core.designsystem.MiIcons
import com.fennectools.core.designsystem.MiTokens

/** 磁贴 testTag 前缀（androidTest 定位；完整 tag=前缀+boardId 前 8 位+"_"+tileId）。 */
const val TILE_BOARD_CELL_TAG_PREFIX = "workspace_tile_"

/** 板头 testTag（0.47：名称/默认/同步态）。 */
const val TILE_BOARD_HEADER_TAG = "workspace_tile_board_header"

/** 空板/未连接提示 testTag（0.47）。 */
const val TILE_BOARD_EMPTY_TAG = "workspace_tile_board_empty"

/**
 * 磁贴板画布组件（0.47.0 静态体验版）：Win10 式自由画布——PC 端 TILE_SYNC 下发扁平磁贴列表
 * （row/col/span 为拖放吸附后的绝对坐标，无分组），手机按坐标直接渲染并保留空格。
 *
 * 0.47 变化：
 * - 运行态不再画常驻网格线（网格只在编辑态可见），整体更像启动器；
 * - 板头显示板名 / 默认徽标 / 已同步态；
 * - 按下缩放 + 涟漪反馈，点按仍只回发 boardId+tileId；
 * - 按格子尺寸自动收窄字阶（紧凑尺寸 1×1 单行、2×1 保留两行）；
 * - 编辑态直接渲染真实布局 + 网格参考线，而不是纯占位；
 * - 空态/未连接/不支持给出原因说明（动作入口由 app 层导航承接）。
 *
 * - 点按 300ms 去抖；动态磁贴（0.48）仍按静态回落。
 *
 * 0.50 视觉对齐 PC：2×2/竖长磁贴纵向居中、无图标字母牌、磁贴阴影/sheen/描边、
 * 运行态低对比空格槽与板头「列 × 磁贴」计数。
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
        val board = resolveBoard(widget, port)
        when {
            editing && enabled && port.supported && board != null -> {
                TileBoardContent(board = board, port = port, editing = true)
            }
            editing -> TileBoardEditPlaceholder()
            !enabled -> TileBoardStateHint(
                icon = MiIcons.Monitor,
                title = "PC 不支持磁贴板",
                body = "升级 PC 端后重新连接即可读取磁贴布局。",
            )
            !port.supported -> TileBoardStateHint(
                icon = MiIcons.Monitor,
                title = "未连接",
                body = "PC 连接后自动同步磁贴板；布局仍保存在 PC 上。",
            )
            port.syncing -> TileBoardStateHint(
                icon = MiIcons.Refresh,
                title = "同步中…",
                body = "正在接收 PC 磁贴布局，稍候即可显示。",
            )
            port.boards.isEmpty() -> TileBoardStateHint(
                icon = MiIcons.Monitor,
                title = "PC 暂无磁贴板",
                body = "在 PC「磁贴」页创建磁贴板后会自动出现。",
            )
            board == null -> TileBoardStateHint(
                icon = MiIcons.Monitor,
                title = "磁贴板不存在",
                body = "绑定的板已删除；可在属性面板改选默认板。",
            )
            else -> TileBoardContent(board = board, port = port, editing = false)
        }
    }
}

/** 解析组件绑定：绑定 id 优先，否则 PC 默认板，最后退回第一块板。 */
private fun resolveBoard(widget: TileBoard, port: TileBoardPort): TileBoardView? {
    if (port.boards.isEmpty()) return null
    val bound = widget.config.boardId
    if (bound != null) return port.boards.firstOrNull { it.id == bound }
    val defaultId = port.defaultBoardId
    return port.boards.firstOrNull { it.id == defaultId } ?: port.boards.firstOrNull()
}

/** 编辑态无板/未连接时保留纯边框占位（不读实时数据）。 */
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

@Composable
private fun TileBoardContent(board: TileBoardView, port: TileBoardPort, editing: Boolean) {
    val canvas = LocalCanvasColors.current
    BoxWithConstraints(modifier = Modifier.fillMaxSize()) {
        val columns = board.columns.coerceIn(2, 6)
        val dense = maxWidth < 460.dp || maxHeight < 320.dp
        val padding = if (dense) 5.dp else 8.dp
        val gap = if (dense) 4.dp else 7.dp
        val rows = board.tiles.maxOfOrNull { it.row + it.spanH }?.coerceAtLeast(1) ?: 1
        val showHeader = maxHeight > 220.dp
        val headerSpace = if (showHeader) 28.dp else 0.dp
        val verticalPadding = if (showHeader) 0.dp else if (dense) 3.dp else 5.dp
        // 0.47：宽高双约束取小——组件较矮时缩小格子保证行数完整，而不是裁掉最后一行。
        val availableWidth = (maxWidth - padding * 2).coerceAtLeast(44.dp)
        val availableHeight =
            (maxHeight - padding * 2 - headerSpace - verticalPadding * 2).coerceAtLeast(44.dp)
        val rawCellWidth = (availableWidth - gap * (columns - 1)) / columns
        val rawCellHeight = (availableHeight - gap * (rows - 1)) / rows
        // 磁贴最小 44dp（低于则滚动），最大 96dp（宽屏不无限拉伸）
        val cell = minOf(rawCellWidth, rawCellHeight).coerceIn(44.dp, 96.dp)
        val compact = cell < 64.dp
        val boardWidth = cell * columns + gap * (columns - 1)
        val boardHeight = cell * rows + gap * (rows - 1)
        val occupied = remember(board, columns, rows) {
            buildSet {
                board.tiles.forEach { tile ->
                    for (r in tile.row until (tile.row + tile.spanH).coerceAtMost(rows)) {
                        for (c in tile.col until (tile.col + tile.spanW).coerceAtMost(columns)) {
                            add(r * columns + c)
                        }
                    }
                }
            }
        }

        Column(
            modifier = Modifier
                .fillMaxSize()
                .verticalScroll(rememberScrollState())
                .padding(horizontal = padding, vertical = verticalPadding),
        ) {
            if (showHeader) {
                TileBoardHeader(
                    board = board,
                    isDefault = board.id == port.defaultBoardId,
                    editing = editing,
                )
            }
            if (board.tiles.isEmpty()) {
                TileBoardEmpty(
                    modifier = Modifier
                        .fillMaxWidth()
                        .height(if (showHeader) 190.dp else 168.dp),
                )
            } else {
                Box(
                    modifier = Modifier
                        .fillMaxWidth()
                        .horizontalScroll(rememberScrollState()),
                    contentAlignment = Alignment.TopCenter,
                ) {
                    // 自由画布：磁贴按 PC 拖放吸附的 row/col 绝对定位；空格保留，不重排。
                    // 运行态渲染低对比空格槽位；编辑态再叠加网格参考线。
                    Box(
                        modifier = Modifier
                            .width(boardWidth)
                            .height(boardHeight)
                            .drawBehind {
                                val cellPx = cell.toPx()
                                val gapPx = gap.toPx()
                                val slotFill = canvas.line.copy(alpha = 0.05f)
                                val slotStroke = canvas.line.copy(alpha = 0.09f)
                                val corner = CornerRadius(8.dp.toPx())
                                for (r in 0 until rows) {
                                    for (c in 0 until columns) {
                                        if (occupied.contains(r * columns + c)) continue
                                        val topLeft = Offset(
                                            c * (cellPx + gapPx),
                                            r * (cellPx + gapPx),
                                        )
                                        drawRoundRect(
                                            color = slotFill,
                                            topLeft = topLeft,
                                            size = Size(cellPx, cellPx),
                                            cornerRadius = corner,
                                        )
                                        drawRoundRect(
                                            color = slotStroke,
                                            topLeft = topLeft,
                                            size = Size(cellPx, cellPx),
                                            cornerRadius = corner,
                                            style = Stroke(width = 1f),
                                        )
                                    }
                                }
                                if (editing) {
                                    val gridColor = canvas.line.copy(alpha = 0.36f)
                                    for (c in 1 until columns) {
                                        val x = c * (cellPx + gapPx) - gapPx / 2
                                        drawLine(
                                            gridColor,
                                            Offset(x, 0f),
                                            Offset(x, size.height),
                                            1f,
                                        )
                                    }
                                    for (r in 1 until rows) {
                                        val y = r * (cellPx + gapPx) - gapPx / 2
                                        drawLine(
                                            gridColor,
                                            Offset(0f, y),
                                            Offset(size.width, y),
                                            1f,
                                        )
                                    }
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
                                TileCell(
                                    tile = tile,
                                    boardId = board.id,
                                    port = port,
                                    cell = cell,
                                    compact = compact,
                                    editing = editing,
                                )
                            }
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun TileBoardHeader(board: TileBoardView, isDefault: Boolean, editing: Boolean) {
    val canvas = LocalCanvasColors.current
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .height(28.dp)
            .padding(horizontal = 4.dp)
            .testTag(TILE_BOARD_HEADER_TAG)
            .semantics {
                contentDescription = buildString {
                    append("磁贴板 ")
                    append(board.name.ifEmpty { "未命名板" })
                    if (isDefault) append("，默认板")
                }
            },
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(6.dp),
    ) {
        Box(
            modifier = Modifier
                .size(5.dp)
                .clip(CircleShape)
                .background(MiTokens.OkSolid),
        )
        Text(
            board.name.ifEmpty { "未命名板" },
            style = MaterialTheme.typography.labelMedium.copy(
                fontSize = 11.sp,
                fontWeight = FontWeight.SemiBold,
            ),
            color = canvas.text,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
            modifier = Modifier.weight(1f, fill = false),
        )
        if (isDefault) {
            Text(
                "默认",
                style = MaterialTheme.typography.labelSmall.copy(
                    fontSize = 8.sp,
                    fontWeight = FontWeight.SemiBold,
                ),
                color = MiTokens.Warn,
                modifier = Modifier
                    .clip(RoundedCornerShape(6.dp))
                    .background(MiTokens.Warn.copy(alpha = 0.15f))
                    .padding(horizontal = 5.dp, vertical = 1.dp),
            )
        }
        if (editing) {
            Text(
                "编辑中",
                style = MaterialTheme.typography.labelSmall.copy(
                    fontSize = 8.sp,
                    fontWeight = FontWeight.SemiBold,
                ),
                color = canvas.accent,
                modifier = Modifier
                    .clip(RoundedCornerShape(6.dp))
                    .background(canvas.accent.copy(alpha = 0.15f))
                    .padding(horizontal = 5.dp, vertical = 1.dp),
            )
        }
        Text(
            "${board.columns} 列 · ${board.tileCount} 磁贴",
            style = MaterialTheme.typography.labelSmall.copy(fontSize = 8.sp),
            color = canvas.textDim,
            maxLines = 1,
        )
        Spacer(modifier = Modifier.weight(1f))
        Text(
            "已同步",
            style = MaterialTheme.typography.labelSmall.copy(fontSize = 9.sp),
            color = canvas.textDim,
        )
    }
}

@Composable
private fun TileBoardEmpty(modifier: Modifier = Modifier) {
    val canvas = LocalCanvasColors.current
    Column(
        modifier = modifier
            .testTag(TILE_BOARD_EMPTY_TAG)
            .padding(horizontal = 12.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.Center,
    ) {
        Box(
            modifier = Modifier
                .size(38.dp)
                .clip(RoundedCornerShape(12.dp))
                .background(canvas.accent.copy(alpha = 0.14f)),
            contentAlignment = Alignment.Center,
        ) {
            MiIcon(icon = MiIcons.Plus, contentDescription = null, modifier = Modifier.size(19.dp), tint = canvas.accent)
        }
        Spacer(modifier = Modifier.height(7.dp))
        Text(
            "磁贴板为空",
            style = MaterialTheme.typography.labelLarge.copy(fontWeight = FontWeight.SemiBold),
            color = canvas.text,
        )
        Spacer(modifier = Modifier.height(2.dp))
        Text(
            "在 PC「磁贴」页添加磁贴，保存后会同步到这里。",
            style = MaterialTheme.typography.labelSmall.copy(fontSize = 10.sp),
            color = canvas.textDim,
            textAlign = TextAlign.Center,
            maxLines = 2,
            overflow = TextOverflow.Ellipsis,
        )
    }
}

@Composable
private fun TileBoardStateHint(
    @DrawableRes icon: Int,
    title: String,
    body: String,
) {
    val canvas = LocalCanvasColors.current
    Column(
        modifier = Modifier
            .fillMaxSize()
            .padding(horizontal = 14.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.Center,
    ) {
        Box(
            modifier = Modifier
                .size(38.dp)
                .clip(RoundedCornerShape(12.dp))
                .background(canvas.card),
            contentAlignment = Alignment.Center,
        ) {
            MiIcon(icon = icon, contentDescription = null, modifier = Modifier.size(19.dp), tint = canvas.textDim)
        }
        Spacer(modifier = Modifier.height(7.dp))
        Text(
            title,
            style = MaterialTheme.typography.labelLarge.copy(fontWeight = FontWeight.SemiBold),
            color = canvas.text,
        )
        Spacer(modifier = Modifier.height(2.dp))
        Text(
            body,
            style = MaterialTheme.typography.labelSmall.copy(fontSize = 10.sp),
            color = canvas.textDim,
            textAlign = TextAlign.Center,
            maxLines = 3,
            overflow = TextOverflow.Ellipsis,
        )
    }
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun TileCell(
    tile: TileView,
    boardId: String,
    port: TileBoardPort,
    cell: Dp,
    compact: Boolean,
    editing: Boolean,
) {
    val background = Color(tile.colorArgb)
    val foreground = if (background.luminance() > 0.55f) Color(0xFF1A1A1A) else Color.White
    var lastTap by remember(tile.id) { mutableLongStateOf(0L) }
    val interaction = remember(tile.id) { MutableInteractionSource() }
    val pressed by interaction.collectIsPressedAsState()
    val scale by animateFloatAsState(
        targetValue = if (pressed && !editing) 0.955f else 1f,
        animationSpec = tween(durationMillis = 110),
        label = "tile_press",
    )
    val icon = tile.iconId?.let(port::resolveIcon)
    val wide = tile.spanW > 1
    val tall = tile.spanH > 1
    val large = wide && tall
    val labelSize = when {
        large -> if (compact) 12.sp else 14.sp
        wide -> if (compact) 10.sp else 12.sp
        cell < 54.dp -> 9.sp
        cell < 66.dp -> 10.sp
        else -> 11.sp
    }
    val iconSize = when {
        large -> (cell.value * 0.42f).dp.coerceIn(30.dp, 46.dp)
        tall -> (cell.value * 0.36f).dp.coerceIn(24.dp, 38.dp)
        compact -> (cell.value * 0.30f).dp.coerceIn(16.dp, 28.dp)
        else -> (cell.value * 0.34f).dp.coerceIn(22.dp, 36.dp)
    }
    val contentPadding = when {
        large -> 12.dp
        compact -> 4.dp
        else -> 8.dp
    }
    val radius = when {
        large -> 14.dp
        compact -> 8.dp
        else -> 11.dp
    }
    val shape = RoundedCornerShape(radius)
    val sheen = remember(background) {
        Brush.verticalGradient(
            0f to Color.White.copy(alpha = 0.10f),
            0.6f to Color.Transparent,
        )
    }
    val interactionModifier = if (editing) {
        Modifier
    } else {
        Modifier.combinedClickable(
            interactionSource = interaction,
            indication = LocalIndication.current,
            onClickLabel = "在 PC 上打开",
            onClick = {
                val now = SystemClock.elapsedRealtime()
                if (now - lastTap < 300L) return@combinedClickable
                lastTap = now
                port.sendAction(boardId, tile.id)
            },
        )
    }

    Box(
        modifier = Modifier
            .fillMaxSize()
            .graphicsLayer {
                scaleX = scale
                scaleY = scale
            }
            .shadow(elevation = if (compact) 2.dp else 3.dp, shape = shape, clip = false)
            .clip(shape)
            .background(background)
            .background(brush = sheen)
            .border(1.dp, Color.White.copy(alpha = 0.10f), shape)
            .testTag(TILE_BOARD_CELL_TAG_PREFIX + boardId.take(8) + "_" + tile.id)
            .semantics {
                contentDescription = buildString {
                    append("磁贴 ")
                    append(tile.label.ifEmpty { "未命名" })
                    if (!editing) append("，点按在 PC 上打开")
                }
            }
            .then(interactionModifier)
            .padding(contentPadding),
        contentAlignment = Alignment.Center,
    ) {
        if (pressed && !editing) {
            Box(
                modifier = Modifier
                    .fillMaxSize()
                    .background(Color.White.copy(alpha = 0.055f)),
            )
        }
        if (wide && !large) {
            Row(
                modifier = Modifier.fillMaxSize(),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(if (compact) 6.dp else 9.dp),
            ) {
                if (icon != null) {
                    TileIcon(icon = icon, size = iconSize)
                }
                Text(
                    tile.label.ifEmpty { " " },
                    style = MaterialTheme.typography.bodyMedium.copy(
                        fontWeight = FontWeight.SemiBold,
                        fontSize = labelSize,
                    ),
                    color = foreground,
                    maxLines = if (compact) 1 else 2,
                    overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.weight(1f),
                )
            }
        } else {
            Column(
                modifier = Modifier.fillMaxSize(),
                horizontalAlignment = Alignment.CenterHorizontally,
                verticalArrangement = Arrangement.Center,
            ) {
                if (icon != null) {
                    TileIcon(icon = icon, size = iconSize)
                    Spacer(
                        modifier = Modifier.height(
                            when {
                                large -> 10.dp
                                tall -> 8.dp
                                compact -> 2.dp
                                else -> 4.dp
                            },
                        ),
                    )
                }
                if (tile.label.isNotEmpty()) {
                    Text(
                        tile.label,
                        style = MaterialTheme.typography.labelSmall.copy(
                            fontWeight = FontWeight.SemiBold,
                            fontSize = labelSize,
                        ),
                        color = foreground,
                        maxLines = if (tall) 2 else 1,
                        overflow = TextOverflow.Ellipsis,
                        textAlign = TextAlign.Center,
                    )
                }
            }
        }
    }
}

/**
 * 磁贴图标（仅渲染 PC 下发的真实图标；无图标时留空——不再以标题首字占位，
 * 标题本身已由相邻文本/组件语义承载）。
 */
@Composable
private fun TileIcon(icon: ImageBitmap, size: Dp) {
    Image(
        bitmap = icon,
        contentDescription = null,
        contentScale = ContentScale.Fit,
        modifier = Modifier.size(size),
    )
}

/** 磁贴板外形：胶囊=18dp、方角=10dp（与任务栏/剪贴板面板观感一致）。 */
private fun tileBoardShape(shape: String) =
    if (shape == ButtonShape.RECT) RoundedCornerShape(10.dp) else RoundedCornerShape(18.dp)
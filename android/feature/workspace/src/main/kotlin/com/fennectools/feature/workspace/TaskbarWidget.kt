package com.fennectools.feature.workspace

import com.fennectools.core.workspace.*

import androidx.compose.foundation.Image
import androidx.compose.foundation.ExperimentalFoundationApi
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
import androidx.compose.material3.AlertDialog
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
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.RoundRect
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.PathEffect
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.fennectools.core.designsystem.LocalCanvasColors
import com.fennectools.core.protocol.ProtocolConsts

/** 任务栏图标格子 testTag 前缀（androidTest 定位，完整 tag=前缀+组下标）。 */
const val TASKBAR_ITEM_TAG_PREFIX = "workspace_taskbar_item_"

/** 任务栏关闭确认弹层 testTag（androidTest 定位）。 */
const val TASKBAR_CLOSE_CONFIRM_TAG = "workspace_taskbar_close_confirm"

/** 任务栏堆叠计数角标 testTag 前缀（0.25.0，完整 tag=前缀+组下标）。 */
const val TASKBAR_BADGE_TAG_PREFIX = "workspace_taskbar_badge_"

/** 任务栏堆叠窗口列表弹层 testTag（0.25.0）。 */
const val TASKBAR_WINDOW_LIST_TAG = "workspace_taskbar_window_list"

/** 任务栏窗口列表行 testTag 前缀（0.25.0，完整 tag=前缀+组员下标）。 */
const val TASKBAR_WINDOW_ROW_PREFIX = "workspace_taskbar_window_row_"

/**
 * 任务栏画布组件（0.24.0；0.25.0 网格/堆叠）：镜像 PC 系统任务栏为图标 dock——内容为
 * [TaskbarPort] 推送的 TaskbarSync 全量快照，显示配置 [TaskbarConfig]（图标大小/堆叠开关）。
 *
 * - 运行态：格子=配置值（24–64dp）；列数=floor(可视宽/格)、行数=floor(可视高/行高)，
 *   **仅容纳 1 行→单行+横向滚动（0.24.0 行为）、≥2 行→行主序网格+溢出纵向滚动**；
 *   **仿真任务栏单击**=ACTIVATE（未在前台→激活/还原、已在前台→PC 端最小化），固定未运行
 *   项=LAUNCH；**长按=关闭确认弹层**（0.24.0 用户决策，仅窗口项）
 * - **堆叠**（0.25.0，开关默认开）：iconId 相同的条目合并一格+右上角计数角标；点按堆叠
 *   组=组内窗口列表（点行=激活）、长按=同弹层增加逐窗口「关闭」（仍走关闭二次确认）；
 *   指示条按组聚合（任一前台=实色/全最小化=图标变暗/否则淡色）
 * - 视觉：前台=底部指示条（primary 实色）、后台=指示条淡色、最小化=图标 alpha 0.5、
 *   固定未运行=无指示条；图标解析 miss → 占位圆+标题首字（app 层按需 REQ 拉取后重组）
 * - 空态提示：!caps.taskbar=「PC 不支持」（text 先例）、断线=「未连接」、空快照=「任务栏为空」
 * - 编辑态：纯边框+「任务栏」标签（0.20.x 触摸板编辑态先例），渲染占位不读实时数据
 */
@OptIn(ExperimentalFoundationApi::class)
@Composable
internal fun TaskbarWidget(
    widget: Taskbar,
    canvasW: Float,
    canvasH: Float,
    editing: Boolean,
    selected: Boolean,
    enabled: Boolean,
    items: List<TaskbarItem>,
    supported: Boolean,
    resolveIcon: (String) -> ImageBitmap?,
    onSelect: () -> Unit,
    onDrag: (Offset) -> Unit,
    onAction: (id: Long, action: Int) -> Unit,
) {
    // 关闭确认目标（null=无弹层；0.24.0 用户决策——长按先确认，PC 端 WM_CLOSE 由应用保存提示兜底）
    var closeTarget by remember(widget.id) { mutableStateOf<TaskbarItem?>(null) }
    // 堆叠组窗口列表弹层目标（0.25.0；withClose=true=长按语义，行内提供关闭按钮）
    var listTarget by remember(widget.id) { mutableStateOf<TaskbarGroup?>(null) }
    var listWithClose by remember(widget.id) { mutableStateOf(false) }

    Box(
        modifier = Modifier
            .canvasNode(widget, canvasW, canvasH, editing, enabled, onSelect, onDrag)
            // 编辑态选中：外扩 3dp 虚线框（与 Action/手势组件同一选中语言）
            .then(
                if (editing && selected) {
                    Modifier.canvasSelectionFrame(
                        shape = taskbarShape(widget.shape),
                        inset = 3.dp,
                    )
                } else {
                    Modifier
                }
            ),
    ) {
        when {
            editing -> TaskbarEditPlaceholder(widget.shape, selected)
            !enabled -> TaskbarHint("PC 不支持")
            !supported -> TaskbarHint("未连接")
            items.isEmpty() -> TaskbarHint("任务栏为空")
            else -> TaskbarDock(
                items = items,
                config = widget.config,
                shape = widget.shape,
                resolveIcon = resolveIcon,
                onAction = onAction,
                onCloseRequest = { closeTarget = it },
                onStackRequest = { group, withClose ->
                    listTarget = group
                    listWithClose = withClose
                },
            )
        }
    }

    listTarget?.let { group ->
        TaskbarWindowListDialog(
            group = group,
            withClose = listWithClose,
            onDismiss = { listTarget = null },
            onActivate = { member ->
                listTarget = null
                onAction(
                    member.id,
                    if (member.state == ProtocolConsts.Taskbar.ItemState.PINNED_NOT_RUNNING) {
                        ProtocolConsts.Taskbar.Action.LAUNCH
                    } else {
                        ProtocolConsts.Taskbar.Action.ACTIVATE
                    },
                )
            },
            onCloseRequest = { member ->
                listTarget = null
                closeTarget = member
            },
        )
    }

    closeTarget?.let { target ->
        AlertDialog(
            onDismissRequest = { closeTarget = null },
            shape = MaterialTheme.shapes.large,
            title = { Text("关闭窗口") },
            text = {
                Text(
                    "确定关闭「${target.title.ifEmpty { "未命名窗口" }}」吗？",
                    style = MaterialTheme.typography.bodyMedium,
                )
            },
            confirmButton = {
                TextButton(
                    onClick = {
                        closeTarget = null
                        onAction(target.id, ProtocolConsts.Taskbar.Action.CLOSE)
                    },
                    modifier = Modifier.testTag(TASKBAR_CLOSE_CONFIRM_TAG),
                ) { Text("关闭") }
            },
            dismissButton = {
                TextButton(onClick = { closeTarget = null }) { Text("取消") }
            },
        )
    }
}

/**
 * 运行态图标 dock（0.25.0 网格布局）：格子=配置值钳制 24–64dp；行数=floor(可视高/行高)——
 * 1 行=单行横向滚动（0.24.0 行为），≥2 行=行主序网格（列数=floor(可视宽/格)），条目超出
 * 网格容量纵向滚动。分组按 [groupTaskbarItems]（stack=false 时每条目独立组）。
 */
@Composable
private fun TaskbarDock(
    items: List<TaskbarItem>,
    config: TaskbarConfig,
    shape: String,
    resolveIcon: (String) -> ImageBitmap?,
    onAction: (Long, Int) -> Unit,
    onCloseRequest: (TaskbarItem) -> Unit,
    onStackRequest: (TaskbarGroup, Boolean) -> Unit,
) {
    val groups = remember(items, config.stack) { groupTaskbarItems(items, config.stack) }
    val dockShape = taskbarShape(shape)
    // dock 玻璃底 + 1dp 边 + 轻阴影：深色=CanvasGlassStrong+白 8% / 浅色=白 72%+黑 10%
    val canvas = LocalCanvasColors.current
    BoxWithConstraints(
        modifier = Modifier
            .fillMaxSize()
            .shadow(elevation = if (canvas.dark) 6.dp else 3.dp, shape = dockShape, clip = false)
            .clip(dockShape)
            .background(canvas.glassStrong)
            .border(1.dp, canvas.line, dockShape),
    ) {
        val cell = config.iconSizeDp.dp
        val rowHeight = cell + CELL_EXTRA
        // 容纳数公式：n = floor((可用区 + 间隙) / (单元 + 间隙))（至少 1）
        val cols = ((maxWidth - HORIZONTAL_PADDING * 2 + GRID_GAP) / (cell + GRID_GAP))
            .toInt().coerceAtLeast(1)
        val rows = ((maxHeight - VERTICAL_PADDING * 2 + GRID_GAP) / (rowHeight + GRID_GAP))
            .toInt().coerceAtLeast(1)

        if (rows == 1) {
            Row(
                modifier = Modifier
                    .fillMaxSize()
                    .horizontalScroll(rememberScrollState())
                    .padding(horizontal = HORIZONTAL_PADDING, vertical = VERTICAL_PADDING),
                horizontalArrangement = Arrangement.spacedBy(GRID_GAP),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                groups.forEachIndexed { index, group ->
                    TaskbarGroupCell(group, index, cell, resolveIcon, onAction, onCloseRequest, onStackRequest)
                }
            }
        } else {
            Column(
                modifier = Modifier
                    .fillMaxSize()
                    .verticalScroll(rememberScrollState())
                    .padding(horizontal = HORIZONTAL_PADDING, vertical = VERTICAL_PADDING),
                verticalArrangement = Arrangement.spacedBy(GRID_GAP),
            ) {
                groups.chunked(cols).forEach { rowGroups ->
                    Row(horizontalArrangement = Arrangement.spacedBy(GRID_GAP)) {
                        rowGroups.forEach { group ->
                            // 网格模式行内下标仍取组全序下标，testTag 与单行模式一致
                            TaskbarGroupCell(
                                group = group,
                                index = groups.indexOfFirst { it === group },
                                cell = cell,
                                resolveIcon = resolveIcon,
                                onAction = onAction,
                                onCloseRequest = onCloseRequest,
                                onStackRequest = onStackRequest,
                            )
                        }
                    }
                }
            }
        }
    }
}

/**
 * 单个图标格子（组视图）：单成员组与 0.24.0 条目行为一致（点按=ACTIVATE/LAUNCH、长按=
 * 关闭确认）；堆叠组点按/长按=窗口列表弹层（长按带逐窗口关闭），图标右上角计数角标、
 * 指示条按组聚合状态渲染。
 */
@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun TaskbarGroupCell(
    group: TaskbarGroup,
    index: Int,
    cell: Dp,
    resolveIcon: (String) -> ImageBitmap?,
    onAction: (Long, Int) -> Unit,
    onCloseRequest: (TaskbarItem) -> Unit,
    onStackRequest: (TaskbarGroup, Boolean) -> Unit,
) {
    val isWindow = group.hasWindow
    val iconArea = cell - 6.dp
    val bitmap = resolveIcon(group.iconId)
    val dimmed = group.aggregateState == ProtocolConsts.Taskbar.ItemState.MINIMIZED
    val foreground = group.aggregateState == ProtocolConsts.Taskbar.ItemState.FOREGROUND
    // 0.32.0 P5.5：非前台图标 alpha 0.78（最小化 0.5），前台 1
    val iconAlpha = when {
        dimmed -> 0.5f
        foreground -> 1f
        else -> 0.78f
    }
    val canvas = LocalCanvasColors.current
    Column(
        modifier = Modifier
            .width(cell)
            .testTag(TASKBAR_ITEM_TAG_PREFIX + index)
            .combinedClickable(
                onClick = {
                    if (group.stacked) {
                        onStackRequest(group, false)
                    } else {
                        val member = group.members[0]
                        onAction(
                            member.id,
                            if (isWindow) ProtocolConsts.Taskbar.Action.ACTIVATE else ProtocolConsts.Taskbar.Action.LAUNCH,
                        )
                    }
                },
                onLongClick = {
                    when {
                        group.stacked -> onStackRequest(group, true)
                        isWindow -> onCloseRequest(group.members[0])
                    }
                },
            )
            .padding(vertical = 3.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        Box(
            modifier = Modifier
                .size(iconArea)
                // 固定但未运行项：虚线强描边（深色=白 30% / 浅色=黑 30%）
                .then(if (!isWindow) Modifier.pinnedDashedBorder(canvas.lineStrong) else Modifier),
            contentAlignment = Alignment.Center,
        ) {
            if (bitmap != null) {
                Image(
                    bitmap = bitmap,
                    contentDescription = group.members[0].title +
                        (if (group.stacked) " 等 ${group.members.size} 个窗口" else ""),
                    contentScale = ContentScale.Fit,
                    modifier = Modifier
                        .fillMaxSize()
                        .alpha(iconAlpha),
                )
            } else {
                // 占位：圆底+标题首字（app 层 REQ 到货后重组替换）
                Box(
                    modifier = Modifier
                        .fillMaxSize()
                        .clip(CircleShape)
                        .background(canvas.placeholder),
                    contentAlignment = Alignment.Center,
                ) {
                    Text(
                        group.members[0].title.trim().take(1).ifEmpty { "?" },
                        style = MaterialTheme.typography.labelMedium,
                        color = canvas.textDim,
                        maxLines = 1,
                    )
                }
            }
            // 堆叠计数角标（0.25.0）：右上角圆徽=组内窗口数
            if (group.stacked) {
                // 参考稿：15px 计数角标 + 2px 描边环（外 19dp 画布底色圆环），
                // 位置右上外溢 4dp（top:-5/right:-4 语义）
                Box(
                    modifier = Modifier
                        .align(Alignment.TopEnd)
                        .offset(x = 4.dp, y = (-4).dp)
                        .testTag(TASKBAR_BADGE_TAG_PREFIX + index)
                        .size(19.dp)
                        .clip(CircleShape)
                        .background(canvas.bg),
                    contentAlignment = Alignment.Center,
                ) {
                    Box(
                        modifier = Modifier
                            .size(15.dp)
                            .clip(CircleShape)
                            .background(canvas.accent),
                        contentAlignment = Alignment.Center,
                    ) {
                        Text(
                            group.members.size.toString(),
                            style = MaterialTheme.typography.labelSmall.copy(
                                fontSize = 9.sp,
                                fontWeight = FontWeight.Bold,
                            ),
                            color = Color.White,
                            maxLines = 1,
                        )
                    }
                }
            }
        }
        // 任务栏指示条（组聚合）：前台=实色、后台=淡色、最小化=更淡；纯固定项组无指示条
        if (isWindow) {
            val indicatorColor = when (group.aggregateState) {
                ProtocolConsts.Taskbar.ItemState.FOREGROUND -> canvas.accent
                ProtocolConsts.Taskbar.ItemState.MINIMIZED -> canvas.accent.copy(alpha = 0.25f)
                else -> canvas.accent.copy(alpha = 0.55f)
            }
            Spacer(modifier = Modifier.height(2.dp))
            Box(
                modifier = Modifier
                    .width(iconArea * 0.55f)
                    .height(3.dp)
                    .clip(RoundedCornerShape(2.dp))
                    .background(indicatorColor),
            )
        } else {
            Spacer(modifier = Modifier.height(5.dp))
        }
    }
}

/**
 * 堆叠组窗口列表弹层（0.25.0）：行=组内窗口（PC z 序）title+状态；点行=激活（固定项=LAUNCH，
 * [onDismiss] 后发动作）；[withClose]=长按语义，行尾「关闭」按钮转 [onCloseRequest]（仍走
 * 0.24.0 关闭二次确认）。
 */
@Composable
private fun TaskbarWindowListDialog(
    group: TaskbarGroup,
    withClose: Boolean,
    onDismiss: () -> Unit,
    onActivate: (TaskbarItem) -> Unit,
    onCloseRequest: (TaskbarItem) -> Unit,
) {
    AlertDialog(
        onDismissRequest = onDismiss,
        shape = MaterialTheme.shapes.large,
        title = { Text("窗口列表（${group.members.size}）") },
        text = {
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(2.dp),
            ) {
                group.members.forEachIndexed { index, member ->
                    Row(
                        modifier = Modifier
                            .fillMaxWidth()
                            .clip(RoundedCornerShape(8.dp))
                            .clickable { onActivate(member) }
                            .testTag(TASKBAR_WINDOW_ROW_PREFIX + index)
                            .padding(horizontal = 8.dp, vertical = 6.dp),
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        Column(modifier = Modifier.weight(1f)) {
                            Text(
                                member.title.ifEmpty { "未命名窗口" },
                                style = MaterialTheme.typography.bodyMedium,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis,
                            )
                            Text(
                                memberStateLabel(member.state),
                                style = MaterialTheme.typography.labelSmall,
                                color = MaterialTheme.colorScheme.onSurfaceVariant,
                            )
                        }
                        if (withClose &&
                            member.state != ProtocolConsts.Taskbar.ItemState.PINNED_NOT_RUNNING
                        ) {
                            TextButton(onClick = { onCloseRequest(member) }) { Text("关闭") }
                        }
                    }
                }
            }
        },
        confirmButton = { TextButton(onClick = onDismiss) { Text("取消") } },
        modifier = Modifier.testTag(TASKBAR_WINDOW_LIST_TAG),
    )
}

/** 窗口列表行状态标签（0.25.0）。 */
private fun memberStateLabel(state: Int) = when (state) {
    ProtocolConsts.Taskbar.ItemState.FOREGROUND -> "前台"
    ProtocolConsts.Taskbar.ItemState.MINIMIZED -> "最小化"
    ProtocolConsts.Taskbar.ItemState.PINNED_NOT_RUNNING -> "固定项（未运行）"
    else -> "后台"
}

/** 编辑态占位（纯边框+标签，不读实时数据——0.20.x 触摸板编辑态先例）。 */
@Composable
private fun TaskbarEditPlaceholder(shape: String, selected: Boolean) {
    val canvas = LocalCanvasColors.current
    Box(
        modifier = Modifier
            .fillMaxSize()
            .border(
                width = 2.dp,
                color = if (selected) canvas.accent else canvas.lineStrong,
                shape = taskbarShape(shape),
            ),
        contentAlignment = Alignment.Center,
    ) {
        Text(
            "任务栏",
            style = MaterialTheme.typography.labelMedium,
            color = canvas.textDim,
        )
    }
}

/** 空态/不支持提示（居中灰字，画布玻璃 dock 底）。 */
@Composable
private fun TaskbarHint(text: String) {
    val canvas = LocalCanvasColors.current
    val shape = taskbarShape(ButtonShape.PILL)
    Box(
        modifier = Modifier
            .fillMaxSize()
            .clip(shape)
            .background(canvas.glassStrong)
            .border(1.dp, canvas.line, shape),
        contentAlignment = Alignment.Center,
    ) {
        Text(
            text,
            style = MaterialTheme.typography.labelMedium,
            color = canvas.textDim,
        )
    }
}

/** dock 外形：胶囊=18dp 圆角（0.32.0 P5.5 玻璃 dock）、方角=小圆角 6dp。 */
private fun taskbarShape(shape: String) =
    if (shape == ButtonShape.RECT) RoundedCornerShape(6.dp) else RoundedCornerShape(18.dp)

/** 固定未运行项虚线边框（色值由画布色板传入：深色白 30% / 浅色黑 30%）。 */
private fun Modifier.pinnedDashedBorder(color: Color): Modifier = drawBehind {
    val stroke = 1.4.dp.toPx()
    val corner = CornerRadius(8.dp.toPx(), 8.dp.toPx())
    val path = Path().apply {
        addRoundRect(
            RoundRect(
                left = stroke,
                top = stroke,
                right = size.width - stroke,
                bottom = size.height - stroke,
                cornerRadius = corner,
            )
        )
    }
    drawPath(
        path = path,
        color = color,
        style = Stroke(
            width = stroke,
            pathEffect = PathEffect.dashPathEffect(floatArrayOf(6.dp.toPx(), 4.dp.toPx())),
        ),
    )
}

private val HORIZONTAL_PADDING = 10.dp
private val VERTICAL_PADDING = 7.dp

/** 格子列间隙（0.32.0 P5.6 对齐参考稿 7px；网格行列同值）。 */
private val GRID_GAP = 7.dp

/** 单格内容纵向额外高度：上下 padding 3dp×2 + 指示条 3dp + 指示条上间隙 2dp（纯固定项同值）。 */
private val CELL_EXTRA = 5.dp

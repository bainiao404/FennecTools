package com.simpletouch.feature.workspace

import androidx.compose.foundation.Image
import androidx.compose.foundation.ExperimentalFoundationApi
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
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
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
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import com.simpletouch.protocol.ProtocolConsts

/** 任务栏图标格子 testTag 前缀（androidTest 定位，完整 tag=前缀+快照下标）。 */
const val TASKBAR_ITEM_TAG_PREFIX = "workspace_taskbar_item_"

/** 任务栏关闭确认弹层 testTag（androidTest 定位）。 */
const val TASKBAR_CLOSE_CONFIRM_TAG = "workspace_taskbar_close_confirm"

/**
 * 任务栏画布组件（0.24.0）：镜像 PC 系统任务栏为图标 dock——内容为 [TaskbarPort] 推送的
 * TaskbarSync 全量快照，组件自身零配置（每方案至多一个，dedupKey 哨兵）。
 *
 * - 运行态：图标格子自适应（28–56dp 钳制，超可视宽度横向滚动）；**仿真任务栏单击**=
 *   ACTIVATE（未在前台→激活/还原、已在前台→PC 端最小化），固定未运行项=LAUNCH；
 *   **长按=关闭确认弹层**（0.24.0 用户决策：先弹确认再发 CLOSE，仅窗口项）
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

    Box(modifier = Modifier.canvasNode(widget, canvasW, canvasH, editing, enabled, onSelect, onDrag)) {
        when {
            editing -> TaskbarEditPlaceholder(widget.shape, selected)
            !enabled -> TaskbarHint("PC 不支持")
            !supported -> TaskbarHint("未连接")
            items.isEmpty() -> TaskbarHint("任务栏为空")
            else -> TaskbarDock(
                items = items,
                shape = widget.shape,
                resolveIcon = resolveIcon,
                onAction = onAction,
                onCloseRequest = { closeTarget = it },
            )
        }
    }

    closeTarget?.let { target ->
        AlertDialog(
            onDismissRequest = { closeTarget = null },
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

/** 运行态图标 dock：格子自适应宽度（28–56dp），超可视宽度横向滚动。 */
@Composable
private fun TaskbarDock(
    items: List<TaskbarItem>,
    shape: String,
    resolveIcon: (String) -> ImageBitmap?,
    onAction: (Long, Int) -> Unit,
    onCloseRequest: (TaskbarItem) -> Unit,
) {
    BoxWithConstraints(
        modifier = Modifier
            .fillMaxSize()
            .clip(taskbarShape(shape))
            .background(MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.5f)),
    ) {
        val inner = maxWidth - HORIZONTAL_PADDING * 2
        val cell = (if (items.isEmpty()) CELL_MAX else inner / items.size)
            .coerceIn(CELL_MIN, CELL_MAX)
            .coerceAtMost(maxHeight - VERTICAL_PADDING * 2)
        Row(
            modifier = Modifier
                .fillMaxSize()
                .horizontalScroll(rememberScrollState())
                .padding(horizontal = HORIZONTAL_PADDING, vertical = VERTICAL_PADDING),
            horizontalArrangement = Arrangement.spacedBy(4.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            items.forEachIndexed { index, item ->
                TaskbarItemCell(
                    item = item,
                    index = index,
                    cell = cell,
                    resolveIcon = resolveIcon,
                    onAction = onAction,
                    onCloseRequest = onCloseRequest,
                )
            }
        }
    }
}

/** 单个图标格子：点按=ACTIVATE/LAUNCH、长按=请求关闭确认（仅窗口项）。 */
@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun TaskbarItemCell(
    item: TaskbarItem,
    index: Int,
    cell: Dp,
    resolveIcon: (String) -> ImageBitmap?,
    onAction: (Long, Int) -> Unit,
    onCloseRequest: (TaskbarItem) -> Unit,
) {
    val isWindow = item.state != ProtocolConsts.Taskbar.ItemState.PINNED_NOT_RUNNING
    val iconArea = cell - 6.dp
    val icon = resolveIcon(item.iconId)
    Column(
        modifier = Modifier
            .width(cell)
            .testTag(TASKBAR_ITEM_TAG_PREFIX + index)
            .combinedClickable(
                onClick = {
                    onAction(
                        item.id,
                        if (isWindow) ProtocolConsts.Taskbar.Action.ACTIVATE else ProtocolConsts.Taskbar.Action.LAUNCH,
                    )
                },
                onLongClick = if (isWindow) {
                    { onCloseRequest(item) }
                } else {
                    null
                },
            )
            .padding(vertical = 3.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        Box(
            modifier = Modifier.size(iconArea),
            contentAlignment = Alignment.Center,
        ) {
            val bitmap = icon
            if (bitmap != null) {
                Image(
                    bitmap = bitmap,
                    contentDescription = item.title,
                    contentScale = ContentScale.Fit,
                    modifier = Modifier
                        .fillMaxSize()
                        .alpha(if (item.state == ProtocolConsts.Taskbar.ItemState.MINIMIZED) 0.5f else 1f),
                )
            } else {
                // 占位：圆底+标题首字（app 层 REQ 到货后重组替换）
                Box(
                    modifier = Modifier
                        .fillMaxSize()
                        .clip(CircleShape)
                        .background(MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.8f)),
                    contentAlignment = Alignment.Center,
                ) {
                    Text(
                        item.title.trim().take(1).ifEmpty { "?" },
                        style = MaterialTheme.typography.labelMedium,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                        maxLines = 1,
                    )
                }
            }
        }
        // 任务栏指示条：前台=实色、后台=淡色、最小化=更淡；固定未运行项无指示条
        if (isWindow) {
            val indicatorColor = when (item.state) {
                ProtocolConsts.Taskbar.ItemState.FOREGROUND -> MaterialTheme.colorScheme.primary
                ProtocolConsts.Taskbar.ItemState.MINIMIZED -> MaterialTheme.colorScheme.primary.copy(alpha = 0.25f)
                else -> MaterialTheme.colorScheme.primary.copy(alpha = 0.55f)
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

/** 编辑态占位（纯边框+标签，不读实时数据——0.20.x 触摸板编辑态先例）。 */
@Composable
private fun TaskbarEditPlaceholder(shape: String, selected: Boolean) {
    Box(
        modifier = Modifier
            .fillMaxSize()
            .border(
                width = 2.dp,
                color = if (selected) {
                    MaterialTheme.colorScheme.primary
                } else {
                    MaterialTheme.colorScheme.outline.copy(alpha = 0.5f)
                },
                shape = taskbarShape(shape),
            ),
        contentAlignment = Alignment.Center,
    ) {
        Text(
            "任务栏",
            style = MaterialTheme.typography.labelMedium,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
        )
    }
}

/** 空态/不支持提示（居中灰字）。 */
@Composable
private fun TaskbarHint(text: String) {
    Box(
        modifier = Modifier
            .fillMaxSize()
            .clip(taskbarShape(ButtonShape.PILL))
            .background(MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.5f)),
        contentAlignment = Alignment.Center,
    ) {
        Text(
            text,
            style = MaterialTheme.typography.labelMedium,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
        )
    }
}

/** dock 外形：胶囊=圆角 16dp、方角=小圆角 6dp（与 buttonChrome 语义对齐）。 */
private fun taskbarShape(shape: String) =
    if (shape == ButtonShape.RECT) RoundedCornerShape(6.dp) else RoundedCornerShape(16.dp)

private val HORIZONTAL_PADDING = 6.dp
private val VERTICAL_PADDING = 4.dp

/** 图标格子宽度钳制（小于下限转横向滚动，大于上限不再放大）。 */
private val CELL_MIN = 28.dp
private val CELL_MAX = 56.dp

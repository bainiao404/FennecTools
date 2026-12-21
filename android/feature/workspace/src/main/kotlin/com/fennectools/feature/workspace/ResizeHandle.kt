package com.fennectools.feature.workspace

import com.fennectools.core.workspace.*

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import com.fennectools.core.designsystem.LocalCanvasColors
import kotlin.math.roundToInt

/** 缩放手柄 testTag（androidTest 定位）。 */
const val RESIZE_HANDLE_TAG = "workspace_resize_handle"

/** 手柄触摸目标（≥48dp 可点区）。 */
private val HANDLE_SIZE_DP = 48.dp

/** 手柄视觉圆点直径（居中于触摸目标内；参考稿 16px）。 */
private val DOT_SIZE_DP = 16.dp

/**
 * 画布缩放手柄（0.19.0）：编辑态选中对象矩形右下角的拖拽手柄，直接操纵宽高——
 * 替代 0.10.1 的宽/高滑杆行（王者式直接操纵）。手柄为组件之上的独立覆盖层，
 * pointerInput 消费拖动事件（组件 detectDragGestures/combinedClickable 的 unconsumed
 * 语义天然不重复响应，经验 #33 同源）；[onResize] 收画布比例增量（左上角锚定与
 * WIDGET/触摸板上下限钳制由 [SchemeOps.resizeWidget] 统一保证）。
 * 手柄中心=矩形右下角点，越出画布边时收回画布内（防劫持工具栏触摸）。
 *
 * ⚠ [onResize] 经 rememberUpdatedState 读取最新值：pointerInput 协程跨重组存活、
 * key（画布尺寸）不随选中切换变化——若直接捕获闭包，切换选中后协程仍持首次组合的
 * 旧 lambda（内含旧选中 id），手柄视觉跟过去了、拖拽却改旧组件（0.19.1 真机实测 bug）。
 */
@Composable
internal fun ResizeHandleOverlay(
    rect: LayoutRect,
    canvasW: Float,
    canvasH: Float,
    onResize: (dxF: Float, dyF: Float) -> Unit,
) {
    val density = LocalDensity.current
    val canvas = LocalCanvasColors.current
    val handlePx = with(density) { HANDLE_SIZE_DP.toPx() }
    // 参考稿手柄中心落在右下角外 3px（right/bottom:-11px + 16px 圆）
    val outwardPx = with(density) { 3.dp.toPx() }
    val centerX = ((rect.x + rect.w) * canvasW - handlePx / 2f + outwardPx)
        .coerceIn(0f, (canvasW - handlePx).coerceAtLeast(0f))
    val centerY = ((rect.y + rect.h) * canvasH - handlePx / 2f + outwardPx)
        .coerceIn(0f, (canvasH - handlePx).coerceAtLeast(0f))
    var dragging by remember { mutableStateOf(false) }
    val latestOnResize by rememberUpdatedState(onResize)
    Box(
        modifier = Modifier
            .offset { IntOffset(centerX.roundToInt(), centerY.roundToInt()) }
            .size(HANDLE_SIZE_DP)
            .testTag(RESIZE_HANDLE_TAG)
            .pointerInput(canvasW, canvasH) {
                detectDragGestures(
                    onDragStart = { dragging = true },
                    onDrag = { change, amount ->
                        change.consume()
                        latestOnResize(amount.x / canvasW, amount.y / canvasH)
                    },
                    onDragEnd = { dragging = false },
                    onDragCancel = { dragging = false },
                )
            },
        contentAlignment = Alignment.Center,
    ) {
        // 视觉圆点（0.32.0 P5.5；0.34.0 深浅画布通用）：白底 + Accent 2.5dp 边 + 轻阴影，
        // 与选中描边同一强调色系（参考稿手柄样式）
        Box(
            modifier = Modifier
                .size(DOT_SIZE_DP)
                .shadow(elevation = 4.dp, shape = CircleShape, clip = false)
                .clip(CircleShape)
                .background(if (dragging) Color.White else Color.White.copy(alpha = 0.92f))
                .border(2.5.dp, canvas.accent, CircleShape),
        )
    }
}

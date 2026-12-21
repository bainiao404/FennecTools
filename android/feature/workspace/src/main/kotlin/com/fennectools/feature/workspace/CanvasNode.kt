package com.fennectools.feature.workspace

import com.fennectools.core.workspace.*

import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.TwoWayConverter
import androidx.compose.animation.core.tween
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.size
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.snapshotFlow
import androidx.compose.ui.Modifier
import androidx.compose.ui.composed
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.flow.distinctUntilChanged
import kotlinx.coroutines.flow.filter
import kotlin.math.roundToInt

/**
 * 画布节点通用包装（0.18.0）：比例坐标定位 + 尺寸换算 + testTag + 编辑态选中/拖动 +
 * 点按语义——收敛 WorkspaceButton 与三个手势 Widget 各自逐字重复的包装层（×4，
 * 约 25 行/处），组件文件只保留手势核心与视觉差异。
 *
 * - 定位/尺寸：[CanvasWidget.rect] 比例坐标 × 画布像素（offset lambda 延迟换算不卡重组）
 * - 编辑态：点按=选中、拖动=onDraftChange（consume 防触摸板指针手势误触发——经验 #33）
 * - 运行态：[onClick] 非空时点按触发（点按语义组件）；[onLongClick] 非空时长按触发
 *   （0.35.0：剪贴板组件「另一操作」；编辑态恒不触发长按）。null=无点按语义（手势组件由
 *   各自 awaitEachGesture 手势层消费 down，requireUnconsumed=true）
 */
@OptIn(ExperimentalFoundationApi::class)
internal fun Modifier.canvasNode(
    widget: CanvasWidget,
    canvasW: Float,
    canvasH: Float,
    editing: Boolean,
    enabled: Boolean,
    onSelect: () -> Unit,
    onDrag: (Offset) -> Unit,
    onClick: (() -> Unit)? = null,
    onLongClick: (() -> Unit)? = null,
    /** false=运行态不挂外层点按（0.36.0 文件夹 inline：由表头/行自行处理，避免抢子级点击）。 */
    clickable: Boolean = true,
): Modifier = composed {
    val density = LocalDensity.current
    this
        .offset { IntOffset((widget.rect.x * canvasW).roundToInt(), (widget.rect.y * canvasH).roundToInt()) }
        .size(
            with(density) { (widget.rect.w * canvasW).toDp() },
            with(density) { (widget.rect.h * canvasH).toDp() },
        )
        .testTag(widgetTag(widget))
        .then(
            if (clickable) {
                Modifier.combinedClickable(
                    enabled = editing || enabled,
                    onClick = { if (editing) onSelect() else onClick?.invoke() },
                    onLongClick = if (!editing) onLongClick else null,
                )
            } else {
                Modifier
            }
        )
        .pointerInput(editing, widget.id) {
            if (!editing) return@pointerInput
            detectDragGestures(
                onDragStart = { onSelect() },
                onDrag = { change, amount ->
                    change.consume()
                    onDrag(amount)
                },
            )
        }
}

/** 松手回弹时长（ms）：旋钮指针/滚轮刻度带/摇杆跟随点共用节奏。 */
internal const val SNAP_BACK_MS = 140

/**
 * 手势组件通用松手回弹动画（0.18.0 收敛 ×3 Animatable 样板）：[gestureActive] 由
 * true→false 时从 [current] 收敛到 [rest]（短促阻尼感）。current/rest 经
 * rememberUpdatedState 捕获最新值——动画启动时刻读取，勿在手势循环内重复快照。
 */
@Composable
internal fun <T, V : androidx.compose.animation.core.AnimationVector> rememberSnapBack(
    key: Any?,
    gestureActive: Boolean,
    current: () -> T,
    rest: () -> T,
    converter: TwoWayConverter<T, V>,
): Animatable<T, V> {
    val activeState = rememberUpdatedState(gestureActive)
    val currentState = rememberUpdatedState(current)
    val restState = rememberUpdatedState(rest)
    val anim = remember(key) { Animatable(rest(), converter) }
    LaunchedEffect(key) {
        snapshotFlow { activeState.value }
            .distinctUntilChanged()
            .filter { active -> !active }
            .collect {
                anim.snapTo(currentState.value())
                anim.animateTo(restState.value(), tween(durationMillis = SNAP_BACK_MS))
            }
    }
    return anim
}

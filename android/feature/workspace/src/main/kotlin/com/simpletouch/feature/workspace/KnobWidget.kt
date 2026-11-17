package com.simpletouch.feature.workspace

import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.tween
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.size
import androidx.compose.material3.MaterialTheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshotFlow
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.rotate
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.flow.distinctUntilChanged
import kotlinx.coroutines.flow.filter
import kotlin.math.PI
import kotlin.math.atan2
import kotlin.math.roundToInt
import kotlin.math.sqrt

/**
 * 旋钮画布组件（0.12.0）：绕组件中心旋转，按方向触发绑定按键——灵敏度=每转过
 * [KnobConfig.stepDegrees] 触发一次，**手抬起丢弃段内累积**（手势局部状态天然重置）。
 *
 * - 运行态：自定义 awaitEachGesture 旋转识别（纯角度累积，不用 drag 检测），逐 move 消费
 *   （叠放在触摸板上时防指针手势误触发——同画布按钮，任务继承.md #33）；起始点过近中心
 *   （半径 < 组件短边 15%）只更新参考角不累积，防 atan2 抖动；只跟踪起始 pointerId
 * - 视觉：圆盘=外环+内圆+指针线，指针随手连续转动，**松手回弹到已完成整格数×步距**
 *   （卡顿阻尼感）；渲染角=当前静止刻度角，手势角以手势起点=上一次静止刻度连续累计
 * - 编辑态：点按选中+拖动（同 WorkspaceButton），无旋转手势；形状恒为圆形（宽/高滑杆
 *   只影响尺寸），禁用态（无可用方向绑定）灰显
 */
@OptIn(ExperimentalFoundationApi::class)
@Composable
internal fun KnobWidget(
    widget: ButtonWidget,
    canvasW: Float,
    canvasH: Float,
    editing: Boolean,
    selected: Boolean,
    enabled: Boolean,
    onSelect: () -> Unit,
    onDrag: (Offset) -> Unit,
    onRotate: (triggers: Int) -> Unit,
) {
    val knob = widget.knob ?: return
    val density = LocalDensity.current

    // 视觉角（度）：手势期间=起始刻度+连续累计；静止=已完成整格数×步距（松手回弹目标）
    var visualAngle by remember(widget.id) { mutableFloatStateOf(0f) }
    // 已完成整格数（带符号，跨手势保留=指针停在上一刻度；仅驱动视觉，触发以手势内 triggers 为准）
    var restSteps by remember(widget.id) { mutableIntStateOf(0) }
    var gestureActive by remember(widget.id) { mutableStateOf(false) }

    // 松手回弹动画：从抬手时的视觉角收敛到最近整刻度（短促阻尼感）
    val angleAnim = remember(widget.id) { Animatable(0f) }
    LaunchedEffect(widget.id, knob.stepDegrees) {
        snapshotFlow { gestureActive }
            .distinctUntilChanged()
            .filter { active -> !active }
            .collect {
                angleAnim.snapTo(visualAngle)
                angleAnim.animateTo((restSteps * knob.stepDegrees).toFloat(), tween(durationMillis = 140))
            }
    }
    val displayAngle = if (gestureActive) visualAngle else angleAnim.value

    val active = editing || enabled
    val bodyColor = if (active) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.surfaceVariant
    val pointerColor = if (active) MaterialTheme.colorScheme.onPrimary else MaterialTheme.colorScheme.onSurfaceVariant
    val ringColor = if (active) {
        MaterialTheme.colorScheme.primary.copy(alpha = 0.45f)
    } else {
        MaterialTheme.colorScheme.outline.copy(alpha = 0.35f)
    }
    val selectionColor = MaterialTheme.colorScheme.tertiary

    Box(
        modifier = Modifier
            .offset { IntOffset((widget.x * canvasW).roundToInt(), (widget.y * canvasH).roundToInt()) }
            .size(
                with(density) { (widget.w * canvasW).toDp() },
                with(density) { (widget.h * canvasH).toDp() },
            )
            .testTag(buttonTag(ButtonKind.KNOB, widget.refId))
            // 运行态无点按语义（旋转手势层消费 down）；编辑态点按=选中
            .combinedClickable(
                enabled = editing || enabled,
                onClick = { if (editing) onSelect() },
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
            .pointerInput(editing, enabled, widget.id, knob) {
                if (editing || !enabled) return@pointerInput
                awaitEachGesture {
                    val down = awaitFirstDown(requireUnconsumed = true)
                    down.consume()
                    gestureActive = true
                    val center = Offset(size.width / 2f, size.height / 2f)
                    val minRadius = minOf(size.width, size.height) * MIN_RADIUS_FRACTION
                    val stepRad = degreesToRadians(knob.stepDegrees.toFloat())
                    val pointerId = down.id
                    // 参考角从 down 事件就位（半径有效时）：首个 move 事件的角差不丢失
                    val ddx = down.position.x - center.x
                    val ddy = down.position.y - center.y
                    var lastAngle =
                        if (sqrt(ddx * ddx + ddy * ddy) >= minRadius) atan2(ddy, ddx) else Float.NaN
                    var acc = 0f
                    // 指针从当前静止刻度起步（视觉连续），段内弧度从 0 重计（抬手重置语义）
                    visualAngle = restSteps * knob.stepDegrees.toFloat()
                    try {
                        while (true) {
                            val event = awaitPointerEvent()
                            val change = event.changes.firstOrNull { it.id == pointerId }
                            if (change == null || !change.pressed) {
                                change?.consume()
                                break
                            }
                            val dx = change.position.x - center.x
                            val dy = change.position.y - center.y
                            val radius = sqrt(dx * dx + dy * dy)
                            if (radius >= minRadius) {
                                val angle = atan2(dy, dx)
                                if (!lastAngle.isNaN()) {
                                    val delta = wrapAngleDelta(angle - lastAngle)
                                    val result = knobStep(acc, delta, stepRad)
                                    acc = result.acc
                                    if (result.triggers != 0) {
                                        restSteps += result.triggers
                                        onRotate(result.triggers)
                                    }
                                    visualAngle += delta * 180f / PI.toFloat()
                                }
                                lastAngle = angle
                            }
                            change.consume()
                        }
                    } finally {
                        gestureActive = false
                    }
                }
            }
            .drawBehind {
                val outerRadius = minOf(size.width, size.height) / 2f
                val cx = size.width / 2f
                val cy = size.height / 2f
                val ringWidth = outerRadius * RING_WIDTH_FRACTION
                val bodyRadius = outerRadius - ringWidth * 1.6f
                // 外环（轨道）
                drawCircle(
                    color = ringColor,
                    radius = outerRadius - ringWidth / 2f,
                    style = Stroke(width = ringWidth),
                )
                // 内圆（旋钮体）
                drawCircle(color = bodyColor, radius = bodyRadius)
                // 指针（随手转/静止停在刻度；正角=顺时针，与屏幕坐标 atan2 累积方向一致）
                rotate(displayAngle) {
                    drawLine(
                        color = pointerColor,
                        start = Offset(cx, cy - bodyRadius * POINTER_INNER_FRACTION),
                        end = Offset(cx, cy - bodyRadius * POINTER_OUTER_FRACTION),
                        strokeWidth = ringWidth,
                        cap = StrokeCap.Round,
                    )
                }
                if (selected) {
                    drawCircle(
                        color = selectionColor,
                        radius = outerRadius,
                        style = Stroke(width = 2.dp.toPx()),
                    )
                }
            },
    )
}

/** 起始触点半径低于组件短边该比例时只更新参考角不累积（防中心 atan2 抖动）。 */
private const val MIN_RADIUS_FRACTION = 0.15f

/** 外环宽度占外接半径比例。 */
private const val RING_WIDTH_FRACTION = 0.09f

/** 指针起止位置（相对旋钮体半径）。 */
private const val POINTER_INNER_FRACTION = 0.30f
private const val POINTER_OUTER_FRACTION = 0.85f

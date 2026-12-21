package com.fennectools.feature.workspace

import com.fennectools.core.workspace.*

import androidx.compose.animation.core.VectorConverter
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.PathEffect
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.rotate
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.unit.dp
import com.fennectools.core.designsystem.LocalCanvasColors
import kotlin.math.PI
import kotlin.math.atan2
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
    widget: Knob,
    canvasW: Float,
    canvasH: Float,
    editing: Boolean,
    selected: Boolean,
    enabled: Boolean,
    onSelect: () -> Unit,
    onDrag: (Offset) -> Unit,
    onRotate: (triggers: Int) -> Unit,
) {
    val knob = widget.config

    // 视觉角（度）：手势期间=起始刻度+连续累计；静止=已完成整格数×步距（松手回弹目标）
    var visualAngle by remember(widget.id) { mutableFloatStateOf(0f) }
    // 已完成整格数（带符号，跨手势保留=指针停在上一刻度；仅驱动视觉，触发以手势内 triggers 为准）
    var restSteps by remember(widget.id) { mutableIntStateOf(0) }
    var gestureActive by remember(widget.id) { mutableStateOf(false) }

    // 松手回弹动画：从抬手时的视觉角收敛到最近整刻度（短促阻尼感；通用样板见 CanvasNode）
    val angleAnim = rememberSnapBack(
        key = widget.id,
        gestureActive = gestureActive,
        current = { visualAngle },
        rest = { (restSteps * knob.stepDegrees).toFloat() },
        converter = Float.VectorConverter,
    )
    val displayAngle = if (gestureActive) visualAngle else angleAnim.value

    // 0.32.0 P5.5 深色玻璃化；0.34.0 随画布色板：深色=金属渐变+白刻度环 / 浅色=银盘+黑刻度环
    val canvas = LocalCanvasColors.current
    val active = editing || enabled
    val bodyBrush = if (active) {
        Brush.linearGradient(listOf(canvas.knob.metalHi, canvas.knob.metalLo))
    } else {
        Brush.linearGradient(
            listOf(canvas.knob.disabledTop, canvas.knob.disabledBottom)
        )
    }
    val pointerColor = if (active) canvas.accent else canvas.textDim
    val ringColor = if (active) canvas.knob.ring else canvas.knob.ringDim
    val centerDotColor = if (active) canvas.knob.centerDot else canvas.knob.centerDotDim

    Box(
        modifier = Modifier
            // 包装层（定位/尺寸/testTag/编辑态选中与拖动）收敛进 canvasNode；
            // 运行态无点按语义（旋转手势层消费 down）
            .canvasNode(
                widget = widget,
                canvasW = canvasW,
                canvasH = canvasH,
                editing = editing,
                enabled = enabled,
                onSelect = onSelect,
                onDrag = onDrag,
            )
            // 选中态（0.32.0 P5.6 对齐参考稿）：外扩虚线圆角框（inset 3dp）
            .then(
                if (selected) {
                    Modifier.canvasSelectionFrame(
                        shape = RoundedCornerShape(percent = 25),
                        inset = 3.dp,
                    )
                } else {
                    Modifier
                }
            )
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
                drawKnobFace(
                    displayAngle = displayAngle,
                    bodyBrush = bodyBrush,
                    pointerColor = pointerColor,
                    ringColor = ringColor,
                    centerDotColor = centerDotColor,
                    bodyEdge = canvas.knob.bodyEdge,
                    innerRing = canvas.knob.innerRing,
                )
            },
    )
}

/**
 * 旋钮面绘制（0.19.0 抽取供 picker 预览同源复用；0.34.0 色值由画布色板注入）：
 * 虚线刻度环 + 金属/银白渐变盘 + 1dp 外描边 + 内环 + Accent 指针 + 中心点。
 * 选中框由 [canvasSelectionFrame] 外绘。
 */
internal fun DrawScope.drawKnobFace(
    displayAngle: Float,
    bodyBrush: Brush,
    pointerColor: Color,
    ringColor: Color,
    centerDotColor: Color,
    bodyEdge: Color,
    innerRing: Color,
) {
    val outerRadius = minOf(size.width, size.height) / 2f
    val cx = size.width / 2f
    val cy = size.height / 2f
    val tickWidth = outerRadius * TICK_RING_WIDTH_FRACTION
    val bodyRadius = outerRadius * BODY_RADIUS_FRACTION
    // 刻度环（虚线，内缩于外接圆；dash 长度按参考稿 120 viewbox 比例换算）
    drawCircle(
        color = ringColor,
        radius = outerRadius * TICK_RING_RADIUS_FRACTION,
        style = Stroke(
            width = tickWidth,
            pathEffect = PathEffect.dashPathEffect(
                floatArrayOf(
                    outerRadius * TICK_DASH_ON_FRACTION,
                    outerRadius * TICK_DASH_OFF_FRACTION,
                )
            ),
        ),
    )
    // 金属盘 + 1dp 外描边 + 内环（参考稿层次）
    drawCircle(brush = bodyBrush, radius = bodyRadius)
    drawCircle(
        color = bodyEdge,
        radius = bodyRadius,
        style = Stroke(width = 1.dp.toPx()),
    )
    drawCircle(
        color = innerRing,
        radius = outerRadius * BODY_INNER_RING_FRACTION,
        style = Stroke(width = 1.dp.toPx()),
    )
    // 指针（短线段，随手转/静止停在刻度）
    rotate(displayAngle) {
        drawLine(
            color = pointerColor,
            start = Offset(cx, cy - outerRadius * POINTER_START_FRACTION),
            end = Offset(cx, cy - outerRadius * POINTER_END_FRACTION),
            strokeWidth = outerRadius * POINTER_WIDTH_FRACTION,
            cap = StrokeCap.Round,
        )
    }
    // 中心白点（参考稿 r5/60）
    drawCircle(
        color = centerDotColor,
        radius = outerRadius * CENTER_DOT_FRACTION,
        center = Offset(cx, cy),
    )
}

/** 起始触点半径低于组件短边该比例时只更新参考角不累积（防中心 atan2 抖动）。 */
private const val MIN_RADIUS_FRACTION = 0.15f

/** 虚线刻度环：半径 / 线宽 / dash 实线与间隔（均相对外接半径）。 */
private const val TICK_RING_RADIUS_FRACTION = 0.867f
private const val TICK_RING_WIDTH_FRACTION = 0.117f
private const val TICK_DASH_ON_FRACTION = 0.0267f
private const val TICK_DASH_OFF_FRACTION = 0.0867f

/** 金属盘半径与内环半径（相对外接半径）。 */
private const val BODY_RADIUS_FRACTION = 0.70f
private const val BODY_INNER_RING_FRACTION = 0.60f

/** 指针起止半径（相对外接半径，从中心向上）与线宽比例。 */
private const val POINTER_START_FRACTION = 0.567f
private const val POINTER_END_FRACTION = 0.333f
private const val POINTER_WIDTH_FRACTION = 0.067f

/** 中心白点半径（相对外接半径）。 */
private const val CENTER_DOT_FRACTION = 0.083f

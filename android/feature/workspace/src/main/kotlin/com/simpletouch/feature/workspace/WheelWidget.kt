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
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.geometry.RoundRect
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.clipPath
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.flow.distinctUntilChanged
import kotlinx.coroutines.flow.filter
import kotlin.math.abs
import kotlin.math.floor
import kotlin.math.min
import kotlin.math.roundToInt

/**
 * 滚轮画布组件（0.13.0）：沿组件轴向拖动，每滑过 [WheelConfig.stepDp] 触发一次方向绑定按键
 * （纵向上/下、横/向左/右，轴向取负号=朝起点方向为正），**手抬起丢弃段内累积**（同旋钮）。
 *
 * - 运行态：自定义 awaitEachGesture 轴向拖动识别，只取轴向分量（纵向=dy、横向=dx），
 *   逐 move 消费（叠放在触摸板上时防指针手势误触发——同画布按钮，任务继承.md #33）；
 *   只跟踪起始 pointerId；参考轴坐标从 down 事件就位，首个 move 位移不丢失（经验 #39）
 * - 视觉（0.13.1 改版）：胶囊圆角条带=**仿真刻度标线带**（每触发格一根主刻度、半格密齿小刻度，
 *   近中心刻度加长，随格距衰减透明度；中央高亮指示线标记当前位置），刻度带随手拖动平移，
 *   **松手回弹对齐最近刻度**（同旋钮 140ms 阻尼）；触发与刻度同一把尺（分格数学复用 [knobStep]，
 *   px 单位）
 * - 编辑态：点按选中+拖动（同 WorkspaceButton），无滚动手势；形状恒为胶囊条带（宽/高滑杆
 *   只影响尺寸），禁用态（无可用方向绑定）灰显
 */
@OptIn(ExperimentalFoundationApi::class)
@Composable
internal fun WheelWidget(
    widget: ButtonWidget,
    canvasW: Float,
    canvasH: Float,
    editing: Boolean,
    selected: Boolean,
    enabled: Boolean,
    onSelect: () -> Unit,
    onDrag: (Offset) -> Unit,
    onWheel: (triggers: Int) -> Unit,
) {
    val wheel = widget.wheel ?: return
    val density = LocalDensity.current

    // 刻度带视觉位置（单位=格）：手势期间=起始刻度+连续累计；静止=已完成整格数（松手回弹目标）
    var visualSteps by remember(widget.id) { mutableFloatStateOf(0f) }
    // 已完成整格数（带符号，跨手势保留=刻度带停在上一刻度；仅驱动视觉，触发以手势内 triggers 为准）
    var restSteps by remember(widget.id) { mutableIntStateOf(0) }
    var gestureActive by remember(widget.id) { mutableStateOf(false) }

    // 松手回弹动画：从抬手时的刻度带位置收敛到最近整刻度（短促阻尼感）
    val stepsAnim = remember(widget.id) { Animatable(0f) }
    LaunchedEffect(widget.id, wheel) {
        snapshotFlow { gestureActive }
            .distinctUntilChanged()
            .filter { active -> !active }
            .collect {
                stepsAnim.snapTo(visualSteps)
                stepsAnim.animateTo(restSteps.toFloat(), tween(durationMillis = 140))
            }
    }
    val displaySteps = if (gestureActive) visualSteps else stepsAnim.value

    val active = editing || enabled
    val bodyColor = if (active) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.surfaceVariant
    val tickColor = if (active) MaterialTheme.colorScheme.onPrimary else MaterialTheme.colorScheme.onSurfaceVariant
    val centerColor = if (active) {
        MaterialTheme.colorScheme.tertiary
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
            .testTag(buttonTag(ButtonKind.WHEEL, widget.refId))
            // 运行态无点按语义（滚动手势层消费 down）；编辑态点按=选中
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
            .pointerInput(editing, enabled, widget.id, wheel) {
                if (editing || !enabled) return@pointerInput
                awaitEachGesture {
                    val down = awaitFirstDown(requireUnconsumed = true)
                    down.consume()
                    gestureActive = true
                    val vertical = wheel.orientation == WheelOrientation.VERTICAL
                    val stepPx = with(density) { wheel.stepDp.dp.toPx() }
                    val pointerId = down.id
                    // 参考轴坐标从 down 事件就位：首个 move 事件的位移不丢失
                    var lastAxis = if (vertical) down.position.y else down.position.x
                    var acc = 0f // 段内累积（px，带符号：正=正方向[纵向上/横左]），抬手即丢弃
                    // 刻度带从当前静止刻度起步（视觉连续），段内距离从 0 重计（抬手重置语义）
                    visualSteps = restSteps.toFloat()
                    try {
                        while (true) {
                            val event = awaitPointerEvent()
                            val change = event.changes.firstOrNull { it.id == pointerId }
                            if (change == null || !change.pressed) {
                                change?.consume()
                                break
                            }
                            val axis = if (vertical) change.position.y else change.position.x
                            val deltaPx = -(axis - lastAxis)
                            lastAxis = axis
                            if (deltaPx != 0f) {
                                val result = knobStep(acc, deltaPx, stepPx)
                                acc = result.acc
                                if (result.triggers != 0) {
                                    restSteps += result.triggers
                                    onWheel(result.triggers)
                                }
                                visualSteps += deltaPx / stepPx
                            }
                            change.consume()
                        }
                    } finally {
                        gestureActive = false
                    }
                }
            }
            .drawBehind {
                // 胶囊条带背景（形状恒定：滚轮视觉自带胶囊圆角，编辑态不提供形状切换）
                val corner = minOf(size.width, size.height) / 2f
                val radius = CornerRadius(corner, corner)
                drawRoundRect(color = bodyColor, cornerRadius = radius)
                val tapePath = Path().apply {
                    addRoundRect(RoundRect(rect = Rect(0f, 0f, size.width, size.height), cornerRadius = radius))
                }
                clipPath(tapePath) {
                    val vertical = wheel.orientation == WheelOrientation.VERTICAL
                    val axisLen = if (vertical) size.height else size.width
                    val crossLen = if (vertical) size.width else size.height
                    val stepPx = wheel.stepDp.dp.toPx()
                    val halfSteps = axisLen / 2f / stepPx + 1f
                    val start = floor(displaySteps - halfSteps).toInt()
                    val end = (displaySteps + halfSteps).toInt()
                    val crossMid = crossLen / 2f
                    val axisMid = axisLen / 2f
                    val majorWidth = TICK_MAJOR_WIDTH_DP.dp.toPx()
                    val minorWidth = TICK_MINOR_WIDTH_DP.dp.toPx()

                    // 刻度线垂直于轴向：纵向=水平线、横向=垂直线；正方向（纵上/横左）刻度靠中心前侧
                    fun tick(stepPos: Float, lengthFraction: Float, fade: Float, width: Float) {
                        if (fade <= 0.02f) return
                        val axisPos = axisMid - (stepPos - displaySteps) * stepPx
                        val half = crossLen * lengthFraction / 2f
                        val color = tickColor.copy(alpha = tickColor.alpha * fade)
                        if (vertical) {
                            drawLine(
                                color,
                                Offset(crossMid - half, axisPos),
                                Offset(crossMid + half, axisPos),
                                strokeWidth = width,
                                cap = StrokeCap.Round,
                            )
                        } else {
                            drawLine(
                                color,
                                Offset(axisPos, crossMid - half),
                                Offset(axisPos, crossMid + half),
                                strokeWidth = width,
                                cap = StrokeCap.Round,
                            )
                        }
                    }

                    // 仿真刻度带：主刻度=每触发格一根（近中心加长），半格密齿小刻度
                    for (n in start..end) {
                        val distance = abs(n - displaySteps)
                        val fade = (1f - distance / TICK_FADE_RANGE).coerceIn(0f, 1f)
                        val proximity = 1f - min(distance, 1f)
                        tick(
                            n.toFloat(),
                            TICK_MAJOR_FRACTION + TICK_PROXIMITY_BOOST * proximity,
                            fade,
                            majorWidth,
                        )
                        tick(
                            n + 0.5f,
                            TICK_MINOR_FRACTION,
                            fade * TICK_MINOR_FADE_FACTOR,
                            minorWidth,
                        )
                    }

                    // 中央指示线（当前位置参考线，同参考图的中心小标）
                    val halfCross = crossLen * CENTER_LINE_FRACTION / 2f
                    if (vertical) {
                        drawLine(
                            centerColor,
                            Offset(crossMid - halfCross, axisMid),
                            Offset(crossMid + halfCross, axisMid),
                            strokeWidth = majorWidth,
                            cap = StrokeCap.Round,
                        )
                    } else {
                        drawLine(
                            centerColor,
                            Offset(axisMid, crossMid - halfCross),
                            Offset(axisMid, crossMid + halfCross),
                            strokeWidth = majorWidth,
                            cap = StrokeCap.Round,
                        )
                    }
                }
                if (selected) {
                    drawRoundRect(
                        color = selectionColor,
                        cornerRadius = radius,
                        style = Stroke(width = 2.dp.toPx()),
                    )
                }
            },
    )
}

/** 主刻度长度占条带厚度比例（近中心再按 [TICK_PROXIMITY_BOOST] 加长）。 */
private const val TICK_MAJOR_FRACTION = 0.42f

/** 主刻度近中心的加长量（占条带厚度比例）。 */
private const val TICK_PROXIMITY_BOOST = 0.18f

/** 半格密齿小刻度长度占条带厚度比例。 */
private const val TICK_MINOR_FRACTION = 0.20f

/** 小刻度透明度相对主刻度衰减曲线的折减系数。 */
private const val TICK_MINOR_FADE_FACTOR = 0.55f

/** 主刻度线宽（dp）。 */
private const val TICK_MAJOR_WIDTH_DP = 2

/** 小刻度线宽（dp）。 */
private const val TICK_MINOR_WIDTH_DP = 1

/** 刻度透明度随格距衰减范围（格）。 */
private const val TICK_FADE_RANGE = 3f

/** 中央指示线长度占条带厚度比例。 */
private const val CENTER_LINE_FRACTION = 0.6f

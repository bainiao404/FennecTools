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
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.geometry.RoundRect
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.clipPath
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.unit.dp
import com.fennectools.core.designsystem.LocalCanvasColors
import kotlin.math.abs
import kotlin.math.floor
import kotlin.math.min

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
    widget: Wheel,
    canvasW: Float,
    canvasH: Float,
    editing: Boolean,
    selected: Boolean,
    enabled: Boolean,
    onSelect: () -> Unit,
    onDrag: (Offset) -> Unit,
    onWheel: (triggers: Int) -> Unit,
) {
    val wheel = widget.config
    val density = LocalDensity.current

    // 刻度带视觉位置（单位=格）：手势期间=起始刻度+连续累计；静止=已完成整格数（松手回弹目标）
    var visualSteps by remember(widget.id) { mutableFloatStateOf(0f) }
    // 已完成整格数（带符号，跨手势保留=刻度带停在上一刻度；仅驱动视觉，触发以手势内 triggers 为准）
    var restSteps by remember(widget.id) { mutableIntStateOf(0) }
    var gestureActive by remember(widget.id) { mutableStateOf(false) }

    // 松手回弹动画：从抬手时的刻度带位置收敛到最近整刻度（短促阻尼感；通用样板见 CanvasNode）
    val stepsAnim = rememberSnapBack(
        key = widget.id,
        gestureActive = gestureActive,
        current = { visualSteps },
        rest = { restSteps.toFloat() },
        converter = Float.VectorConverter,
    )
    val displaySteps = if (gestureActive) visualSteps else stepsAnim.value

    // 0.32.0 P5.5 深色玻璃化；0.34.0 随画布色板：深色=深色圆柱光照 / 浅色=银白圆柱
    val canvas = LocalCanvasColors.current
    val active = editing || enabled
    val bodyBrush = if (active) {
        val colors = listOf(canvas.wheel.bodyHi, canvas.wheel.bodyMid, canvas.wheel.bodyLo)
        if (wheel.orientation == WheelOrientation.VERTICAL) {
            Brush.horizontalGradient(colors)
        } else {
            Brush.verticalGradient(colors)
        }
    } else {
        Brush.verticalGradient(
            listOf(canvas.wheel.disabledTop, canvas.wheel.disabledBottom)
        )
    }
    val tickColor = if (active) canvas.wheel.tick else canvas.wheel.tickDim
    val centerColor = if (active) canvas.accent else canvas.textDim
    val borderColor = if (selected) canvas.accent else canvas.wheel.border

    Box(
        modifier = Modifier
            // 包装层（定位/尺寸/testTag/编辑态选中与拖动）收敛进 canvasNode；
            // 运行态无点按语义（滚动手势层消费 down）
            .canvasNode(
                widget = widget,
                canvasW = canvasW,
                canvasH = canvasH,
                editing = editing,
                enabled = enabled,
                onSelect = onSelect,
                onDrag = onDrag,
            )
            // 参考稿滚轮投影：深色 4dp / 浅色 2dp（浅底黑影不压过组件）
            .shadow(
                elevation = if (canvas.dark) 4.dp else 2.dp,
                shape = RoundedCornerShape(percent = 50),
                clip = false,
            )
            // 选中态：外扩 6dp 虚线胶囊框（WheelWidget 自身无 clip，不裁外框）
            .then(
                if (selected) {
                    Modifier.canvasSelectionFrame(
                        shape = RoundedCornerShape(percent = 50),
                        inset = 6.dp,
                    )
                } else {
                    Modifier
                }
            )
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
                drawWheelFace(
                    orientation = wheel.orientation,
                    stepDp = wheel.stepDp,
                    displaySteps = displaySteps,
                    bodyBrush = bodyBrush,
                    tickColor = tickColor,
                    centerColor = centerColor,
                    borderColor = borderColor,
                    edgeTopColor = canvas.wheel.edgeTop,
                    edgeBottomColor = canvas.wheel.edgeBottom,
                )
            },
    )
}

/**
 * 滚轮面绘制（0.19.0 抽取供 picker 预览同源复用；0.32.0 P5.6 对齐参考稿）：
 * 胶囊条带底（圆柱光照渐变 + 顶/底 1dp 内阴影 + 1dp 边框）+仿真刻度带（主刻度每格+
 * 半格密齿+近中心加长+随格距衰减）+ Accent 中央读数线（带微光晕）。选中框由
 * [canvasSelectionFrame] 外绘。
 * [displaySteps]=刻度带当前位置（单位=格，带符号）。
 */
internal fun DrawScope.drawWheelFace(
    orientation: String,
    stepDp: Int,
    displaySteps: Float,
    bodyBrush: Brush,
    tickColor: Color,
    centerColor: Color,
    borderColor: Color,
    edgeTopColor: Color,
    edgeBottomColor: Color,
) {
    // 胶囊条带背景（形状恒定：滚轮视觉自带胶囊圆角，编辑态不提供形状切换）
    val corner = minOf(size.width, size.height) / 2f
    val radius = CornerRadius(corner, corner)
    drawRoundRect(brush = bodyBrush, cornerRadius = radius)
    val vertical = orientation == WheelOrientation.VERTICAL
    // 参考稿 inset 阴影：顶部 1px 内阴影 / 底部 1px 受光（色值随深浅色板反转）
    val inset = 1.dp.toPx()
    val edgeWidth = 1.dp.toPx()
    drawLine(
        edgeTopColor,
        Offset(corner, inset),
        Offset(size.width - corner, inset),
        strokeWidth = edgeWidth,
    )
    drawLine(
        edgeBottomColor,
        Offset(corner, size.height - inset),
        Offset(size.width - corner, size.height - inset),
        strokeWidth = edgeWidth,
    )
    val tapePath = Path().apply {
        addRoundRect(RoundRect(rect = Rect(0f, 0f, size.width, size.height), cornerRadius = radius))
    }
    clipPath(tapePath) {
        val axisLen = if (vertical) size.height else size.width
        val crossLen = if (vertical) size.width else size.height
        val stepPx = stepDp.dp.toPx()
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

        // 中央读数线（参考稿：强调色刻度 + 轻微外发光；先画宽而淡的光晕再画主线）
        val halfCross = crossLen * CENTER_LINE_FRACTION / 2f
        val centerWidth = CENTER_LINE_WIDTH_DP.dp.toPx()
        val glowWidth = centerWidth * 2.0f
        val glowColor = centerColor.copy(alpha = centerColor.alpha * 0.28f)
        val glowHalf = crossLen * CENTER_LINE_FRACTION * 0.56f
        if (vertical) {
            drawLine(
                glowColor,
                Offset(crossMid - glowHalf, axisMid),
                Offset(crossMid + glowHalf, axisMid),
                strokeWidth = glowWidth,
                cap = StrokeCap.Round,
            )
            drawLine(
                centerColor,
                Offset(crossMid - halfCross, axisMid),
                Offset(crossMid + halfCross, axisMid),
                strokeWidth = centerWidth,
                cap = StrokeCap.Round,
            )
        } else {
            drawLine(
                glowColor,
                Offset(axisMid, crossMid - glowHalf),
                Offset(axisMid, crossMid + glowHalf),
                strokeWidth = glowWidth,
                cap = StrokeCap.Round,
            )
            drawLine(
                centerColor,
                Offset(axisMid, crossMid - halfCross),
                Offset(axisMid, crossMid + halfCross),
                strokeWidth = centerWidth,
                cap = StrokeCap.Round,
            )
        }
    }
    // 外描边：参考稿 1px 白 10%（选中时由调用方传 Accent）
    drawRoundRect(
        color = borderColor,
        cornerRadius = radius,
        style = Stroke(width = 1.dp.toPx()),
    )
}

/** 主刻度长度占条带厚度比例（近中心再按 [TICK_PROXIMITY_BOOST] 加长；参考稿 62%–82%）。 */
private const val TICK_MAJOR_FRACTION = 0.62f

/** 主刻度近中心的加长量（占条带厚度比例）。 */
private const val TICK_PROXIMITY_BOOST = 0.20f

/** 半格密齿小刻度长度占条带厚度比例。 */
private const val TICK_MINOR_FRACTION = 0.30f

/** 小刻度透明度相对主刻度衰减曲线的折减系数。 */
private const val TICK_MINOR_FADE_FACTOR = 0.55f

/** 主刻度线宽（dp）。 */
private const val TICK_MAJOR_WIDTH_DP = 2

/** 小刻度线宽（dp）。 */
private const val TICK_MINOR_WIDTH_DP = 1

/** 刻度透明度随格距衰减范围（格）。 */
private const val TICK_FADE_RANGE = 3f

/** 中央指示线长度占条带厚度比例（参考稿读数刻度 ≈82%）。 */
private const val CENTER_LINE_FRACTION = 0.82f

/** 中央指示线宽（dp；0.32.0 P5.5 强调色读数线略粗）。 */
private const val CENTER_LINE_WIDTH_DP = 2.4f

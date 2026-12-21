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
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.rotate
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.unit.dp
import com.fennectools.core.designsystem.LocalCanvasColors
import kotlin.math.sqrt

/**
 * 方向摇杆画布组件（0.14.0）：从中心推向 8 方位触发绑定按键——**按住式**语义，
 * 推住方向=绑定键按下（KEY 0x20 down/up）、回中/松手=抬起（真 WASD 手感）。
 *
 * - 运行态：自定义 awaitEachGesture 拖向识别（不用 drag 检测，语义=「按住位置」而非
 *   「位移增量」）；只跟踪起始 pointerId、逐 move 消费（叠放触摸板防指针手势误触发——
 *   任务继承.md #33）；**finally（含手势取消）恒回中**，保证任何退出路径不卡键/卡轴
 * - 按键模式（0.14.0）：down 事件即按 down 坐标判定方位（参考就位——同旋钮经验 #39），
 *   方位判定带死区/扇区双滞回（[joystickZone]）；推住=绑定键按下（KEY 0x20 / GAMEPAD_BTN
 *   0x25 同路径）、回中/松手=抬起
 * - 轴模式（0.23.0）：down/move 逐事件经 [joystickAxis] 死区重映射发送 GAMEPAD_AXIS
 *   状态帧（通道层 16ms 合并限频），finally 恒发 (0,0) 回中
 * - 视觉：深色圆盘+外环+四向三角箭头（激活方向高亮，斜向点亮相邻两个）+中心圆钮
 *   （按键模式中心键按住时点亮；轴模式中心槽不生效恒不亮）+手指跟随点（钳制在环内
 *   显示推进方向，松手 140ms 回中）
 * - 编辑态：点按选中+拖动（同 WorkspaceButton/旋钮），无摇杆手势；禁用态灰显
 *
 * 触发回调 [onHeldKeys] 传当前应按住的绑定集（按键模式；差分与跨组件计数由
 * [JoystickHoldTracker] 在 WorkspaceScreen 侧统一处理）；[onGamepadAxis] 传轴值
 * （轴模式，Pair(x, y) s16 域）。
 */
@OptIn(ExperimentalFoundationApi::class)
@Composable
internal fun JoystickWidget(
    widget: Joystick,
    canvasW: Float,
    canvasH: Float,
    editing: Boolean,
    selected: Boolean,
    enabled: Boolean,
    onSelect: () -> Unit,
    onDrag: (Offset) -> Unit,
    onHeldKeys: (Set<HeldBinding>) -> Unit,
    onGamepadAxis: (Int, Int) -> Unit,
) {
    val joystick = widget.config

    // 手势内手指相对中心的偏移（跟随点显示推进方向；松手由动画收敛回中心）
    var fingerOffset by remember(widget.id) { mutableStateOf(Offset.Zero) }
    var gestureActive by remember(widget.id) { mutableStateOf(false) }
    // 当前判定方位（驱动箭头/中心高亮；静止恒为 CENTER）
    var activeZone by remember(widget.id) { mutableStateOf(JoystickZone.CENTER) }

    // 松手回中动画：跟随点从抬手位置收敛到中心（短促阻尼感，同旋钮回弹节奏；通用样板见 CanvasNode）
    val dotAnim = rememberSnapBack(
        key = widget.id,
        gestureActive = gestureActive,
        current = { fingerOffset },
        rest = { Offset.Zero },
        converter = Offset.VectorConverter,
    )
    val displayDot = if (gestureActive) fingerOffset else dotAnim.value

    val active = editing || enabled
    val axisMode = joystick.output == JoystickOutput.GAMEPAD_AXIS
    // 调色板在组合作用域读取（drawBehind 非 Composable 上下文，不可直接调 MaterialTheme）
    // 0.32.0 P5.6 深色玻璃/金属盘；0.34.0 随画布色板：深色=白 12% 环+白 60% 箭头+深 hub /
    // 浅色=黑 12% 环+黑 60% 箭头+银白 hub；灰显=各自低对比值
    val canvas = LocalCanvasColors.current
    val j = canvas.joystick
    val palette = JoystickPalette(
        disc = if (active) j.disc else j.discDim,
        ring = if (active) j.ring else j.ringDim,
        arrowIdle = if (active) j.arrow else j.arrowDim,
        arrowLit = canvas.accent,
        hubHi = if (active) j.hubHi else j.hubHiDim,
        hubLo = if (active) j.hubLo else j.hubLoDim,
        hubEdge = if (active) j.hubEdge else j.hubEdgeDim,
        hubHighlightIdle = j.hubHighlight,
        hubHighlightLit = canvas.accent.copy(alpha = 0.9f),
        dot = canvas.accent.copy(alpha = 0.9f),
    )

    Box(
        modifier = Modifier
            // 包装层（定位/尺寸/testTag/编辑态选中与拖动）收敛进 canvasNode；
            // 运行态无点按语义（摇杆手势层消费 down）
            .canvasNode(
                widget = widget,
                canvasW = canvasW,
                canvasH = canvasH,
                editing = editing,
                enabled = enabled,
                onSelect = onSelect,
                onDrag = onDrag,
            )
            // 选中态：外扩 3dp 虚线圆角框（参考稿 rect rx30/130）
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
            .pointerInput(editing, enabled, widget.id, joystick) {
                if (editing || !enabled) return@pointerInput
                awaitEachGesture {
                    val down = awaitFirstDown(requireUnconsumed = true)
                    down.consume()
                    gestureActive = true
                    val center = Offset(size.width / 2f, size.height / 2f)
                    val maxRadius = minOf(size.width, size.height) / 2f
                    val deadZoneRadius = maxRadius * joystick.deadZonePercent / 100f
                    val pointerId = down.id
                    fingerOffset = down.position - center
                    if (axisMode) {
                        // 轴模式（0.23.0）：down 即按 down 坐标发轴值（死区连续重映射，
                        // 死区内天然 (0,0)），逐 move 更新；通道层 16ms 合并限频
                        joystickAxis(fingerOffset.x, fingerOffset.y, maxRadius, deadZoneRadius)
                            .let { (ax, ay) -> onGamepadAxis(ax, ay) }
                        try {
                            while (true) {
                                val event = awaitPointerEvent()
                                val change = event.changes.firstOrNull { it.id == pointerId }
                                if (change == null || !change.pressed) {
                                    change?.consume()
                                    break
                                }
                                fingerOffset = change.position - center
                                joystickAxis(fingerOffset.x, fingerOffset.y, maxRadius, deadZoneRadius)
                                    .let { (ax, ay) -> onGamepadAxis(ax, ay) }
                                change.consume()
                            }
                        } finally {
                            // 手势结束/取消（含组合销毁、编辑切换）：恒回中 (0,0) 防卡轴
                            gestureActive = false
                            onGamepadAxis(0, 0)
                        }
                    } else {
                        // 按键模式（0.14.0）：down 即按 down 坐标判定方位（参考就位：按压中直接推入也算有效方位）
                        var zone = joystickZone(
                            JoystickZone.CENTER,
                            down.position.x - center.x,
                            down.position.y - center.y,
                            deadZoneRadius,
                        )
                        activeZone = zone
                        onHeldKeys(holdBindingsFor(zone, joystick).toSet())
                        try {
                            while (true) {
                                val event = awaitPointerEvent()
                                val change = event.changes.firstOrNull { it.id == pointerId }
                                if (change == null || !change.pressed) {
                                    change?.consume()
                                    break
                                }
                                fingerOffset = change.position - center
                                val newZone = joystickZone(
                                    zone,
                                    fingerOffset.x,
                                    fingerOffset.y,
                                    deadZoneRadius,
                                )
                                if (newZone != zone) {
                                    zone = newZone
                                    activeZone = newZone
                                    onHeldKeys(holdBindingsFor(zone, joystick).toSet())
                                }
                                change.consume()
                            }
                        } finally {
                            // 手势结束/取消（含组合销毁、编辑切换）：回中并抬起全部按住键
                            gestureActive = false
                            activeZone = JoystickZone.CENTER
                            onHeldKeys(emptySet())
                        }
                    }
                }
            }
            .drawBehind {
                drawJoystickFace(
                    palette = palette,
                    // 轴模式下中心槽不生效：hub 高光恒不亮
                    centerBinding = if (axisMode) null else joystick.center,
                    zone = activeZone,
                    gestureActive = gestureActive,
                    displayDot = displayDot,
                )
            },
    )
}

// ---------- 视觉（对照设计图：深色圆盘+外环+四向箭头+中心圆钮+跟随点） ----------

/** 摇杆绘制调色板（组合作用域读取，传入 DrawScope 使用；0.19.0 起 picker 预览同源复用）。 */
internal data class JoystickPalette(
    val disc: Color,
    val ring: Color,
    val arrowIdle: Color,
    val arrowLit: Color,
    val hubHi: Color,
    val hubLo: Color,
    val hubEdge: Color,
    val hubHighlightIdle: Color,
    val hubHighlightLit: Color,
    val dot: Color,
)

internal fun DrawScope.drawJoystickFace(
    palette: JoystickPalette,
    centerBinding: HeldBinding?,
    zone: JoystickZone,
    gestureActive: Boolean,
    displayDot: Offset,
) {
    val outerRadius = minOf(size.width, size.height) / 2f
    val center = Offset(size.width / 2f, size.height / 2f)
    val edgeWidth = 1.dp.toPx()

    // 盘体 + 1.4dp 白 12% 外圈（参考稿：深玻璃盘 + 细边，区分画布底）
    val ringWidth = 1.4.dp.toPx()
    drawCircle(color = palette.disc, radius = outerRadius - ringWidth / 2f, center = center)
    drawCircle(
        color = palette.ring,
        radius = outerRadius - ringWidth / 2f,
        center = center,
        style = Stroke(width = ringWidth),
    )
    // 四向三角箭头：0°=N 顶点朝上，顺时针每 90° 依次为 E/S/W；激活方向点亮
    val arrowsActive = listOf(
        zone in UP_ZONES,
        zone in RIGHT_ZONES,
        zone in DOWN_ZONES,
        zone in LEFT_ZONES,
    )
    arrowsActive.forEachIndexed { index, isLit ->
        rotate(degrees = index * 90f, pivot = center) {
            drawArrow(
                cx = center.x,
                cy = center.y,
                outerRadius = outerRadius,
                color = if (isLit) palette.arrowLit else palette.arrowIdle,
            )
        }
    }
    // 中心圆钮（参考稿 r24/60=40%）：渐变 + 白 16% 边 + 偏移高光（中心键按住时 Accent）
    val hubRadius = outerRadius * HUB_RADIUS_FRACTION
    drawCircle(
        brush = Brush.linearGradient(
            colors = listOf(palette.hubHi, palette.hubLo),
            start = Offset(center.x, center.y - hubRadius),
            end = Offset(center.x, center.y + hubRadius),
        ),
        radius = hubRadius,
        center = center,
    )
    drawCircle(
        color = palette.hubEdge,
        radius = hubRadius,
        center = center,
        style = Stroke(width = edgeWidth),
    )
    val centerHeld = gestureActive && zone == JoystickZone.CENTER && centerBinding != null
    val highlightOffset = outerRadius * HUB_HIGHLIGHT_OFFSET_FRACTION
    drawCircle(
        color = if (centerHeld) palette.hubHighlightLit else palette.hubHighlightIdle,
        radius = outerRadius * HUB_HIGHLIGHT_RADIUS_FRACTION,
        center = Offset(center.x + highlightOffset, center.y - highlightOffset),
    )
    // 手指跟随点（钳制在环内显示推进方向；回中动画收敛后不绘制）
    if (displayDot != Offset.Zero) {
        val magnitude = sqrt(displayDot.x * displayDot.x + displayDot.y * displayDot.y)
        val maxOffset = outerRadius * DOT_MAX_FRACTION
        val clamped = if (magnitude > maxOffset) displayDot * (maxOffset / magnitude) else displayDot
        drawCircle(
            color = palette.dot,
            radius = outerRadius * DOT_RADIUS_FRACTION,
            center = center + clamped,
        )
    }
}

/** 单个箭头（在已旋转的画布坐标里画顶点朝上的三角；描边+填充=参考稿圆头轮廓）。 */
private fun DrawScope.drawArrow(cx: Float, cy: Float, outerRadius: Float, color: Color) {
    val tipR = outerRadius * ARROW_TIP_FRACTION
    val baseR = outerRadius * ARROW_BASE_FRACTION
    val halfW = outerRadius * ARROW_HALF_WIDTH_FRACTION
    val path = Path().apply {
        moveTo(cx, cy - tipR)
        lineTo(cx - halfW, cy - baseR)
        lineTo(cx + halfW, cy - baseR)
        close()
    }
    drawPath(
        path = path,
        color = color,
        style = Stroke(
            width = outerRadius * ARROW_STROKE_FRACTION,
            cap = StrokeCap.Round,
            join = StrokeJoin.Round,
        ),
    )
    drawPath(path, color)
}

private val UP_ZONES = setOf(JoystickZone.N, JoystickZone.NE, JoystickZone.NW)
private val DOWN_ZONES = setOf(JoystickZone.S, JoystickZone.SE, JoystickZone.SW)
private val LEFT_ZONES = setOf(JoystickZone.W, JoystickZone.NW, JoystickZone.SW)
private val RIGHT_ZONES = setOf(JoystickZone.E, JoystickZone.NE, JoystickZone.SE)

/** 箭头顶点/底边半径、半宽与描边宽度（相对外接半径；参考稿 53/44/6.5px per 60）。 */
private const val ARROW_TIP_FRACTION = 0.883f
private const val ARROW_BASE_FRACTION = 0.733f
private const val ARROW_HALF_WIDTH_FRACTION = 0.108f
private const val ARROW_STROKE_FRACTION = 0.057f

/** 中心圆钮半径（相对外接半径）。 */
private const val HUB_RADIUS_FRACTION = 0.40f

/** 中心钮偏移高光：偏移量与半径（参考稿 (72,58) r7 per 60）。 */
private const val HUB_HIGHLIGHT_OFFSET_FRACTION = 0.117f
private const val HUB_HIGHLIGHT_RADIUS_FRACTION = 0.117f

/** 手指跟随点：最大偏移与点半径（相对外接半径）。 */
private const val DOT_MAX_FRACTION = 0.72f
private const val DOT_RADIUS_FRACTION = 0.10f

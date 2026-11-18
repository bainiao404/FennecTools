package com.simpletouch.feature.workspace

import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.VectorConverter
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
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshotFlow
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.rotate
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.flow.distinctUntilChanged
import kotlinx.coroutines.flow.filter
import kotlin.math.roundToInt
import kotlin.math.sqrt

/**
 * 方向摇杆画布组件（0.14.0）：从中心推向 8 方位触发绑定按键——**按住式**语义，
 * 推住方向=绑定键按下（KEY 0x20 down/up）、回中/松手=抬起（真 WASD 手感）。
 *
 * - 运行态：自定义 awaitEachGesture 拖向识别（不用 drag 检测，语义=「按住位置」而非
 *   「位移增量」），down 事件即按 down 坐标判定方位（参考就位——同旋钮经验 #39）；
 *   方位判定带死区/扇区双滞回（[joystickZone]）；只跟踪起始 pointerId、逐 move 消费
 *   （叠放触摸板防指针手势误触发——任务继承.md #33）；**finally（含手势取消）回中
 *   释放全部按住键**，保证任何退出路径不卡键
 * - 视觉：深色圆盘+外环+四向三角箭头（激活方向高亮，斜向点亮相邻两个）+中心圆钮
 *   （中心键按住时点亮）+手指跟随点（钳制在环内显示推进方向，松手 140ms 回中）
 * - 编辑态：点按选中+拖动（同 WorkspaceButton/旋钮），无摇杆手势；禁用态灰显
 *
 * 触发回调 [onHeldKeys] 传当前应按住的 usage 集（差分与跨组件计数由
 * [JoystickHoldTracker] 在 WorkspaceScreen 侧统一处理）。
 */
@OptIn(ExperimentalFoundationApi::class)
@Composable
internal fun JoystickWidget(
    widget: ButtonWidget,
    canvasW: Float,
    canvasH: Float,
    editing: Boolean,
    selected: Boolean,
    enabled: Boolean,
    onSelect: () -> Unit,
    onDrag: (Offset) -> Unit,
    onHeldKeys: (Set<Int>) -> Unit,
) {
    val joystick = widget.joystick ?: return
    val density = LocalDensity.current

    // 手势内手指相对中心的偏移（跟随点显示推进方向；松手由动画收敛回中心）
    var fingerOffset by remember(widget.id) { mutableStateOf(Offset.Zero) }
    var gestureActive by remember(widget.id) { mutableStateOf(false) }
    // 当前判定方位（驱动箭头/中心高亮；静止恒为 CENTER）
    var activeZone by remember(widget.id) { mutableStateOf(JoystickZone.CENTER) }

    // 松手回中动画：跟随点从抬手位置收敛到中心（短促阻尼感，同旋钮回弹节奏）
    val dotAnim = remember(widget.id) { Animatable(Offset.Zero, Offset.VectorConverter) }
    LaunchedEffect(widget.id) {
        snapshotFlow { gestureActive }
            .distinctUntilChanged()
            .filter { isActive -> !isActive }
            .collect {
                dotAnim.snapTo(fingerOffset)
                dotAnim.animateTo(Offset.Zero, tween(durationMillis = 140))
            }
    }
    val displayDot = if (gestureActive) fingerOffset else dotAnim.value

    val active = editing || enabled
    // 调色板在组合作用域读取（drawBehind 非 Composable 上下文，不可直接调 MaterialTheme）
    val scheme = MaterialTheme.colorScheme
    val palette = JoystickPalette(
        disc = scheme.surfaceVariant.copy(alpha = if (active) 0.55f else 0.28f),
        ring = if (active) scheme.primary.copy(alpha = 0.5f) else scheme.outline.copy(alpha = 0.35f),
        arrowIdle = scheme.onSurfaceVariant.copy(alpha = if (active) 0.85f else 0.45f),
        arrowLit = scheme.primary,
        hub = scheme.surfaceVariant.copy(alpha = if (active) 0.9f else 0.5f),
        hubDotIdle = scheme.onSurfaceVariant.copy(alpha = 0.6f),
        hubDotLit = scheme.primary,
        dot = scheme.primary.copy(alpha = 0.9f),
        selection = scheme.tertiary,
    )

    Box(
        modifier = Modifier
            .offset { IntOffset((widget.x * canvasW).roundToInt(), (widget.y * canvasH).roundToInt()) }
            .size(
                with(density) { (widget.w * canvasW).toDp() },
                with(density) { (widget.h * canvasH).toDp() },
            )
            .testTag(buttonTag(ButtonKind.JOYSTICK, widget.refId))
            // 运行态无点按语义（摇杆手势层消费 down）；编辑态点按=选中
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
            .pointerInput(editing, enabled, widget.id, joystick) {
                if (editing || !enabled) return@pointerInput
                awaitEachGesture {
                    val down = awaitFirstDown(requireUnconsumed = true)
                    down.consume()
                    gestureActive = true
                    val center = Offset(size.width / 2f, size.height / 2f)
                    val deadZoneRadius = minOf(size.width, size.height) / 2f *
                        joystick.deadZonePercent / 100f
                    val pointerId = down.id
                    // down 即按 down 坐标判定方位（参考就位：按压中直接推入也算有效方位）
                    var zone = joystickZone(
                        JoystickZone.CENTER,
                        down.position.x - center.x,
                        down.position.y - center.y,
                        deadZoneRadius,
                    )
                    fingerOffset = down.position - center
                    activeZone = zone
                    onHeldKeys(holdKeysFor(zone, joystick).toSet())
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
                                onHeldKeys(holdKeysFor(zone, joystick).toSet())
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
            .drawBehind {
                drawJoystickFace(
                    palette = palette,
                    selected = selected,
                    centerBinding = joystick.center,
                    zone = activeZone,
                    gestureActive = gestureActive,
                    displayDot = displayDot,
                )
            },
    )
}

// ---------- 视觉（对照设计图：深色圆盘+外环+四向箭头+中心圆钮+跟随点） ----------

/** 摇杆绘制调色板（组合作用域读取，传入 DrawScope 使用）。 */
private data class JoystickPalette(
    val disc: Color,
    val ring: Color,
    val arrowIdle: Color,
    val arrowLit: Color,
    val hub: Color,
    val hubDotIdle: Color,
    val hubDotLit: Color,
    val dot: Color,
    val selection: Color,
)

private fun DrawScope.drawJoystickFace(
    palette: JoystickPalette,
    selected: Boolean,
    centerBinding: Int?,
    zone: JoystickZone,
    gestureActive: Boolean,
    displayDot: Offset,
) {
    val outerRadius = minOf(size.width, size.height) / 2f
    val center = Offset(size.width / 2f, size.height / 2f)
    val ringWidth = outerRadius * RING_WIDTH_FRACTION

    // 盘体 + 外环（轨道）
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
    // 中心圆钮 + 内点（中心键按住时点亮）
    val hubRadius = outerRadius * HUB_RADIUS_FRACTION
    drawCircle(color = palette.hub, radius = hubRadius, center = center)
    val centerHeld = gestureActive && zone == JoystickZone.CENTER && centerBinding != null
    drawCircle(
        color = if (centerHeld) palette.hubDotLit else palette.hubDotIdle,
        radius = hubRadius * HUB_DOT_FRACTION,
        center = center,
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
    if (selected) {
        drawCircle(
            color = palette.selection,
            radius = outerRadius,
            center = center,
            style = Stroke(width = 2.dp.toPx()),
        )
    }
}

/** 单个箭头（在已旋转的画布坐标里画顶点朝上的三角）。 */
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
    drawPath(path, color)
}

private val UP_ZONES = setOf(JoystickZone.N, JoystickZone.NE, JoystickZone.NW)
private val DOWN_ZONES = setOf(JoystickZone.S, JoystickZone.SE, JoystickZone.SW)
private val LEFT_ZONES = setOf(JoystickZone.W, JoystickZone.NW, JoystickZone.SW)
private val RIGHT_ZONES = setOf(JoystickZone.E, JoystickZone.NE, JoystickZone.SE)

/** 外环宽度占外接半径比例。 */
private const val RING_WIDTH_FRACTION = 0.07f

/** 箭头顶点/底边半径与半宽（相对外接半径）。 */
private const val ARROW_TIP_FRACTION = 0.86f
private const val ARROW_BASE_FRACTION = 0.60f
private const val ARROW_HALF_WIDTH_FRACTION = 0.13f

/** 中心圆钮半径与其内点半径比例。 */
private const val HUB_RADIUS_FRACTION = 0.20f
private const val HUB_DOT_FRACTION = 0.32f

/** 手指跟随点：最大偏移与点半径（相对外接半径）。 */
private const val DOT_MAX_FRACTION = 0.72f
private const val DOT_RADIUS_FRACTION = 0.10f

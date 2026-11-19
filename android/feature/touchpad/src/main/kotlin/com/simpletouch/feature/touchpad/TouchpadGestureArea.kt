package com.simpletouch.feature.touchpad

import androidx.compose.foundation.background
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.input.pointer.positionChange
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import com.simpletouch.protocol.InputChannel
import com.simpletouch.protocol.InputEvent
import com.simpletouch.protocol.ProtocolConsts
import kotlin.math.abs
import kotlin.math.roundToInt

/**
 * 触摸板手势表面（0.10.0 起为唯一公开入口；原 TouchpadScreen 两区布局退役，布局职责
 * 移交 feature/workspace 工作台画布——本组件仅承载手势识别，不感知布局位置，画布按
 * 方案几何任意放置，testTag 供 androidTest 精准注入）。
 *
 * 视觉（0.20.0 改版，纯静态无状态读取）：拟真笔记本触控板质感——surfaceVariant 底色 +
 * 内凹浮雕（顶部阴影/底部受光渐变）+ 细密点阵纹理 + 内嵌细环 + 中央光标印（[drawTouchpadFace]）；
 * 编辑态（enabled=false）同样渲染静态面。
 *
 * 手势（语义不变）：单指滑动=指针移动；单指点按=左键；单指长按=拖拽锁定（按住左键移动，抬起释放）；
 * 双指点按=右键；双指滑动=滚轮（方向随 [TouchpadConfig.naturalScroll]）；三指点按=中键。
 * 灵敏度/滚动阈值来自 [TouchpadConfig]（设置页可调，JSON 持久化）。
 * 事件统一走 [InputChannel]（特征层零传输依赖）；点按 down/up 间隙由 RfcommChannel 消费侧保证。
 */
@Composable
fun TouchpadGestureArea(
    channel: InputChannel,
    config: TouchpadConfig,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
) {
    // 面调色板（组合作用域读主题色后传入 DrawScope，drawBehind 非 Composable 上下文，
    // 同 workspace JoystickPalette 先例）
    val palette = TouchpadPalette(
        recessTop = Color.Black.copy(alpha = 0.13f),
        recessBottom = Color.White.copy(alpha = 0.34f),
        dot = MaterialTheme.colorScheme.onSurfaceVariant.copy(alpha = 0.15f),
        ring = MaterialTheme.colorScheme.outline.copy(alpha = 0.28f),
        glyph = MaterialTheme.colorScheme.onSurfaceVariant.copy(alpha = 0.14f),
    )
    Box(
        modifier = modifier
            .testTag(TOUCH_AREA_TAG)
            .clip(RoundedCornerShape(FACE_CORNER_DP))
            .background(MaterialTheme.colorScheme.surfaceVariant)
            .drawBehind { drawTouchpadFace(palette) }
            .then(
                if (enabled) {
                    Modifier.pointerInput(channel, config) {
                        awaitEachGesture {
                            gestureLoop(channel, config, viewConfiguration.longPressTimeoutMillis)
                        }
                    }
                } else {
                    Modifier // 编辑态：手势停用（工作台画布的编辑覆盖层接管点选/拖动）
                }
            ),
    )
}

/**
 * 单次手势（第一个手指按下到全部抬起）。channel.send 为非阻塞调用，
 * 可安全运行在 awaitEachGesture 的受限挂起作用域内。
 *
 * 长按拖拽锁定无需定时器：手指静止期间无事件，锁定判定在下一个事件（恢复移动或抬起）到达时进行——
 * 按住 ≥ 长按阈值且累计位移未超 tap slop 即锁定左键，与物理触摸板 press-and-hold 语义一致。
 */
private suspend fun androidx.compose.ui.input.pointer.AwaitPointerEventScope.gestureLoop(
    channel: InputChannel,
    config: TouchpadConfig,
    longPressMs: Long,
) {
    // requireUnconsumed=true：0.10.0 起按钮可与触摸板组件叠放（z 序在上）——叠放按钮点按时
    // 会消费 down，此处不再误触发指针手势；无叠放时行为不变
    var startTime = awaitFirstDown(requireUnconsumed = true).uptimeMillis
    var lastUptime = startTime
    var maxPointers = 1
    var totalMove = 0f
    var scrollAccum = 0f
    var scrolling = false
    var dragLocked = false

    while (true) {
        val event = awaitPointerEvent()
        lastUptime = event.changes.firstOrNull()?.uptimeMillis ?: lastUptime
        val pressed = event.changes.filter { it.pressed }
        val n = pressed.size
        if (n > maxPointers) maxPointers = n
        if (n == 0) break // 全部抬起

        when {
            dragLocked -> {
                // 拖拽锁定中：左键持续按下，仅跟随第一个按压指针移动
                val delta = pressed[0].positionChange()
                sendMove(channel, config, delta.x, delta.y)
            }
            n == 1 && !scrolling && maxPointers == 1 -> {
                val delta = pressed[0].positionChange()
                totalMove += delta.getDistance()
                // 长按拖拽锁定：按住超过长按阈值且几乎未移动 → 按下左键进入拖拽
                if (totalMove < TAP_SLOP_PX && lastUptime - startTime >= longPressMs) {
                    dragLocked = true
                    channel.send(InputEvent.PointerButton(ProtocolConsts.MouseButton.LEFT, down = true))
                }
                sendMove(channel, config, delta.x, delta.y)
            }
            n >= 2 -> {
                // 双指滚动：前两指平均 dy 累积，到阈值发一格（方向由设置决定）
                val dy = (pressed[0].positionChange().y + pressed[1].positionChange().y) / 2f
                totalMove += abs(dy)
                scrollAccum += dy
                val sign = if (config.naturalScroll) -1 else 1
                while (scrollAccum <= -config.scrollThreshold) {
                    channel.send(InputEvent.PointerScroll(0, sign)) // 上滑 → sign 正负号方向（协议正 dy=向上滚）
                    scrollAccum += config.scrollThreshold // 向 0 回收（M4 复盘修复：原 -= 使 accum 负向发散=死循环）
                    scrolling = true
                }
                while (scrollAccum >= config.scrollThreshold) {
                    channel.send(InputEvent.PointerScroll(0, -sign))
                    scrollAccum -= config.scrollThreshold // 向 0 回收（M4 复盘修复：原 += 使 accum 正向发散=死循环）
                    scrolling = true
                }
            }
        }
        pressed.forEach { it.consume() }
    }

    // 全部抬起 → 收尾
    if (dragLocked) {
        // 抬起释放拖拽（左键 up；与 down 间隔为真实按住时长，消费侧不会额外插间隙）
        channel.send(InputEvent.PointerButton(ProtocolConsts.MouseButton.LEFT, down = false))
    } else if (!scrolling && totalMove < TAP_SLOP_PX) {
        val duration = lastUptime - startTime
        when {
            duration < TAP_MAX_MS -> {
                // 点按：单指=左键、双指=右键、三指及以上=中键
                val button = when (maxPointers) {
                    1 -> ProtocolConsts.MouseButton.LEFT
                    2 -> ProtocolConsts.MouseButton.RIGHT
                    else -> ProtocolConsts.MouseButton.MIDDLE
                }
                channel.send(InputEvent.PointerButton(button, down = true))
                channel.send(InputEvent.PointerButton(button, down = false))
            }
            maxPointers == 1 && duration >= longPressMs -> {
                // 长按后原地抬起（全程无移动事件）＝左键单击（press-and-hold 语义）
                channel.send(InputEvent.PointerButton(ProtocolConsts.MouseButton.LEFT, down = true))
                channel.send(InputEvent.PointerButton(ProtocolConsts.MouseButton.LEFT, down = false))
            }
        }
    }
}

private fun sendMove(
    channel: InputChannel,
    config: TouchpadConfig,
    dx: Float,
    dy: Float,
) {
    if (dx != 0f || dy != 0f) {
        channel.send(
            InputEvent.PointerMove(
                (dx * config.sensitivity).roundToInt(),
                (dy * config.sensitivity).roundToInt(),
            )
        )
    }
}

/** 触摸区 testTag（androidTest 经此精准定位注入多指手势）。 */
const val TOUCH_AREA_TAG = "touchpad_touch_area"

/**
 * 触摸板面调色板（0.20.0）：组合作用域读 MaterialTheme 后传入 DrawScope——
 * 亮色主题（App 用无参 MaterialTheme 恒亮色）调优，全部 alpha 叠加保证换主题稳健。
 */
private data class TouchpadPalette(
    val recessTop: Color,    // 顶部内凹阴影
    val recessBottom: Color, // 底部受光高光
    val dot: Color,          // 点阵纹理
    val ring: Color,         // 内嵌细环
    val glyph: Color,        // 中央光标印
)

/**
 * 触摸板面绘制（0.20.0 视觉改版，纯静态无状态读取——仅首次绘制，无逐帧开销）：
 * 拟真笔记本触控板质感，层次自底向上叠在 surfaceVariant 底色之上——
 * ① 内凹浮雕（顶部阴影/底部受光渐变，光从上方来的 recessed 质感）
 * ② 细密点阵纹理
 * ③ 内嵌细环（与外轮廓同心的凹陷边缘）
 * ④ 中央光标印（经典指针箭头）
 */
private fun DrawScope.drawTouchpadFace(p: TouchpadPalette) {
    val corner = FACE_CORNER_DP.toPx()
    // ① 内凹浮雕
    drawRect(
        Brush.verticalGradient(
            0f to p.recessTop,
            0.30f to Color.Transparent,
            0.70f to Color.Transparent,
            1f to p.recessBottom,
        )
    )
    // ② 细密点阵（从一步处起铺留出边缘留白）
    val step = DOT_SPACING_DP.toPx()
    val dotR = DOT_RADIUS_DP.toPx()
    var y = step
    while (y < size.height - dotR) {
        var x = step
        while (x < size.width - dotR) {
            drawCircle(p.dot, dotR, Offset(x, y))
            x += step
        }
        y += step
    }
    // ③ 内嵌细环
    val inset = RING_INSET_DP.toPx()
    drawRoundRect(
        color = p.ring,
        topLeft = Offset(inset, inset),
        size = Size(size.width - inset * 2f, size.height - inset * 2f),
        cornerRadius = CornerRadius(corner - inset),
        style = Stroke(RING_STROKE_DP.toPx()),
    )
    // ④ 中央光标印（经典指针箭头，宽高比≈0.72）
    val glyphH = GLYPH_HEIGHT_DP.toPx()
    val glyphW = glyphH * GLYPH_ASPECT
    val gx = size.width / 2f - glyphW / 2f
    val gy = size.height / 2f - glyphH / 2f
    val glyph = Path().apply {
        moveTo(gx + 0.00f * glyphW, gy + 0.00f * glyphH)  // 尖端
        lineTo(gx + 0.00f * glyphW, gy + 0.76f * glyphH)  // 左缘下垂
        lineTo(gx + 0.17f * glyphW, gy + 0.60f * glyphH)  // 凹口上折
        lineTo(gx + 0.34f * glyphW, gy + 0.95f * glyphH)  // 尾巴左下
        lineTo(gx + 0.45f * glyphW, gy + 0.90f * glyphH)  // 尾巴右下
        lineTo(gx + 0.29f * glyphW, gy + 0.57f * glyphH)  // 凹口内回收
        lineTo(gx + 0.55f * glyphW, gy + 0.57f * glyphH)  // 右侧倒刺
        close()
    }
    drawPath(glyph, p.glyph)
}

/** 触摸板面圆角（clip 与内嵌细环共用，防漂移）。 */
private val FACE_CORNER_DP = 16.dp

/** 点阵纹理：间距/点半径。 */
private val DOT_SPACING_DP = 11.dp
private val DOT_RADIUS_DP = 0.9.dp

/** 内嵌细环：内缩/描边宽。 */
private val RING_INSET_DP = 1.5.dp
private val RING_STROKE_DP = 1.dp

/** 中央光标印：高度（宽=高×比例）。 */
private val GLYPH_HEIGHT_DP = 22.dp
private const val GLYPH_ASPECT = 0.72f

private const val TAP_SLOP_PX = 24f
private const val TAP_MAX_MS = 250

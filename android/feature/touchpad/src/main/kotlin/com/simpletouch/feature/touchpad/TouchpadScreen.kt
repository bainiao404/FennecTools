package com.simpletouch.feature.touchpad

import android.app.Activity
import android.view.WindowManager
import androidx.compose.foundation.background
import androidx.compose.foundation.gestures.awaitEachGesture
import androidx.compose.foundation.gestures.awaitFirstDown
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.input.pointer.positionChange
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import com.simpletouch.protocol.InputChannel
import com.simpletouch.protocol.InputEvent
import com.simpletouch.protocol.ProtocolConsts
import kotlin.math.abs
import kotlin.math.roundToInt

/**
 * 触摸板工作台（四区布局）：
 * - 左上角=连接状态角标（[statusText] 非空时显示，圆点颜色随连接态）
 * - 左侧=功能竖条（[rail] 槽位，app 层注入返回/文本/设置等导航按钮）
 * - 主区=触摸板（横屏时占左半，竖屏时占上部）；右半/下部=快捷按钮区（[quickPanel] 槽位，app 层注入快捷键网格）
 * - 横竖屏自适应（BoxWithConstraints）：横屏按草图左右分区，竖屏上下堆叠
 * - 手势：单指滑动=指针移动；单指点按=左键；单指长按=拖拽锁定（按住左键移动，抬起释放）
 * - 双指点按=右键；双指滑动=滚轮（方向随 [TouchpadConfig.naturalScroll]）；三指点按=中键
 * - 灵敏度/滚动阈值来自 [TouchpadConfig]（设置页可调，JSON 持久化）
 * - 事件统一走 [InputChannel]（特征层零传输依赖）；点按 down/up 间隙由 RfcommChannel 消费侧保证
 * - [onExit] 保留兼容旧签名：退出按钮经 rail 槽位注入，默认布局（无 rail）不渲染任何导航按钮
 */
@Composable
fun TouchpadScreen(
    channel: InputChannel,
    config: TouchpadConfig,
    onExit: () -> Unit,
    statusText: String = "",
    connected: Boolean = false,
    listening: Boolean = false,
    rail: (@Composable ColumnScope.() -> Unit)? = null,
    quickPanel: (@Composable () -> Unit)? = null,
) {
    val view = LocalView.current
    LaunchedEffect(Unit) {
        (view.context as? Activity)?.window?.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
    }
    DisposableEffect(Unit) {
        onDispose {
            (view.context as? Activity)?.window?.clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        }
    }

    BoxWithConstraints(modifier = Modifier.fillMaxSize()) {
        if (maxWidth > maxHeight) {
            LandscapeLayout(
                channel = channel,
                config = config,
                statusText = statusText,
                connected = connected,
                listening = listening,
                rail = rail,
                quickPanel = quickPanel,
            )
        } else {
            PortraitLayout(
                channel = channel,
                config = config,
                statusText = statusText,
                connected = connected,
                listening = listening,
                rail = rail,
                quickPanel = quickPanel,
            )
        }
    }
}

/** 横屏：左半=状态角标+功能竖条+触摸区+手势提示，右半=快捷按钮区。 */
@Composable
private fun LandscapeLayout(
    channel: InputChannel,
    config: TouchpadConfig,
    statusText: String,
    connected: Boolean,
    listening: Boolean,
    rail: (@Composable ColumnScope.() -> Unit)?,
    quickPanel: (@Composable () -> Unit)?,
) {
    Row(
        modifier = Modifier
            .fillMaxSize()
            .padding(12.dp),
        horizontalArrangement = Arrangement.spacedBy(10.dp),
    ) {
        Column(
            modifier = Modifier.weight(1f),
            verticalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                StatusBadge(statusText, connected, listening)
            }
            Row(
                modifier = Modifier.weight(1f),
                horizontalArrangement = Arrangement.spacedBy(8.dp),
            ) {
                RailColumn(rail, modifier = Modifier.fillMaxHeight())
                TouchArea(channel, config, modifier = Modifier.weight(1f).fillMaxHeight())
            }
            Text(
                "单指滑动=移动 · 点按=左键 · 长按=拖拽 · 双指点按=右键 · 双指滑动=滚轮 · 三指点按=中键",
                style = MaterialTheme.typography.bodySmall,
            )
        }
        QuickPanelContainer(quickPanel, modifier = Modifier.weight(1f).fillMaxHeight())
    }
}

/** 竖屏：状态角标在上，触摸区占上部主体，快捷按钮区堆叠在下部。 */
@Composable
private fun PortraitLayout(
    channel: InputChannel,
    config: TouchpadConfig,
    statusText: String,
    connected: Boolean,
    listening: Boolean,
    rail: (@Composable ColumnScope.() -> Unit)?,
    quickPanel: (@Composable () -> Unit)?,
) {
    Column(
        modifier = Modifier
            .fillMaxSize()
            .padding(12.dp),
        verticalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            StatusBadge(statusText, connected, listening)
        }
        Row(
            modifier = Modifier.weight(1.1f),
            horizontalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            RailColumn(rail, modifier = Modifier.fillMaxHeight())
            TouchArea(channel, config, modifier = Modifier.weight(1f).fillMaxHeight())
        }
        Text(
            "单指滑动=移动 · 点按=左键 · 长按=拖拽 · 双指点按=右键 · 双指滑动=滚轮 · 三指点按=中键",
            style = MaterialTheme.typography.bodySmall,
        )
        QuickPanelContainer(quickPanel, modifier = Modifier.weight(0.9f).fillMaxWidth())
    }
}

/** 连接状态角标：pill 形 Surface + 语义色圆点 + 状态文本；statusText 为空时不渲染。 */
@Composable
private fun StatusBadge(statusText: String, connected: Boolean, listening: Boolean) {
    if (statusText.isEmpty()) return
    Surface(
        shape = RoundedCornerShape(50),
        color = MaterialTheme.colorScheme.surfaceVariant,
        tonalElevation = 2.dp,
    ) {
        Row(
            modifier = Modifier.padding(horizontal = 10.dp, vertical = 5.dp),
            horizontalArrangement = Arrangement.spacedBy(6.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Box(
                modifier = Modifier
                    .size(8.dp)
                    .clip(CircleShape)
                    .background(
                        when {
                            connected -> Color(0xFF4CAF50)   // 绿=已连接
                            listening -> Color(0xFFFFB300)   // 琥珀=监听中/断线待重连
                            else -> Color(0xFF9E9E9E)        // 灰=未启动/已停止
                        }
                    ),
            )
            Text(statusText, style = MaterialTheme.typography.bodySmall)
        }
    }
}

/** 功能竖条容器：窄条圆角 Surface，内容（导航按钮）由 app 层经 [rail] 槽位注入。 */
@Composable
private fun RailColumn(rail: (@Composable ColumnScope.() -> Unit)?, modifier: Modifier = Modifier) {
    if (rail == null) return
    Surface(
        modifier = modifier,
        shape = RoundedCornerShape(16.dp),
        color = MaterialTheme.colorScheme.surfaceVariant,
        tonalElevation = 1.dp,
    ) {
        Column(
            modifier = Modifier
                .width(52.dp)
                .fillMaxHeight()
                .padding(vertical = 10.dp),
            horizontalAlignment = Alignment.CenterHorizontally,
            verticalArrangement = Arrangement.spacedBy(8.dp),
            content = rail,
        )
    }
}

/** 快捷按钮区容器：圆角 Surface，内容（快捷键网格）由 app 层经 [quickPanel] 槽位注入。 */
@Composable
private fun QuickPanelContainer(quickPanel: (@Composable () -> Unit)?, modifier: Modifier = Modifier) {
    if (quickPanel == null) return
    Surface(
        modifier = modifier,
        shape = RoundedCornerShape(16.dp),
        color = MaterialTheme.colorScheme.surfaceVariant,
        tonalElevation = 1.dp,
    ) {
        Box(modifier = Modifier.fillMaxSize().padding(12.dp)) {
            quickPanel()
        }
    }
}

/**
 * 触摸区：仅承载手势识别，不感知布局位置（testTag 供 androidTest 精准注入）。
 * channel.send 为非阻塞调用，可安全运行在 awaitEachGesture 的受限挂起作用域内。
 */
@Composable
private fun TouchArea(channel: InputChannel, config: TouchpadConfig, modifier: Modifier = Modifier) {
    Box(
        modifier = modifier
            .testTag(TOUCH_AREA_TAG)
            .clip(RoundedCornerShape(16.dp))
            .background(MaterialTheme.colorScheme.surfaceVariant)
            .pointerInput(channel, config) {
                awaitEachGesture {
                    gestureLoop(channel, config, viewConfiguration.longPressTimeoutMillis)
                }
            },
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
    var startTime = awaitFirstDown(requireUnconsumed = false).uptimeMillis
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

private const val TAP_SLOP_PX = 24f
private const val TAP_MAX_MS = 250

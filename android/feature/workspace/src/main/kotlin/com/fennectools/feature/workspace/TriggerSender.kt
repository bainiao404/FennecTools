package com.fennectools.feature.workspace

import com.fennectools.core.protocol.Capabilities
import com.fennectools.core.protocol.CustomHotkey
import com.fennectools.core.protocol.InputChannel
import com.fennectools.core.protocol.InputEvent

/**
 * 触发发送（0.18.0 统一入口）：绑定解析→逐格连发→反馈回调一条路——
 * 替代旧 sendClick/sendKnobTriggers/sendWheelTriggers 三个近逐字函数（约 19 行×2 重复）。
 * 无状态纯函数集合，InputChannel 注入，JVM 可配合假通道测试。
 */
object TriggerSender {

    /**
     * 触发发送：[binding] 解析为事件序列（自定义键可拆成键盘段 HOTKEY_KEYS + 鼠标段
     * MOUSE_BUTTON/SCROLL，0.45.0），整组连发 [times] 次（点按=1、旋钮/滚轮=带符号格数，
     * 多格按组重复）；发送成功后回调 [onFeedback] 一次（单事件一次粒度——多格连发只播
     * 一声防刷屏，0.15.2 语义）。
     * 绑定 null（手势组件未绑定的方向）/解析失败（预置无效/自定义键已删）=静默零发送
     * 且不回调反馈；调用侧灰显守卫（enabled=false）天然挡住不可用组件。
     */
    fun sendBinding(
        channel: InputChannel,
        binding: HotkeyBinding?,
        times: Int,
        customKeys: List<CustomHotkey>,
        feedback: TriggerFeedback?,
        onFeedback: (TriggerFeedback) -> Unit,
    ) {
        if (times <= 0) return
        val events = binding?.resolveEvents(customKeys).orEmpty()
        if (events.isEmpty()) return
        repeat(times) { events.forEach(channel::send) }
        if (feedback != null && !feedback.isEmpty) onFeedback(feedback)
    }

    /**
     * 摇杆按住键差分发送（0.14.0 语义；0.22.0 承接手柄键）：目标绑定集先经
     * [HeldBinding.isSupported] 过滤（手柄键查 caps.gamepadBtn，单键恒可用）再进
     * [JoystickHoldTracker] 跨组件计数差分，**抬起先于按下**逐键发 KEY(0x20) 或
     * GAMEPAD_BTN(0x25) down/up；目标集未变化时 tracker 返回空差分、零发送。
     */
    fun sendHeld(
        channel: InputChannel,
        tracker: JoystickHoldTracker,
        widgetId: Long,
        targetBindings: Set<HeldBinding>,
        caps: Capabilities,
    ) {
        val target = targetBindings.filter { it.isSupported(caps) }.toSet()
        val (ups, downs) = tracker.update(widgetId, target)
        ups.forEach { channel.send(it.toEvent(down = false)) }
        downs.forEach { channel.send(it.toEvent(down = true)) }
    }

    /**
     * 摇杆轴发送（0.23.0 轴模式）：caps.gamepadAxis 守卫（缺位零发送）→ GAMEPAD_AXIS
     * 状态帧进通道合并槽位（16ms 限频、同值跳过）；状态帧无成对语义，抬手/回中由调用方
     * 发 (0,0)。
     */
    fun sendGamepadAxis(
        channel: InputChannel,
        x: Int,
        y: Int,
        caps: Capabilities,
    ) {
        if (!caps.gamepadAxis) return
        channel.send(
            InputEvent.GamepadAxis(
                x.coerceIn(-32768, 32767),
                y.coerceIn(-32768, 32767),
            ),
        )
    }
}

package com.fennectools.feature.workspace

import com.fennectools.core.protocol.Capabilities
import com.fennectools.core.protocol.CustomHotkey
import com.fennectools.core.protocol.HotkeyStep
import com.fennectools.core.protocol.InputChannel
import com.fennectools.core.protocol.InputEvent
import com.fennectools.core.protocol.ProtocolConsts
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * 触发发送统一入口单测（纯 JVM，0.18.0）：绑定解析→逐格连发→反馈回调一条路——
 * 替代旧 sendClick/sendKnobTriggers/sendWheelTriggers 三个近逐字函数的合并语义
 * （点按=1 次、手势=带符号格数、单事件一次反馈、无效绑定零发送零回调）。
 */
class TriggerSenderTest {

    /** 假通道：记录全部发送事件（InputChannel 非阻塞约定，手势回调可同步调用）。 */
    private class FakeChannel : InputChannel {
        val sent = mutableListOf<InputEvent>()
        override val capabilities = Capabilities(
            textInject = true, clipboard = true, macros = true, consumer = true, customKeys = true,
        )
        override fun send(event: InputEvent) {
            sent += event
        }
    }

    private val keys = listOf(
        CustomHotkey(7L, "静音组合", listOf(HotkeyStep(ProtocolConsts.KeyMods.CTRL, 0x41))),
    )

    // ---------- sendBinding ----------

    @Test
    fun `点按语义 times=1 发送一次并回调反馈`() {
        val channel = FakeChannel()
        val feedbacks = mutableListOf<TriggerFeedback>()
        val feedback = TriggerFeedback(sound = ResourceRef.Builtin("ding"))
        TriggerSender.sendBinding(channel, HotkeyBinding.Preset(ProtocolConsts.HotkeyPreset.VOLUME_UP), 1, keys, feedback, feedbacks::add)
        assertEquals(1, channel.sent.size)
        assertEquals(InputEvent.HotkeyTrigger(ProtocolConsts.HotkeyPreset.VOLUME_UP), channel.sent[0])
        assertEquals(listOf(feedback), feedbacks)
    }

    @Test
    fun `手势语义多格连发一次算清且反馈单事件一次`() {
        val channel = FakeChannel()
        val feedbacks = mutableListOf<TriggerFeedback>()
        TriggerSender.sendBinding(
            channel, HotkeyBinding.Preset(ProtocolConsts.HotkeyPreset.VOLUME_UP), 7, keys,
            TriggerFeedback(sound = ResourceRef.Builtin("ding")), feedbacks::add,
        )
        // 0.15.2 语义：7 格连发=7 次事件、只播一声
        assertEquals(7, channel.sent.size)
        assertEquals(1, feedbacks.size)
    }

    @Test
    fun `零格与负格不发送`() {
        val channel = FakeChannel()
        val feedbacks = mutableListOf<TriggerFeedback>()
        TriggerSender.sendBinding(channel, HotkeyBinding.Preset(1), 0, keys, TriggerFeedback(), feedbacks::add)
        TriggerSender.sendBinding(channel, HotkeyBinding.Preset(1), -3, keys, TriggerFeedback(), feedbacks::add)
        assertTrue(channel.sent.isEmpty())
        assertTrue(feedbacks.isEmpty())
    }

    @Test
    fun `绑定 null 或解析失败零发送零回调`() {
        val channel = FakeChannel()
        val feedbacks = mutableListOf<TriggerFeedback>()
        // 未绑定方向（手势组件 cw=null）
        TriggerSender.sendBinding(channel, null, 1, keys, TriggerFeedback(sound = ResourceRef.Builtin("ding")), feedbacks::add)
        // 无效预置 id / 已删除自定义键
        TriggerSender.sendBinding(channel, HotkeyBinding.Preset(0xFFFF), 1, keys, TriggerFeedback(sound = ResourceRef.Builtin("ding")), feedbacks::add)
        TriggerSender.sendBinding(channel, HotkeyBinding.Custom(999L), 1, keys, TriggerFeedback(sound = ResourceRef.Builtin("ding")), feedbacks::add)
        assertTrue(channel.sent.isEmpty())
        assertTrue(feedbacks.isEmpty())
    }

    @Test
    fun `自定义键解析为键序直传`() {
        val channel = FakeChannel()
        TriggerSender.sendBinding(channel, HotkeyBinding.Custom(7L), 1, keys, null, {})
        assertEquals(InputEvent.HotkeyKeys(keys[0].steps), channel.sent[0])
    }

    // ---------- 自定义键鼠标步骤（0.45.0） ----------

    private val mouseKeys = listOf(
        CustomHotkey(8L, "鼠标宏", listOf(HotkeyStep(0, CustomMouseKeys.LEFT))),
    )

    @Test
    fun `自定义鼠标键发送 down-up 对`() {
        val channel = FakeChannel()
        TriggerSender.sendBinding(channel, HotkeyBinding.Custom(8L), 1, mouseKeys, null, {})
        assertEquals(
            listOf(
                InputEvent.PointerButton(ProtocolConsts.MouseButton.LEFT, down = true),
                InputEvent.PointerButton(ProtocolConsts.MouseButton.LEFT, down = false),
            ),
            channel.sent,
        )
    }

    @Test
    fun `自定义鼠标键多格按 down-up 组重复且反馈一次`() {
        val channel = FakeChannel()
        val feedbacks = mutableListOf<TriggerFeedback>()
        TriggerSender.sendBinding(
            channel, HotkeyBinding.Custom(8L), 3, mouseKeys,
            TriggerFeedback(sound = ResourceRef.Builtin("ding")), feedbacks::add,
        )
        assertEquals(6, channel.sent.size)
        assertEquals(
            listOf(true, false, true, false, true, false),
            channel.sent.map { (it as InputEvent.PointerButton).down },
        )
        assertEquals(1, feedbacks.size)
    }

    @Test
    fun `自定义滚轮键多格逐格发送`() {
        val channel = FakeChannel()
        val wheelKeys = listOf(
            CustomHotkey(9L, "滚轮", listOf(HotkeyStep(0, CustomMouseKeys.WHEEL_UP))),
        )
        TriggerSender.sendBinding(channel, HotkeyBinding.Custom(9L), 3, wheelKeys, null, {})
        assertEquals(
            List(3) { InputEvent.PointerScroll(0, 1) },
            channel.sent,
        )
    }

    @Test
    fun `自定义键混排 times 为整组重复`() {
        val channel = FakeChannel()
        val mixedKeys = listOf(
            CustomHotkey(
                10L, "混排",
                listOf(
                    HotkeyStep(0, 0x41),
                    HotkeyStep(0, CustomMouseKeys.LEFT),
                ),
            ),
        )
        TriggerSender.sendBinding(channel, HotkeyBinding.Custom(10L), 2, mixedKeys, null, {})
        val group = listOf(
            InputEvent.HotkeyKeys(listOf(HotkeyStep(0, 0x41))),
            InputEvent.PointerButton(ProtocolConsts.MouseButton.LEFT, true),
            InputEvent.PointerButton(ProtocolConsts.MouseButton.LEFT, false),
        )
        assertEquals(group + group, channel.sent)
    }

    @Test
    fun `手柄键解析为 GAMEPAD_TAP 直传且反馈同路径`() {
        val channel = FakeChannel()
        val feedbacks = mutableListOf<TriggerFeedback>()
        val feedback = TriggerFeedback(sound = ResourceRef.Builtin("ding"))
        TriggerSender.sendBinding(
            channel, HotkeyBinding.Gamepad(ProtocolConsts.GamepadButton.A), 1, keys, feedback, feedbacks::add,
        )
        assertEquals(listOf(InputEvent.GamepadTap(ProtocolConsts.GamepadButton.A)), channel.sent)
        assertEquals(listOf(feedback), feedbacks)
    }

    @Test
    fun `手柄键连发逐次发送_越界零发送`() {
        val channel = FakeChannel()
        // 旋钮/滚轮连发语义：3 格=3 次事件（PC 端串行化注入）
        TriggerSender.sendBinding(channel, HotkeyBinding.Gamepad(ProtocolConsts.GamepadButton.RT), 3, keys, null, {})
        assertEquals(3, channel.sent.size)
        assertTrue(channel.sent.all { it == InputEvent.GamepadTap(ProtocolConsts.GamepadButton.RT) })
        channel.sent.clear()
        // 越界手柄键与无效预置同语义：零发送零回调
        TriggerSender.sendBinding(channel, HotkeyBinding.Gamepad(0x11), 1, keys, TriggerFeedback(sound = ResourceRef.Builtin("ding")), {})
        assertTrue(channel.sent.isEmpty())
    }

    @Test
    fun `空反馈不回调但不影响发送`() {
        val channel = FakeChannel()
        val feedbacks = mutableListOf<TriggerFeedback>()
        TriggerSender.sendBinding(channel, HotkeyBinding.Preset(1), 1, keys, TriggerFeedback(), feedbacks::add)
        assertEquals(1, channel.sent.size)
        assertTrue(feedbacks.isEmpty())
    }

    @Test
    fun `feedback 为 null 不回调`() {
        val channel = FakeChannel()
        val feedbacks = mutableListOf<TriggerFeedback>()
        TriggerSender.sendBinding(channel, HotkeyBinding.Preset(1), 1, keys, null, feedbacks::add)
        assertEquals(1, channel.sent.size)
        assertTrue(feedbacks.isEmpty())
    }

    // ---------- sendHeld ----------

    @Test
    fun `按住键差分_抬起先于按下`() {
        val channel = FakeChannel()
        val tracker = JoystickHoldTracker()
        // 先按住 {W}
        TriggerSender.sendHeld(channel, tracker, 1L, setOf(HeldBinding.Key(0x1A)), channel.capabilities)
        assertEquals(listOf(InputEvent.KeyPress(0x1A, down = true, mods = 0)), channel.sent)
        // 切到 {W, A}：只新增 A（W 保持无重复 down）
        channel.sent.clear()
        TriggerSender.sendHeld(channel, tracker, 1L, setOf(HeldBinding.Key(0x1A), HeldBinding.Key(0x04)), channel.capabilities)
        assertEquals(listOf(InputEvent.KeyPress(0x04, down = true, mods = 0)), channel.sent)
        // 回中：抬起全部（顺序=按住键集迭代序：W 先入先出）
        channel.sent.clear()
        TriggerSender.sendHeld(channel, tracker, 1L, emptySet(), channel.capabilities)
        assertEquals(
            listOf(
                InputEvent.KeyPress(0x1A, down = false, mods = 0),
                InputEvent.KeyPress(0x04, down = false, mods = 0),
            ),
            channel.sent,
        )
    }

    @Test
    fun `目标集未变化零发送`() {
        val channel = FakeChannel()
        val tracker = JoystickHoldTracker()
        TriggerSender.sendHeld(channel, tracker, 1L, setOf(HeldBinding.Key(0x1A)), channel.capabilities)
        channel.sent.clear()
        TriggerSender.sendHeld(channel, tracker, 1L, setOf(HeldBinding.Key(0x1A)), channel.capabilities)
        assertTrue(channel.sent.isEmpty())
    }

    @Test
    fun `按住手柄键发送GAMEPAD_BTN_caps缺位被过滤`() {
        val channel = FakeChannel()
        val tracker = JoystickHoldTracker()
        // caps 无 gamepadBtn：目标集被过滤，零发送零差分（0.22.0 门控）
        TriggerSender.sendHeld(channel, tracker, 1L, setOf(HeldBinding.Gamepad(ProtocolConsts.GamepadButton.A)), channel.capabilities)
        assertTrue(channel.sent.isEmpty())
        // caps 有 gamepadBtn：按下/抬起成对直传
        val capsWithGamepad = channel.capabilities.copy(gamepadBtn = true)
        TriggerSender.sendHeld(channel, tracker, 1L, setOf(HeldBinding.Gamepad(ProtocolConsts.GamepadButton.A)), capsWithGamepad)
        assertEquals(listOf(InputEvent.GamepadBtn(ProtocolConsts.GamepadButton.A, down = true)), channel.sent)
        channel.sent.clear()
        TriggerSender.sendHeld(channel, tracker, 1L, emptySet(), capsWithGamepad)
        assertEquals(listOf(InputEvent.GamepadBtn(ProtocolConsts.GamepadButton.A, down = false)), channel.sent)
    }

    @Test
    fun `按住混绑_单键与手柄键各自成对发送`() {
        val channel = FakeChannel()
        val capsWithGamepad = channel.capabilities.copy(gamepadBtn = true)
        val tracker = JoystickHoldTracker()
        // 斜向混绑：NE = 手柄A + 键盘W（先纵后横=先 W 后 A…… holdBindingsFor 顺序；此处直接验证差分序）
        TriggerSender.sendHeld(
            channel, tracker, 1L,
            setOf(HeldBinding.Key(0x1A), HeldBinding.Gamepad(ProtocolConsts.GamepadButton.A)),
            capsWithGamepad,
        )
        assertEquals(
            listOf(
                InputEvent.KeyPress(0x1A, down = true, mods = 0),
                InputEvent.GamepadBtn(ProtocolConsts.GamepadButton.A, down = true),
            ),
            channel.sent,
        )
    }

    @Test
    fun `按住无效绑定零发送`() {
        val channel = FakeChannel()
        val capsWithGamepad = channel.capabilities.copy(gamepadBtn = true)
        val tracker = JoystickHoldTracker()
        // 越界手柄键 / 目录外 usage：isSupported=false 过滤
        TriggerSender.sendHeld(
            channel, tracker, 1L,
            setOf(HeldBinding.Gamepad(0x11), HeldBinding.Key(0xFF)),
            capsWithGamepad,
        )
        assertTrue(channel.sent.isEmpty())
    }

    // ---------- sendGamepadAxis ----------

    @Test
    fun `轴帧caps缺位零发送_到位直传`() {
        val channel = FakeChannel()
        // 无 gamepadAxis 位：零发送（0.23.0 门控）
        TriggerSender.sendGamepadAxis(channel, 1000, -2000, channel.capabilities)
        assertTrue(channel.sent.isEmpty())
        val capsWithAxis = channel.capabilities.copy(gamepadAxis = true)
        TriggerSender.sendGamepadAxis(channel, 1000, -2000, capsWithAxis)
        assertEquals(listOf(InputEvent.GamepadAxis(1000, -2000)), channel.sent)
    }

    @Test
    fun `轴帧超界钳到s16域`() {
        val channel = FakeChannel()
        TriggerSender.sendGamepadAxis(channel, 99999, -99999, channel.capabilities.copy(gamepadAxis = true))
        assertEquals(listOf(InputEvent.GamepadAxis(32767, -32768)), channel.sent)
    }
}

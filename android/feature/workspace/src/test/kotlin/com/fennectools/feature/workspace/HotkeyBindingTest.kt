package com.fennectools.feature.workspace

import com.fennectools.core.protocol.Capabilities
import com.fennectools.core.protocol.CustomHotkey
import com.fennectools.core.protocol.HotkeyStep
import com.fennectools.core.protocol.InputEvent
import com.fennectools.core.protocol.ProtocolConsts
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * 触发绑定统一抽象单测（纯 JVM，0.18.0）：解析/门控/标签/去重键——
 * 替代散落在旧 sendClick/bindingEnabled/bindingLabel 的同构分支（各处等价语义在此一处覆盖）。
 */
class HotkeyBindingTest {

    private val caps = Capabilities(
        textInject = true, clipboard = true, macros = true, consumer = true, customKeys = true,
    )
    private val capsNoCustom = caps.copy(customKeys = false)
    private val keys = listOf(
        CustomHotkey(7L, "静音组合", listOf(HotkeyStep(ProtocolConsts.KeyMods.CTRL, 0x41))),
    )

    // ---------- resolveEvents ----------

    @Test
    fun `Preset 解析为 HOTKEY 事件`() {
        assertEquals(
            listOf(InputEvent.HotkeyTrigger(ProtocolConsts.HotkeyPreset.VOLUME_UP)),
            HotkeyBinding.Preset(ProtocolConsts.HotkeyPreset.VOLUME_UP).resolveEvents(emptyList()),
        )
    }

    @Test
    fun `Custom 纯键盘解析为单个 HOTKEY_KEYS 事件`() {
        assertEquals(
            listOf(InputEvent.HotkeyKeys(keys[0].steps)),
            HotkeyBinding.Custom(7L).resolveEvents(keys),
        )
    }

    @Test
    fun `无效预置 id 解析为空列表`() {
        assertTrue(HotkeyBinding.Preset(0xFFFF).resolveEvents(emptyList()).isEmpty())
    }

    @Test
    fun `Gamepad 解析为 GAMEPAD_TAP 事件`() {
        assertEquals(
            listOf(InputEvent.GamepadTap(ProtocolConsts.GamepadButton.A)),
            HotkeyBinding.Gamepad(ProtocolConsts.GamepadButton.A).resolveEvents(emptyList()),
        )
        assertEquals(
            listOf(InputEvent.GamepadTap(ProtocolConsts.GamepadButton.DPAD_RIGHT)),
            HotkeyBinding.Gamepad(ProtocolConsts.GamepadButton.DPAD_RIGHT).resolveEvents(emptyList()),
        )
    }

    @Test
    fun `越界手柄键解析为空列表`() {
        assertTrue(HotkeyBinding.Gamepad(0).resolveEvents(emptyList()).isEmpty())
        assertTrue(HotkeyBinding.Gamepad(0x11).resolveEvents(emptyList()).isEmpty())
    }

    @Test
    fun `已删除的自定义键解析为空列表`() {
        assertTrue(HotkeyBinding.Custom(999L).resolveEvents(keys).isEmpty())
    }

    // ---------- 自定义键鼠标步骤（0.45.0） ----------

    private fun mouseKey(vararg vks: Int): List<CustomHotkey> = listOf(
        CustomHotkey(8L, "鼠标宏", vks.map { HotkeyStep(0, it) }),
    )

    @Test
    fun `自定义键左键解析为 down-up 事件对`() {
        assertEquals(
            listOf(
                InputEvent.PointerButton(ProtocolConsts.MouseButton.LEFT, down = true),
                InputEvent.PointerButton(ProtocolConsts.MouseButton.LEFT, down = false),
            ),
            HotkeyBinding.Custom(8L).resolveEvents(mouseKey(CustomMouseKeys.LEFT)),
        )
    }

    @Test
    fun `自定义键右中键与滚轮映射`() {
        assertEquals(
            listOf(
                InputEvent.PointerButton(ProtocolConsts.MouseButton.RIGHT, true),
                InputEvent.PointerButton(ProtocolConsts.MouseButton.RIGHT, false),
            ),
            HotkeyBinding.Custom(8L).resolveEvents(mouseKey(CustomMouseKeys.RIGHT)),
        )
        assertEquals(
            listOf(
                InputEvent.PointerButton(ProtocolConsts.MouseButton.MIDDLE, true),
                InputEvent.PointerButton(ProtocolConsts.MouseButton.MIDDLE, false),
            ),
            HotkeyBinding.Custom(8L).resolveEvents(mouseKey(CustomMouseKeys.MIDDLE)),
        )
        assertEquals(
            listOf(InputEvent.PointerScroll(0, 1)),
            HotkeyBinding.Custom(8L).resolveEvents(mouseKey(CustomMouseKeys.WHEEL_UP)),
        )
        assertEquals(
            listOf(InputEvent.PointerScroll(0, -1)),
            HotkeyBinding.Custom(8L).resolveEvents(mouseKey(CustomMouseKeys.WHEEL_DOWN)),
        )
    }

    @Test
    fun `自定义键键盘与鼠标混排按步骤顺序拆分`() {
        val custom = listOf(
            CustomHotkey(
                9L, "混排",
                listOf(
                    HotkeyStep(ProtocolConsts.KeyMods.CTRL, 0x41),
                    HotkeyStep(0, CustomMouseKeys.LEFT),
                    HotkeyStep(0, 0x42),
                ),
            ),
        )
        assertEquals(
            listOf(
                InputEvent.HotkeyKeys(listOf(HotkeyStep(ProtocolConsts.KeyMods.CTRL, 0x41))),
                InputEvent.PointerButton(ProtocolConsts.MouseButton.LEFT, true),
                InputEvent.PointerButton(ProtocolConsts.MouseButton.LEFT, false),
                InputEvent.HotkeyKeys(listOf(HotkeyStep(0, 0x42))),
            ),
            HotkeyBinding.Custom(9L).resolveEvents(custom),
        )
    }

    @Test
    fun `自定义键鼠标步骤的修饰键被忽略`() {
        val custom = listOf(
            CustomHotkey(10L, "带修饰", listOf(HotkeyStep(ProtocolConsts.KeyMods.CTRL, CustomMouseKeys.LEFT))),
        )
        assertEquals(
            listOf(
                InputEvent.PointerButton(ProtocolConsts.MouseButton.LEFT, true),
                InputEvent.PointerButton(ProtocolConsts.MouseButton.LEFT, false),
            ),
            HotkeyBinding.Custom(10L).resolveEvents(custom),
        )
    }

    // ---------- isSupported ----------

    @Test
    fun `consumer 类预置需要 CONSUMER 位`() {
        assertTrue(HotkeyBinding.Preset(ProtocolConsts.HotkeyPreset.VOLUME_UP).isSupported(caps, emptyList()))
        assertFalse(HotkeyBinding.Preset(ProtocolConsts.HotkeyPreset.VOLUME_UP).isSupported(caps.copy(consumer = false), emptyList()))
    }

    @Test
    fun `macros 类预置需要 MACROS 位`() {
        assertTrue(HotkeyBinding.Preset(ProtocolConsts.HotkeyPreset.F5).isSupported(caps, emptyList()))
        assertFalse(HotkeyBinding.Preset(ProtocolConsts.HotkeyPreset.F5).isSupported(caps.copy(macros = false), emptyList()))
    }

    @Test
    fun `自定义键需要 customKeys 位且引用存在`() {
        assertTrue(HotkeyBinding.Custom(7L).isSupported(caps, keys))
        assertFalse(HotkeyBinding.Custom(7L).isSupported(capsNoCustom, keys))
        assertFalse(HotkeyBinding.Custom(999L).isSupported(caps, keys))
    }

    @Test
    fun `无效预置 id 门控恒 false`() {
        assertFalse(HotkeyBinding.Preset(0xFFFF).isSupported(caps, emptyList()))
    }

    @Test
    fun `手柄键需要 gamepad 位且值域有效`() {
        val capsGp = caps.copy(gamepad = true)
        assertTrue(HotkeyBinding.Gamepad(ProtocolConsts.GamepadButton.A).isSupported(capsGp, emptyList()))
        assertFalse(HotkeyBinding.Gamepad(ProtocolConsts.GamepadButton.A).isSupported(caps, emptyList()))
        assertFalse(HotkeyBinding.Gamepad(0x11).isSupported(capsGp, emptyList()))
    }

    // ---------- label ----------

    @Test
    fun `预置标签查表`() {
        assertEquals("音量+", HotkeyBinding.Preset(ProtocolConsts.HotkeyPreset.VOLUME_UP).label(emptyList()))
    }

    @Test
    fun `自定义标签查键表_已删除显示已失效`() {
        assertEquals("静音组合", HotkeyBinding.Custom(7L).label(keys))
        assertEquals(HotkeyBinding.LABEL_INVALID, HotkeyBinding.Custom(999L).label(keys))
    }

    @Test
    fun `无效预置标签显示已失效`() {
        assertEquals(HotkeyBinding.LABEL_INVALID, HotkeyBinding.Preset(0xFFFF).label(emptyList()))
    }

    @Test
    fun `手柄键标签查表_越界显示已失效`() {
        assertEquals("A", HotkeyBinding.Gamepad(ProtocolConsts.GamepadButton.A).label(emptyList()))
        assertEquals("十字→", HotkeyBinding.Gamepad(ProtocolConsts.GamepadButton.DPAD_RIGHT).label(emptyList()))
        assertEquals(HotkeyBinding.LABEL_INVALID, HotkeyBinding.Gamepad(0x11).label(emptyList()))
    }

    // ---------- dedupKey ----------

    @Test
    fun `去重键按类型与 id 区分`() {
        assertEquals("preset" to 1L, HotkeyBinding.Preset(1).dedupKey)
        assertEquals("custom" to 7L, HotkeyBinding.Custom(7L).dedupKey)
        assertEquals("gamepad" to 1L, HotkeyBinding.Gamepad(1).dedupKey)
        assertTrue(HotkeyBinding.Preset(1).dedupKey != HotkeyBinding.Custom(1L).dedupKey)
        assertTrue(HotkeyBinding.Preset(1).dedupKey != HotkeyBinding.Gamepad(1).dedupKey)
    }

    // ---------- fromJsonKeys ----------

    @Test
    fun `serde 键解析与畸形拒绝`() {
        assertEquals(HotkeyBinding.Preset(1), HotkeyBinding.fromJsonKeys("preset", 1L))
        assertEquals(HotkeyBinding.Custom(7L), HotkeyBinding.fromJsonKeys("custom", 7L))
        assertNull(HotkeyBinding.fromJsonKeys("bogus", 1L))
        assertNull(HotkeyBinding.fromJsonKeys("preset", 0L))
        assertNull(HotkeyBinding.fromJsonKeys(null, 1L))
    }

    @Test
    fun `serde 手柄键解析与值域拒绝`() {
        assertEquals(HotkeyBinding.Gamepad(0x10), HotkeyBinding.fromJsonKeys("gamepad", 0x10L))
        assertEquals(HotkeyBinding.Gamepad(1), HotkeyBinding.fromJsonKeys("gamepad", 1L))
        assertNull(HotkeyBinding.fromJsonKeys("gamepad", 0L))
        assertNull(HotkeyBinding.fromJsonKeys("gamepad", 0x11L))
        assertNull(HotkeyBinding.fromJsonKeys("gamepad", -1L))
    }
}

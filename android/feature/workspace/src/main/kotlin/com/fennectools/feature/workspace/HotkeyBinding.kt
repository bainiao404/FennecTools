package com.fennectools.feature.workspace

import com.fennectools.core.protocol.Capabilities
import com.fennectools.core.protocol.CustomHotkey
import com.fennectools.core.protocol.HotkeyStep
import com.fennectools.core.protocol.InputEvent
import com.fennectools.core.protocol.ProtocolConsts

/**
 * 快捷键触发绑定（重构 0.18.0）：预置键（HOTKEY 0x22 presetId）、自定义键序
 * （HOTKEY_KEYS 0x23 直传 VK；0.45.0 起可含鼠标/滚轮步骤，触发时拆分为
 * MOUSE_BUTTON/MOUSE_SCROLL 语义事件）与手柄按键（GAMEPAD_TAP 0x24，0.21.0 起）的统一抽象——
 * 画布按钮点按与旋钮/滚轮方向绑定共用，解析/门控/标签/去重键一处实现，替代旧
 * KnobBinding(kind, refId) 与散落在 WorkspaceScreen（sendClick/sendKnobTriggers/
 * bindingEnabled/buttonLabel）、BindingRow（bindingLabel）的同构 when 分支。
 * 纯 Kotlin 无 Android 依赖，JVM 可测。
 */
sealed interface HotkeyBinding {

    /** 预置键：[presetId]=HOTKEY presetId 枚举（ProtocolConsts.HotkeyPreset，0x0001–0x000B）。 */
    data class Preset(val presetId: Int) : HotkeyBinding

    /** 自定义键序：[hotkeyId]=CustomHotkey.id（settings.json customHotkeys 匹配）。 */
    data class Custom(val hotkeyId: Long) : HotkeyBinding

    /**
     * 手柄按键：[buttonId]=GAMEPAD_TAP button 枚举（ProtocolConsts.GamepadButton，1..16）。
     * PC 端合成 down→保持→up 注入虚拟手柄（ViGEm）；caps.gamepad 门控（ViGEmBus 就绪才有位）。
     */
    data class Gamepad(val buttonId: Int) : HotkeyBinding

    /**
     * 解析为发送事件序列：预置查 [WorkspacePresets] 枚举表、自定义查键表并按键序拆分为
     * 键盘段（HOTKEY_KEYS）与鼠标段（MOUSE_BUTTON/SCROLL，0.45.0）、手柄按键校验值域；
     * 引用无效返回空列表（灰显与触发静默兜底同一来源）。
     */
    fun resolveEvents(customKeys: List<CustomHotkey>): List<InputEvent> = when (this) {
        is Preset -> WorkspacePresets.byId(presetId.toLong())
            ?.let { listOf(InputEvent.HotkeyTrigger(it.id)) } ?: emptyList()
        is Custom -> customKeys.firstOrNull { it.id == hotkeyId }
            ?.let { splitCustomSteps(it.steps) } ?: emptyList()
        is Gamepad -> if (ProtocolConsts.GamepadButton.isValid(buttonId)) {
            listOf(InputEvent.GamepadTap(buttonId))
        } else {
            emptyList()
        }
    }

    /** caps 门控（预置查 consumer/macros 位、自定义查 customKeys 位、手柄查 gamepad 位）；引用无效恒 false。 */
    fun isSupported(caps: Capabilities, customKeys: List<CustomHotkey>): Boolean = when (this) {
        is Preset -> WorkspacePresets.byId(presetId.toLong())?.let {
            if (it.consumer) caps.consumer else caps.macros
        } ?: false
        is Custom -> caps.customKeys && customKeys.any { it.id == hotkeyId }
        is Gamepad -> caps.gamepad && ProtocolConsts.GamepadButton.isValid(buttonId)
    }

    /** 展示标签：预置/手柄查表、自定义查 label；引用无效=「已失效」。 */
    fun label(customKeys: List<CustomHotkey>): String = when (this) {
        is Preset -> WorkspacePresets.byId(presetId.toLong())?.label ?: LABEL_INVALID
        is Custom -> customKeys.firstOrNull { it.id == hotkeyId }?.label ?: LABEL_INVALID
        is Gamepad -> GamepadButtons.byId(buttonId.toLong())?.label ?: LABEL_INVALID
    }

    /** 去重/已放置判断键（normalizeScheme 去重与 picker「已放置」回显共用）。 */
    val dedupKey: Pair<String, Long>
        get() = when (this) {
            is Preset -> KEY_PRESET to presetId.toLong()
            is Custom -> KEY_CUSTOM to hotkeyId
            is Gamepad -> KEY_GAMEPAD to buttonId.toLong()
        }

    companion object {
        /** JSON tag 与去重键的类型名。 */
        const val KEY_PRESET = "preset"
        const val KEY_CUSTOM = "custom"
        const val KEY_GAMEPAD = "gamepad"
        const val LABEL_INVALID = "已失效"
        const val LABEL_UNBOUND = "未绑定"

        /** 解析绑定（settings.json v4 trigger 对象 / 方向绑定对象）；畸形返回 null。 */
        fun fromJsonKeys(type: String?, id: Long): HotkeyBinding? = when {
            type == KEY_PRESET && id != 0L -> Preset(id.toInt())
            type == KEY_CUSTOM && id != 0L -> Custom(id)
            type == KEY_GAMEPAD && ProtocolConsts.GamepadButton.isValid(id.toInt()) -> Gamepad(id.toInt())
            else -> null
        }
    }
}

/**
 * 自定义键步骤 → 事件序列（0.45.0）：连续键盘步骤合并为一个 HOTKEY_KEYS；
 * 鼠标保留 VK（[CustomMouseKeys]）转为 MOUSE_BUTTON/SCROLL 的 Pointer* 事件。
 * 纯键盘自定义键仍只产生一个 HotkeyKeys（线上帧与 0.44 及之前逐字节一致）。
 */
private fun splitCustomSteps(steps: List<HotkeyStep>): List<InputEvent> {
    val events = mutableListOf<InputEvent>()
    val keyRun = mutableListOf<HotkeyStep>()

    fun flushKeyRun() {
        if (keyRun.isNotEmpty()) {
            events += InputEvent.HotkeyKeys(keyRun.toList())
            keyRun.clear()
        }
    }

    steps.forEach { step ->
        val mouse = CustomMouseKeys.events(step.vk)
        if (mouse != null) {
            flushKeyRun()
            events += mouse
        } else {
            keyRun += step
        }
    }
    flushKeyRun()
    return events
}

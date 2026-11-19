package com.simpletouch.feature.workspace

import com.simpletouch.protocol.Capabilities
import com.simpletouch.protocol.CustomHotkey
import com.simpletouch.protocol.InputEvent
import com.simpletouch.protocol.ProtocolConsts

/**
 * 快捷键触发绑定（重构 0.18.0）：预置键（HOTKEY 0x22 presetId）、自定义键序
 * （HOTKEY_KEYS 0x23 直传 VK）与手柄按键（GAMEPAD_TAP 0x24，0.21.0 起）的统一抽象——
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
     * 解析为发送事件：预置查 [WorkspacePresets] 枚举表、自定义查键表、手柄按键校验值域；
     * 预置 id 无效/自定义键已删除/手柄键越界返回 null（灰显与触发静默兜底同一来源）。
     */
    fun resolveEvent(customKeys: List<CustomHotkey>): InputEvent? = when (this) {
        is Preset -> WorkspacePresets.byId(presetId.toLong())?.let { InputEvent.HotkeyTrigger(it.id) }
        is Custom -> customKeys.firstOrNull { it.id == hotkeyId }?.let { InputEvent.HotkeyKeys(it.steps) }
        is Gamepad -> if (ProtocolConsts.GamepadButton.isValid(buttonId)) {
            InputEvent.GamepadTap(buttonId)
        } else {
            null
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

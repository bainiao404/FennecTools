package com.fennectools.feature.workspace

import com.fennectools.core.protocol.Capabilities
import com.fennectools.core.protocol.InputEvent
import com.fennectools.core.protocol.ProtocolConsts

/**
 * 摇杆按住式绑定（0.22.0）：各向/中心槽位的「可按住键」统一抽象——单键 HID usage
 * （KEY 0x20 down/up，协议 v1 核心能力无 caps 门控）或手柄按键（GAMEPAD_BTN 0x25
 * 按住式 down/up，caps.gamepadBtn 门控）。与点按域 [HotkeyBinding]（预置/自定义/
 * 手柄点按）刻意分源：按住式语义只允许「单键」粒度，宏/键序/预置在此无意义。
 *
 * 纯 Kotlin 无 Android 依赖，JVM 可测；值域校验/caps 门控/标签一处实现，
 * 替代旧 JoystickConfig 裸 Int? usage 散落在 JoystickMath/WidgetCapabilities 的校验。
 */
sealed interface HeldBinding {

    /** 单键按住：[usage]=USB HID Keyboard 页 usage（取值域见 [JoystickKeys]，PC HidToVk 安卓侧镜像）。 */
    data class Key(val usage: Int) : HeldBinding

    /**
     * 手柄按键按住：[buttonId]=GAMEPAD_BTN button 枚举（ProtocolConsts.GamepadButton，1..16）。
     * PC 端直接注入虚拟手柄按下态（ViGEm）；caps.gamepadBtn 门控（ViGEmBus 就绪才有位）。
     */
    data class Gamepad(val buttonId: Int) : HeldBinding

    /** 值域校验（触发与解析路径共用）：单键查 [JoystickKeys] 目录、手柄键查协议值域；无效视为未绑定。 */
    fun isValid(): Boolean = when (this) {
        is Key -> JoystickKeys.isValid(usage)
        is Gamepad -> ProtocolConsts.GamepadButton.isValid(buttonId)
    }

    /** caps 门控（单键无门控恒可用、手柄键查 gamepadBtn 位）；值域无效恒 false。 */
    fun isSupported(caps: Capabilities): Boolean = when (this) {
        is Key -> isValid()
        is Gamepad -> caps.gamepadBtn && isValid()
    }

    /** 解析为发送事件（调用方先经 [isSupported] 过滤，此处对合法绑定恒可解析）。 */
    fun toEvent(down: Boolean): InputEvent = when (this) {
        is Key -> InputEvent.KeyPress(usage, down, mods = 0)
        is Gamepad -> InputEvent.GamepadBtn(buttonId, down)
    }

    /** 展示标签：单键/手柄查表；值域无效=「已失效」（语义对齐 JoystickKeys.labelOrInvalid）。 */
    fun label(): String = when (this) {
        is Key -> JoystickKeys.labelOf(usage) ?: LABEL_INVALID
        is Gamepad -> GamepadButtons.byId(buttonId.toLong())?.label ?: LABEL_INVALID
    }

    companion object {
        /** JSON tag（settings.json v4 摇杆槽位对象形式 {"key":N}|{"gamepad":N}）。 */
        const val KEY_KEY = "key"
        const val KEY_GAMEPAD = "gamepad"
        const val LABEL_INVALID = "已失效"
    }
}

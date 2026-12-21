package com.fennectools.feature.workspace

import com.fennectools.core.protocol.ProtocolConsts

/**
 * 手柄按键目录（0.21.0）：画布「手柄按键」picker 与绑定选键面板共用的唯一来源。
 * [id] 用协议 v1.3 GAMEPAD_TAP button 枚举（ProtocolConsts.GamepadButton，1..16），
 * 发送走 GAMEPAD_TAP(0x24) 直传（PC 端 ViGEm 虚拟手柄注入）。
 *
 * 分组仅用于 picker/绑定面板的分区渲染；[label] 为画布按钮面短标签。
 * [isFaceKey]=ABXY 四面键（画布标签按 Xbox 惯例色着色，其余键默认色）。
 */
data class GamepadButtonDef(val id: Int, val label: String, val group: String, val isFaceKey: Boolean = false)

object GamepadButtons {
    val ALL = listOf(
        GamepadButtonDef(ProtocolConsts.GamepadButton.A, "A", GROUP_FACE, isFaceKey = true),
        GamepadButtonDef(ProtocolConsts.GamepadButton.B, "B", GROUP_FACE, isFaceKey = true),
        GamepadButtonDef(ProtocolConsts.GamepadButton.X, "X", GROUP_FACE, isFaceKey = true),
        GamepadButtonDef(ProtocolConsts.GamepadButton.Y, "Y", GROUP_FACE, isFaceKey = true),
        GamepadButtonDef(ProtocolConsts.GamepadButton.LB, "LB", GROUP_SHOULDER),
        GamepadButtonDef(ProtocolConsts.GamepadButton.RB, "RB", GROUP_SHOULDER),
        GamepadButtonDef(ProtocolConsts.GamepadButton.BACK, "Back", GROUP_FUNCTION),
        GamepadButtonDef(ProtocolConsts.GamepadButton.START, "Start", GROUP_FUNCTION),
        GamepadButtonDef(ProtocolConsts.GamepadButton.LS, "LS", GROUP_STICK),
        GamepadButtonDef(ProtocolConsts.GamepadButton.RS, "RS", GROUP_STICK),
        GamepadButtonDef(ProtocolConsts.GamepadButton.LT, "LT", GROUP_TRIGGER),
        GamepadButtonDef(ProtocolConsts.GamepadButton.RT, "RT", GROUP_TRIGGER),
        GamepadButtonDef(ProtocolConsts.GamepadButton.DPAD_UP, "十字↑", GROUP_DPAD),
        GamepadButtonDef(ProtocolConsts.GamepadButton.DPAD_DOWN, "十字↓", GROUP_DPAD),
        GamepadButtonDef(ProtocolConsts.GamepadButton.DPAD_LEFT, "十字←", GROUP_DPAD),
        GamepadButtonDef(ProtocolConsts.GamepadButton.DPAD_RIGHT, "十字→", GROUP_DPAD),
    )

    fun byId(id: Long): GamepadButtonDef? = ALL.firstOrNull { it.id.toLong() == id }

    /** picker/绑定面板的分区渲染序（固定组序，与 ALL 顺序独立）。 */
    val GROUPED: List<Pair<String, List<GamepadButtonDef>>> = listOf(
        GROUP_FACE to ALL.filter { it.group == GROUP_FACE },
        GROUP_SHOULDER to ALL.filter { it.group == GROUP_SHOULDER },
        GROUP_TRIGGER to ALL.filter { it.group == GROUP_TRIGGER },
        GROUP_STICK to ALL.filter { it.group == GROUP_STICK },
        GROUP_FUNCTION to ALL.filter { it.group == GROUP_FUNCTION },
        GROUP_DPAD to ALL.filter { it.group == GROUP_DPAD },
    )

    const val GROUP_FACE = "面键"
    const val GROUP_SHOULDER = "肩键"
    const val GROUP_TRIGGER = "扳机"
    const val GROUP_STICK = "摇杆键"
    const val GROUP_FUNCTION = "功能"
    const val GROUP_DPAD = "十字键"
}

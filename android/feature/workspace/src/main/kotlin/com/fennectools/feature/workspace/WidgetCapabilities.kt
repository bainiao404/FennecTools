package com.fennectools.feature.workspace

import com.fennectools.core.protocol.Capabilities
import com.fennectools.core.protocol.CustomHotkey

/**
 * 组件能力域查询（0.18.0 收敛）：运行态可用性门控与展示标签的唯一实现——
 * 替代旧 WorkspaceScreen 私有的 widgetEnabled/knobEnabled/wheelEnabled/joystickEnabled/
 * buttonLabel 五个函数。exhaustive when：新增组件类型编译器强制同步。
 */
object WidgetCapabilities {

    /**
     * 组件运行态是否可用（caps 门控 + 引用有效性）：灰显渲染与触发守卫同源。
     * - Action：预置/自定义查 [HotkeyBinding.isSupported]；文本组件查 caps.textInject
     * - Knob/Wheel：任一方向绑定可解析且 caps 允许（单侧失效只影响该向，另一向照常触发）
     * - Joystick：轴模式查 gamepadAxis 位（0.23.0）；按键模式任一方向/中心绑定可支持
     *   （单键 KEY 无 caps 门控；手柄键查 gamepadBtn 位——0.22.0）
     */
    fun isEnabled(widget: CanvasWidget, caps: Capabilities, customKeys: List<CustomHotkey>): Boolean =
        when (widget) {
            is Action -> widget.trigger?.isSupported(caps, customKeys) ?: caps.textInject
            is Knob -> listOf(widget.config.cw, widget.config.ccw).any { bindingEnabled(it, caps, customKeys) }
            is Wheel -> listOf(widget.config.positive, widget.config.negative).any { bindingEnabled(it, caps, customKeys) }
            is Joystick ->
                if (widget.config.output == JoystickOutput.GAMEPAD_AXIS) {
                    caps.gamepadAxis
                } else {
                    listOf(
                        widget.config.up,
                        widget.config.down,
                        widget.config.left,
                        widget.config.right,
                        widget.config.center,
                    ).any { it?.isSupported(caps) == true }
                }
            // 任务栏（0.24.0）：caps bit9 门控（PC 端 shell 枚举能力，静态位）
            is Taskbar -> caps.taskbar
            // 剪贴板（0.35.0）：caps bit12 门控（PC 端可写剪贴板并注入 Ctrl+V，静态位）
            is Clipboard -> caps.clipboardTables
            // 文件夹（0.36.0）：caps bit14 门控（PC 端目录枚举/ShellExecute/缩略图，静态位）
            is Folder -> caps.folder
            // 磁贴板（0.42.0）：caps bit18 门控（PC 端布局/图标/动作执行，静态位）
            is TileBoard -> caps.tiles
        }

    /** 组件画布标签（运行态渲染与灰显文案）：预置/自定义查绑定标签、文本=「文本」、手势组件=类型名。 */
    fun label(widget: CanvasWidget, customKeys: List<CustomHotkey>): String = when (widget) {
        is Action -> widget.trigger?.label(customKeys) ?: "文本"
        is Knob -> "旋钮"
        is Wheel -> "滚轮"
        is Joystick -> "摇杆"
        is Taskbar -> "任务栏"
        is Clipboard -> "剪贴板"
        is Folder -> "文件夹"
        is TileBoard -> "磁贴"
    }

    /** 方向绑定可触发（预置查 consumer/macros、自定义查 customKeys；null=未绑定不可触发）。 */
    private fun bindingEnabled(binding: HotkeyBinding?, caps: Capabilities, customKeys: List<CustomHotkey>): Boolean =
        binding?.isSupported(caps, customKeys) == true
}

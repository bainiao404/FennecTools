package com.fennectools.feature.workspace

import com.fennectools.core.protocol.InputEvent
import com.fennectools.core.protocol.ProtocolConsts

/**
 * 自定义按键鼠标动作目录（0.45.0）：自定义快捷键编辑器的「鼠标按键 / 滚轮」键位来源。
 *
 * 本地保留 VK 段 `0xE0–0xE4` **只存在于手机端自定义键数据与 UI**——发送时由 [events]
 * 转换为现成 `MOUSE_BUTTON` / `MOUSE_SCROLL` 语义事件（[InputEvent.PointerButton] /
 * [InputEvent.PointerScroll]），绝不进入 `HOTKEY_KEYS` 线上帧；因此协议/PC 零改动。
 *
 * 选鼠标键时编辑器清除修饰键（鼠标动作不使用 Ctrl/Shift/Alt/Win）。
 */
data class MouseKeyDef(val vk: Int, val label: String, val group: String)

object CustomMouseKeys {

    const val LEFT = 0xE0
    const val RIGHT = 0xE1
    const val MIDDLE = 0xE2
    const val WHEEL_UP = 0xE3
    const val WHEEL_DOWN = 0xE4

    const val GROUP_BUTTONS = "鼠标按键"
    const val GROUP_WHEEL = "滚轮"

    val ALL = listOf(
        MouseKeyDef(LEFT, "左键", GROUP_BUTTONS),
        MouseKeyDef(RIGHT, "右键", GROUP_BUTTONS),
        MouseKeyDef(MIDDLE, "中键", GROUP_BUTTONS),
        MouseKeyDef(WHEEL_UP, "滚轮上", GROUP_WHEEL),
        MouseKeyDef(WHEEL_DOWN, "滚轮下", GROUP_WHEEL),
    )

    /** 编辑器键位目录分区渲染序（鼠标按键 → 滚轮）。 */
    val GROUPED: List<Pair<String, List<MouseKeyDef>>> = listOf(
        GROUP_BUTTONS to ALL.filter { it.group == GROUP_BUTTONS },
        GROUP_WHEEL to ALL.filter { it.group == GROUP_WHEEL },
    )

    fun byVk(vk: Int): MouseKeyDef? = ALL.firstOrNull { it.vk == vk }

    fun isMouseVk(vk: Int): Boolean = byVk(vk) != null

    /** 显示标签；非鼠标 VK 返回 null。 */
    fun label(vk: Int): String? = byVk(vk)?.label

    /**
     * 鼠标动作的语义事件；非鼠标 VK 返回 null。
     * 单击=down+up 两个事件（LinkInputChannel 复用现有点按间隔保护）；滚轮=一格。
     */
    fun events(vk: Int): List<InputEvent>? = when (vk) {
        LEFT -> click(ProtocolConsts.MouseButton.LEFT)
        RIGHT -> click(ProtocolConsts.MouseButton.RIGHT)
        MIDDLE -> click(ProtocolConsts.MouseButton.MIDDLE)
        WHEEL_UP -> listOf(InputEvent.PointerScroll(0, 1))
        WHEEL_DOWN -> listOf(InputEvent.PointerScroll(0, -1))
        else -> null
    }

    private fun click(button: Int): List<InputEvent> = listOf(
        InputEvent.PointerButton(button, down = true),
        InputEvent.PointerButton(button, down = false),
    )
}
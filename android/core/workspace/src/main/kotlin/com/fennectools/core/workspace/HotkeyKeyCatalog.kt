package com.fennectools.core.workspace

import com.fennectools.core.protocol.HotkeyStep
import com.fennectools.core.protocol.ProtocolConsts

/** Keyboard/mouse key catalog used by the custom-key editor and the key-step labels. */
object HotkeyKeyCatalog {

    data class KeyDef(val vk: Int, val label: String)
    data class Group(val title: String, val keys: List<KeyDef>)

    val GROUPS: List<Group> = listOf(
        Group("字母", ('A'..'Z').map { KeyDef(0x41 + (it - 'A'), it.toString()) }),
        Group("数字", ('0'..'9').map { KeyDef(0x30 + (it - '0'), it.toString()) }),
        Group("功能键", (1..12).map { KeyDef(0x70 + it - 1, "F$it") }),
        Group(
            "导航",
            listOf(
                KeyDef(0x0D, "Enter"), KeyDef(0x1B, "Esc"), KeyDef(0x09, "Tab"), KeyDef(0x20, "Space"),
                KeyDef(0x08, "Backspace"), KeyDef(0x2E, "Delete"), KeyDef(0x2D, "Insert"),
                KeyDef(0x24, "Home"), KeyDef(0x23, "End"), KeyDef(0x21, "PgUp"), KeyDef(0x22, "PgDn"),
                KeyDef(0x25, "←"), KeyDef(0x28, "↓"), KeyDef(0x26, "↑"), KeyDef(0x27, "→"),
                KeyDef(0x2C, "PrtSc"),
            ),
        ),
        Group(
            "媒体",
            listOf(
                KeyDef(0xAF, "音量+"), KeyDef(0xB0, "音量−"), KeyDef(0xAD, "静音"),
                KeyDef(0xB3, "播放/暂停"), KeyDef(0xB1, "上一曲"), KeyDef(0xB2, "下一曲"),
            ),
        ),
    ) + CustomMouseKeys.GROUPED.map { (title, defs) ->
        Group(title, defs.map { KeyDef(it.vk, it.label) })
    }

    private val VK_TO_LABEL: Map<Int, String> =
        GROUPS.flatMap { it.keys }.associate { it.vk to it.label }

    fun vkToLabel(vk: Int): String = VK_TO_LABEL[vk] ?: "VK 0x%02X".format(vk)

    /** 单步标签："Ctrl+Shift+S"；鼠标动作忽略修饰键直接显示「左键/滚轮上」（0.45.0）。 */
    fun stepLabel(step: HotkeyStep): String {
        CustomMouseKeys.label(step.vk)?.let { return it }
        return buildList {
            if (step.mods and ProtocolConsts.KeyMods.CTRL != 0) add("Ctrl")
            if (step.mods and ProtocolConsts.KeyMods.SHIFT != 0) add("Shift")
            if (step.mods and ProtocolConsts.KeyMods.ALT != 0) add("Alt")
            if (step.mods and ProtocolConsts.KeyMods.META != 0) add("Win")
            add(vkToLabel(step.vk))
        }.joinToString("+")
    }

    /** 键序标签："Ctrl+S → Ctrl+P"。 */
    fun comboLabel(steps: List<HotkeyStep>): String = steps.joinToString(" → ") { stepLabel(it) }
}
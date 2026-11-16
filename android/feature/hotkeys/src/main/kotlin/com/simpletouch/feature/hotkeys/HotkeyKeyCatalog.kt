package com.simpletouch.feature.hotkeys

import com.simpletouch.protocol.HotkeyStep
import com.simpletouch.protocol.ProtocolConsts

/**
 * 键位词表（Windows VK 码，与 HOTKEY_KEYS 线上编码一致）：编辑器分组选择 + 组合键标签生成。
 * 媒体键直接用 VK_* 码（VK 与 hotkeys.json 同语义，PC 零转换注入）。
 */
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
    )

    private val VK_TO_LABEL: Map<Int, String> =
        GROUPS.flatMap { it.keys }.associate { it.vk to it.label }

    fun vkToLabel(vk: Int): String = VK_TO_LABEL[vk] ?: "VK 0x%02X".format(vk)

    /** 单步标签："Ctrl+Shift+S"；修饰键顺序固定 Ctrl→Shift→Alt→Win（与 PC 注入按下顺序一致）。 */
    fun stepLabel(step: HotkeyStep): String = buildList {
        if (step.mods and ProtocolConsts.KeyMods.CTRL != 0) add("Ctrl")
        if (step.mods and ProtocolConsts.KeyMods.SHIFT != 0) add("Shift")
        if (step.mods and ProtocolConsts.KeyMods.ALT != 0) add("Alt")
        if (step.mods and ProtocolConsts.KeyMods.META != 0) add("Win")
        add(vkToLabel(step.vk))
    }.joinToString("+")

    /** 键序标签："Ctrl+S → Ctrl+P"。 */
    fun comboLabel(steps: List<HotkeyStep>): String = steps.joinToString(" → ") { stepLabel(it) }
}

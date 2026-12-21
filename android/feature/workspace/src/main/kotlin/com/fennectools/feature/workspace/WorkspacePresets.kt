package com.fennectools.feature.workspace

import com.fennectools.core.protocol.ProtocolConsts

/**
 * 预置快捷键表（0.10.0 自 feature/hotkeys HotkeyButtonGrid 迁入——工作台画布渲染与
 * 「添加按键」picker 共用的唯一预置键来源；发送走 HOTKEY(0x22) presetId 旧路径）。
 *
 * [consumer]=true 的键需要 PC caps CONSUMER 位，否则 MACROS 位（门控渲染禁用态）。
 */
data class WorkspacePreset(val id: Int, val label: String, val consumer: Boolean)

object WorkspacePresets {
    val ALL = listOf(
        WorkspacePreset(ProtocolConsts.HotkeyPreset.VOLUME_UP, "音量+", consumer = true),
        WorkspacePreset(ProtocolConsts.HotkeyPreset.VOLUME_DOWN, "音量−", consumer = true),
        WorkspacePreset(ProtocolConsts.HotkeyPreset.VOLUME_MUTE, "静音", consumer = true),
        WorkspacePreset(ProtocolConsts.HotkeyPreset.PLAY_PAUSE, "播放/暂停", consumer = true),
        WorkspacePreset(ProtocolConsts.HotkeyPreset.MEDIA_PREV, "上一曲", consumer = true),
        WorkspacePreset(ProtocolConsts.HotkeyPreset.MEDIA_NEXT, "下一曲", consumer = true),
        WorkspacePreset(ProtocolConsts.HotkeyPreset.PAGE_UP, "PgUp", consumer = false),
        WorkspacePreset(ProtocolConsts.HotkeyPreset.PAGE_DOWN, "PgDn", consumer = false),
        WorkspacePreset(ProtocolConsts.HotkeyPreset.F5, "F5", consumer = false),
        WorkspacePreset(ProtocolConsts.HotkeyPreset.ESC, "Esc", consumer = false),
        WorkspacePreset(ProtocolConsts.HotkeyPreset.WIN_D, "Win+D", consumer = false),
    )

    fun byId(id: Long): WorkspacePreset? = ALL.firstOrNull { it.id.toLong() == id }
}

package com.simpletouch.feature.hotkeys

import com.simpletouch.protocol.HotkeyStep

/**
 * 自定义快捷键按钮（0.7.0）：[label] 展示名 + 键序 [steps]（逐步=修饰键组合+主键），
 * [id] 用于持久化匹配（settings.json customHotkeys）。
 * 发送时经 InputEvent.HotkeyKeys → HOTKEY_KEYS(0x23) 直传 VK 序列，PC 端 TapKey 注入。
 */
data class CustomHotkey(
    val id: Long,
    val label: String,
    val steps: List<HotkeyStep>,
)

/** 自定义按钮数量上限（快捷面板网格 4 列 × 4 行）。 */
const val MAX_CUSTOM_HOTKEYS = 16

/** 键序步数上限（与协议 v1.1 HOTKEY_KEYS 线上限制一致：ProtocolConsts.HotkeyKeys.MAX_STEPS）。 */
const val MAX_HOTKEY_STEPS = 8

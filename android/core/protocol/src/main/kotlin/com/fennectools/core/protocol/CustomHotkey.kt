package com.fennectools.core.protocol

/**
 * 自定义快捷键按钮（0.7.0 引入，0.10.0 自 feature/hotkeys 迁入 core/protocol——
 * 工作台画布与快捷键编辑器共同依赖的纯数据类，随 HOTKEY_KEYS 语义归协议层）。
 *
 * [label] 展示名 + 键序 [steps]（逐步=修饰键组合+主键），[id] 用于持久化匹配
 * （settings.json customHotkeys / 工作台按钮组件 refId）。
 * 发送时经 InputEvent.HotkeyKeys → HOTKEY_KEYS(0x23) 直传 VK 序列，PC 端 TapKey 注入。
 * 0.45.0：steps 可含鼠标/滚轮步骤（本地保留 VK `0xE0–0xE4`）——发送前由 workspace
 * 层拆分为 MOUSE_BUTTON/MOUSE_SCROLL 语义事件，保留 VK 不进入 HOTKEY_KEYS 线上帧。
 */
data class CustomHotkey(
    val id: Long,
    val label: String,
    val steps: List<HotkeyStep>,
)

/** 自定义快捷键数量上限（0.7.0：4×4 网格；0.10.0 起画布按键沿用此定义数上限）。 */
const val MAX_CUSTOM_HOTKEYS = 16

/** 键序步数上限（与协议 v1.1 HOTKEY_KEYS 线上限制一致：ProtocolConsts.HotkeyKeys.MAX_STEPS）。 */
const val MAX_HOTKEY_STEPS = ProtocolConsts.HotkeyKeys.MAX_STEPS

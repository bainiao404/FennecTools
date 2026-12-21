package com.fennectools.feature.workspace

/**
 * 方向摇杆单键目录（0.14.0）：摇杆各向绑定的是**可按住的单键**（按住式语义，
 * KEY 0x20 down/up），取值域=PC 端 WindowsInputInjector.HidToVk 的全集
 * （USB HID Keyboard 页 usage）——目录只是该表的安卓侧镜像，两端键码语义一致。
 *
 * 纯 Kotlin 无 Android 依赖，JVM 可测；标签按分组展示在配置弹层选键面板。
 */
data class JoystickKey(val usage: Int, val label: String, val group: String)

object JoystickKeys {
    const val GROUP_LETTERS = "字母"
    const val GROUP_DIGITS = "数字"
    const val GROUP_ARROWS = "方向键"
    const val GROUP_FUNCTIONS = "功能键"
    const val GROUP_EDITING = "编辑键"
    const val GROUP_MODIFIERS = "修饰键"

    /** 全目录（与 PC HidToVk 一一对应，分组内按 usage 升序）。 */
    val ALL: List<JoystickKey> = buildList {
        // A–Z（0x04–0x1D）
        repeat(26) { i -> add(JoystickKey(0x04 + i, ('A' + i).toString(), GROUP_LETTERS)) }
        // 1–9、0（0x1E–0x27）
        repeat(9) { i -> add(JoystickKey(0x1E + i, ('1' + i).toString(), GROUP_DIGITS)) }
        add(JoystickKey(0x27, "0", GROUP_DIGITS))
        // 方向键（0x4F–0x52）
        add(JoystickKey(0x52, "↑", GROUP_ARROWS))
        add(JoystickKey(0x51, "↓", GROUP_ARROWS))
        add(JoystickKey(0x50, "←", GROUP_ARROWS))
        add(JoystickKey(0x4F, "→", GROUP_ARROWS))
        // 功能键（0x3A–0x45）
        repeat(12) { i -> add(JoystickKey(0x3A + i, "F${i + 1}", GROUP_FUNCTIONS)) }
        // 编辑键
        add(JoystickKey(0x28, "回车", GROUP_EDITING))
        add(JoystickKey(0x29, "Esc", GROUP_EDITING))
        add(JoystickKey(0x2A, "退格", GROUP_EDITING))
        add(JoystickKey(0x2B, "Tab", GROUP_EDITING))
        add(JoystickKey(0x2C, "空格", GROUP_EDITING))
        add(JoystickKey(0x39, "CapsLock", GROUP_EDITING))
        add(JoystickKey(0x4B, "PgUp", GROUP_EDITING))
        add(JoystickKey(0x4C, "Delete", GROUP_EDITING))
        add(JoystickKey(0x4E, "PgDn", GROUP_EDITING))
        // 修饰键（单独按住的场景：蹲下/疾跑类游戏常用 Shift）
        add(JoystickKey(0xE0, "左Ctrl", GROUP_MODIFIERS))
        add(JoystickKey(0xE1, "左Shift", GROUP_MODIFIERS))
        add(JoystickKey(0xE2, "左Alt", GROUP_MODIFIERS))
        add(JoystickKey(0xE3, "左Win", GROUP_MODIFIERS))
    }

    private const val UNKNOWN_LABEL = "已失效"

    /** usage → 展示标签；不在目录（PC 不支持/畸形数据）返回 null。 */
    fun labelOf(usage: Int): String? = ALL.firstOrNull { it.usage == usage }?.label

    /**
     * 绑定行展示标签：null=「未绑定」；绑定但不在目录（PC 不支持/畸形）=「已失效」
     * （语义对齐 knob/wheel 的 bindingLabel）。
     */
    fun labelOrInvalid(usage: Int?): String = when {
        usage == null -> "未绑定"
        else -> labelOf(usage) ?: UNKNOWN_LABEL
    }

    /** 触发路径对 usage 的合法性校验（无效绑定=该向无操作，不触发不丢组件）。 */
    fun isValid(usage: Int): Boolean = ALL.any { it.usage == usage }

    /** 分组视图（选键面板按组渲染）。 */
    val GROUPED: List<Pair<String, List<JoystickKey>>> =
        ALL.groupBy { it.group }.let { byGroup ->
            listOf(GROUP_LETTERS, GROUP_DIGITS, GROUP_ARROWS, GROUP_FUNCTIONS, GROUP_EDITING, GROUP_MODIFIERS)
                .mapNotNull { group -> byGroup[group]?.let { group to it } }
        }
}

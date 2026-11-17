package com.simpletouch.feature.workspace

/**
 * 出厂方案（0.10.0）：settings.json 无 version=3 数据时整体重置为这两个方案。
 * 双方案均为横屏场景（Pad 主用朝向）；竖屏场景由用户经「新建方案（选朝向）」自建。
 */
object DefaultSchemes {

    /** 内置「默认」方案 id（保留：该方案不可删除，删除其他方案后回落目标）。 */
    const val DEFAULT_SCHEME_ID = 1L

    /** 内置「经典」方案 id。 */
    const val CLASSIC_SCHEME_ID = 2L

    fun createDefaults(): List<LayoutScheme> = listOf(defaultScheme(), classicScheme())

    /** 默认方案：触摸板在底部、横向覆盖全宽，无按钮。 */
    fun defaultScheme(): LayoutScheme = LayoutScheme(
        id = DEFAULT_SCHEME_ID,
        name = "默认",
        orientation = SchemeOrientation.LANDSCAPE,
        touchpad = LayoutRect(x = 0f, y = 0.55f, w = 1f, h = 0.45f),
        buttons = emptyList(),
    )

    /**
     * 经典方案：近似还原 0.6.0 两区布局——触摸板占左半 + 11 预置键右半 4 列 × 3 行网格。
     */
    fun classicScheme(): LayoutScheme {
        val presetIds = WorkspacePresets.ALL.map { it.id }
        val buttons = presetIds.mapIndexed { index, presetId ->
            val col = index % 4
            val row = index / 4
            ButtonWidget(
                id = 100L + presetId,
                kind = ButtonKind.PRESET,
                refId = presetId.toLong(),
                shape = ButtonShape.PILL,
                x = 0.52f + col * 0.12f,
                y = 0.06f + row * 0.32f,
                w = 0.11f,
                h = 0.28f,
            )
        }
        return LayoutScheme(
            id = CLASSIC_SCHEME_ID,
            name = "经典",
            orientation = SchemeOrientation.LANDSCAPE,
            touchpad = LayoutRect(x = 0f, y = 0f, w = 0.5f, h = 1f),
            buttons = buttons,
        )
    }

    /**
     * 新建方案空白模板：触摸板底部全宽（朝向对应默认高度）、无按钮。
     */
    fun blankTemplate(id: Long, name: String, orientation: SchemeOrientation): LayoutScheme {
        val touchpadH = when (orientation) {
            SchemeOrientation.LANDSCAPE -> 0.45f
            SchemeOrientation.PORTRAIT -> 0.4f
        }
        val touchpadY = 1f - touchpadH
        return LayoutScheme(
            id = id,
            name = name,
            orientation = orientation,
            touchpad = LayoutRect(x = 0f, y = touchpadY, w = 1f, h = touchpadH),
            buttons = emptyList(),
        )
    }
}

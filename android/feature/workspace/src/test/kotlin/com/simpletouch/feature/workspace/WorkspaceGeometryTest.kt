package com.simpletouch.feature.workspace

import com.simpletouch.protocol.CustomHotkey
import com.simpletouch.protocol.HotkeyStep
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/** 工作台几何约束单测（纯 JVM）：钳制/规整/去重（0.18.0 sealed 模型新规则）/孤儿过滤。 */
class WorkspaceGeometryTest {

    // ---------- clampRect ----------

    @Test
    fun `clampRect 正常矩形原样保留`() {
        val r = LayoutRect(0.1f, 0.2f, 0.3f, 0.4f)
        assertEquals(r, WorkspaceGeometry.clampRect(r, 0.06f, 0.06f))
    }

    @Test
    fun `clampRect 越出右下边界收回画布内`() {
        val r = WorkspaceGeometry.clampRect(LayoutRect(0.8f, 0.9f, 0.4f, 0.3f), 0.06f, 0.06f)
        assertTrue(r.x + r.w <= 1f)
        assertTrue(r.y + r.h <= 1f)
        assertEquals(0.4f, r.w, 1e-4f)
        assertEquals(0.3f, r.h, 1e-4f)
    }

    @Test
    fun `clampRect 过小尺寸抬到下限`() {
        val r = WorkspaceGeometry.clampRect(LayoutRect(0.5f, 0.5f, 0.01f, 0f), 0.06f, 0.06f)
        assertEquals(0.06f, r.w, 1e-4f)
        assertEquals(0.06f, r.h, 1e-4f)
    }

    @Test
    fun `clampRect 负坐标收回画布内`() {
        val r = WorkspaceGeometry.clampRect(LayoutRect(-0.2f, -0.5f, 0.3f, 0.3f), 0.06f, 0.06f)
        assertEquals(0f, r.x, 1e-4f)
        assertEquals(0f, r.y, 1e-4f)
    }

    @Test
    fun `clampTouchpad 高度下限 0_15`() {
        val r = WorkspaceGeometry.clampTouchpad(LayoutRect(0f, 0f, 1f, 0.05f))
        assertTrue(r.h >= WorkspaceGeometry.TOUCHPAD_MIN_H)
    }

    // ---------- normalizeScheme ----------

    private fun presetAction(id: Long, presetId: Int, x: Float = 0f) = Action(
        id = id, rect = LayoutRect(x, 0f, 0.1f, 0.1f), trigger = HotkeyBinding.Preset(presetId),
    )

    private fun textWidget(id: Long, x: Float = 0f) = Action(
        id = id, rect = LayoutRect(x, 0f, 0.1f, 0.1f), trigger = null,
    )

    @Test
    fun `normalizeScheme 同触发绑定去重保留先出现者`() {
        val scheme = LayoutScheme(
            id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
            touchpad = LayoutRect(0f, 0.5f, 1f, 0.5f),
            widgets = listOf(presetAction(1L, 1), presetAction(2L, 1, x = 0.5f)),
        )
        val normalized = WorkspaceGeometry.normalizeScheme(scheme)
        assertEquals(1, normalized.widgets.size)
        assertEquals(0f, normalized.widgets[0].rect.x, 1e-4f)
    }

    @Test
    fun `normalizeScheme 组件数截断到上限`() {
        val widgets = (1..40L).map { presetAction(it, presetId = it.toInt()) }
        val scheme = LayoutScheme(
            id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
            touchpad = LayoutRect(0f, 0.5f, 1f, 0.5f), widgets = widgets,
        )
        assertEquals(
            WorkspaceGeometry.MAX_WIDGETS_PER_SCHEME,
            WorkspaceGeometry.normalizeScheme(scheme).widgets.size,
        )
    }

    @Test
    fun `normalizeScheme 名称截断且空白回退`() {
        val longName = LayoutScheme(
            id = 10L, name = "a".repeat(30), orientation = SchemeOrientation.LANDSCAPE,
            touchpad = LayoutRect(0f, 0.5f, 1f, 0.5f), widgets = emptyList(),
        )
        assertEquals(WorkspaceGeometry.MAX_NAME_LENGTH, WorkspaceGeometry.normalizeScheme(longName).name.length)
        val blank = longName.copy(name = "   ")
        assertEquals("未命名", WorkspaceGeometry.normalizeScheme(blank).name)
    }

    @Test
    fun `normalizeScheme 全部组件被钳制`() {
        val wild = Action(
            id = 1L, rect = LayoutRect(0.9f, 0.9f, 2f, -1f), trigger = HotkeyBinding.Preset(1),
        )
        val scheme = LayoutScheme(
            id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
            touchpad = LayoutRect(0f, 0f, 10f, 10f), widgets = listOf(wild),
        )
        val normalized = WorkspaceGeometry.normalizeScheme(scheme)
        assertTrue(normalized.touchpad.w <= 1f)
        assertTrue(normalized.widgets[0].rect.w in WorkspaceGeometry.WIDGET_MIN..WorkspaceGeometry.WIDGET_MAX)
        assertTrue(normalized.widgets[0].rect.x + normalized.widgets[0].rect.w <= 1f)
    }

    // ---------- filterOrphans ----------

    @Test
    fun `filterOrphans 无定义的 custom 组件被过滤 preset 保留`() {
        val customs = listOf(CustomHotkey(7L, "静音组合", listOf(HotkeyStep(0, 0x41))))
        val widgets = listOf(
            presetAction(1L, 1),
            Action(id = 2L, rect = LayoutRect(0f, 0f, 0.1f, 0.1f), trigger = HotkeyBinding.Custom(7L)),
            Action(id = 3L, rect = LayoutRect(0f, 0f, 0.1f, 0.1f), trigger = HotkeyBinding.Custom(999L)),
        )
        val kept = WorkspaceGeometry.filterOrphans(widgets, customs)
        assertEquals(
            listOf(HotkeyBinding.Preset(1), HotkeyBinding.Custom(7L)),
            kept.map { (it as Action).trigger },
        )
    }

    // ---------- 文本输入组件（0.11.0；0.18.0 起=trigger null 的 Action） ----------

    @Test
    fun `normalizeScheme 保留并钳制文本组件`() {
        val text = Action(id = 5L, rect = LayoutRect(0.95f, 0.9f, 2f, 0.1f), trigger = null)
        val scheme = LayoutScheme(
            id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
            touchpad = LayoutRect(0f, 0.5f, 1f, 0.5f), widgets = listOf(text),
        )
        val normalized = WorkspaceGeometry.normalizeScheme(scheme)
        assertEquals(1, normalized.widgets.size)
        val first = normalized.widgets[0] as Action
        assertTrue(first.trigger == null)
        assertTrue(normalized.widgets[0].rect.w in WorkspaceGeometry.WIDGET_MIN..WorkspaceGeometry.WIDGET_MAX)
        assertTrue(normalized.widgets[0].rect.x + normalized.widgets[0].rect.w <= 1f)
    }

    @Test
    fun `normalizeScheme 第二个文本组件被去重（每方案至多一个）`() {
        val scheme = LayoutScheme(
            id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
            touchpad = LayoutRect(0f, 0.5f, 1f, 0.5f),
            widgets = listOf(
                textWidget(5L),
                presetAction(1L, 1),
                textWidget(6L, x = 0.5f),
            ),
        )
        val normalized = WorkspaceGeometry.normalizeScheme(scheme)
        assertEquals(2, normalized.widgets.size)
        assertEquals(1, normalized.widgets.count { it is Action && it.trigger == null })
        assertEquals(0f, normalized.widgets.first { it is Action && it.trigger == null }.rect.x, 1e-4f)
    }

    @Test
    fun `filterOrphans 文本组件恒保留`() {
        val widgets = listOf(textWidget(5L))
        assertEquals(1, WorkspaceGeometry.filterOrphans(widgets, emptyList()).size)
    }

    // ---------- 旋钮组件（0.12.0） ----------

    private fun knob(id: Long, stepDegrees: Int = KnobConfig.DEFAULT_STEP_DEGREES) = Knob(
        id = id, rect = LayoutRect(0.4f, 0.3f, 0.2f, 0.2f),
        config = KnobConfig(stepDegrees = stepDegrees),
    )

    @Test
    fun `normalizeScheme 保留多个旋钮且去重不塌缩`() {
        // 旋钮 id=创建时分配（方案内唯一）：多个旋钮去重后应全部保留
        val scheme = LayoutScheme(
            id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
            touchpad = LayoutRect(0f, 0.5f, 1f, 0.5f),
            widgets = listOf(knob(9L), knob(10L), presetAction(1L, 1)),
        )
        val normalized = WorkspaceGeometry.normalizeScheme(scheme)
        assertEquals(3, normalized.widgets.size)
        assertEquals(2, normalized.widgets.count { it is Knob })
    }

    @Test
    fun `normalizeScheme 钳制旋钮灵敏度到合法域`() {
        val normalized = WorkspaceGeometry.normalizeScheme(
            LayoutScheme(
                id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
                touchpad = LayoutRect(0f, 0.5f, 1f, 0.5f),
                widgets = listOf(knob(9L, stepDegrees = 200)),
            )
        )
        assertEquals(KnobConfig.STEP_MAX_DEGREES, (normalized.widgets[0] as Knob).config.stepDegrees)
    }

    @Test
    fun `filterOrphans 旋钮恒保留（单侧绑定失效不丢组件）`() {
        // 旋钮绑定的自定义键被删 → 组件不消失（该向运行态无操作，配置弹层可重绑）
        val widgets = listOf(
            Knob(
                id = 9L, rect = LayoutRect(0.4f, 0.3f, 0.2f, 0.2f),
                config = KnobConfig(cw = HotkeyBinding.Custom(999L), ccw = null),
            )
        )
        assertEquals(1, WorkspaceGeometry.filterOrphans(widgets, emptyList()).size)
    }

    // ---------- 滚轮组件（0.13.0） ----------

    private fun wheel(id: Long, stepDp: Int = WheelConfig.DEFAULT_STEP_DP) = Wheel(
        id = id, rect = LayoutRect(0.4f, 0.1f, 0.1f, 0.3f),
        config = WheelConfig(stepDp = stepDp),
    )

    @Test
    fun `normalizeScheme 保留多个滚轮且去重不塌缩`() {
        // 滚轮 id=创建时分配（同旋钮，方案内唯一）：多个滚轮去重后应全部保留
        val scheme = LayoutScheme(
            id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
            touchpad = LayoutRect(0f, 0.5f, 1f, 0.5f),
            widgets = listOf(wheel(11L), wheel(12L), presetAction(1L, 1)),
        )
        val normalized = WorkspaceGeometry.normalizeScheme(scheme)
        assertEquals(3, normalized.widgets.size)
        assertEquals(2, normalized.widgets.count { it is Wheel })
    }

    @Test
    fun `normalizeScheme 钳制滚轮灵敏度到合法域`() {
        val normalized = WorkspaceGeometry.normalizeScheme(
            LayoutScheme(
                id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
                touchpad = LayoutRect(0f, 0.5f, 1f, 0.5f),
                widgets = listOf(wheel(11L, stepDp = 500)),
            )
        )
        assertEquals(WheelConfig.STEP_MAX_DP, (normalized.widgets[0] as Wheel).config.stepDp)
    }

    @Test
    fun `filterOrphans 滚轮恒保留（单侧绑定失效不丢组件）`() {
        // 滚轮绑定的自定义键被删 → 组件不消失（该向运行态无操作，配置弹层可重绑）
        val widgets = listOf(
            Wheel(
                id = 11L, rect = LayoutRect(0.4f, 0.1f, 0.1f, 0.3f),
                config = WheelConfig(positive = HotkeyBinding.Custom(999L), negative = null),
            )
        )
        assertEquals(1, WorkspaceGeometry.filterOrphans(widgets, emptyList()).size)
    }
}

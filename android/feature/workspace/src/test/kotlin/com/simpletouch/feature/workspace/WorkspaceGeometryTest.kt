package com.simpletouch.feature.workspace

import com.simpletouch.protocol.CustomHotkey
import com.simpletouch.protocol.HotkeyStep
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/** 工作台几何约束单测（纯 JVM）：钳制/规整/孤儿过滤。 */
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

    private fun button(kind: String, refId: Long, x: Float = 0f) =
        ButtonWidget(id = refId, kind = kind, refId = refId, x = x, y = 0f, w = 0.1f, h = 0.1f)

    @Test
    fun `normalizeScheme 同 refId 去重保留先出现者`() {
        val scheme = LayoutScheme(
            id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
            touchpad = LayoutRect(0f, 0.5f, 1f, 0.5f),
            buttons = listOf(button(ButtonKind.PRESET, 1L), button(ButtonKind.PRESET, 1L, x = 0.5f)),
        )
        val normalized = WorkspaceGeometry.normalizeScheme(scheme)
        assertEquals(1, normalized.buttons.size)
        assertEquals(0f, normalized.buttons[0].x, 1e-4f)
    }

    @Test
    fun `normalizeScheme 按钮数截断到上限`() {
        val buttons = (1..40L).map { button(ButtonKind.PRESET, it) }
        val scheme = LayoutScheme(
            id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
            touchpad = LayoutRect(0f, 0.5f, 1f, 0.5f), buttons = buttons,
        )
        assertEquals(WorkspaceGeometry.MAX_BUTTONS_PER_SCHEME, WorkspaceGeometry.normalizeScheme(scheme).buttons.size)
    }

    @Test
    fun `normalizeScheme 名称截断且空白回退`() {
        val longName = LayoutScheme(
            id = 10L, name = "a".repeat(30), orientation = SchemeOrientation.LANDSCAPE,
            touchpad = LayoutRect(0f, 0.5f, 1f, 0.5f), buttons = emptyList(),
        )
        assertEquals(WorkspaceGeometry.MAX_NAME_LENGTH, WorkspaceGeometry.normalizeScheme(longName).name.length)
        val blank = longName.copy(name = "   ")
        assertEquals("未命名", WorkspaceGeometry.normalizeScheme(blank).name)
    }

    @Test
    fun `normalizeScheme 全部按钮被钳制`() {
        val wild = ButtonWidget(id = 1L, kind = ButtonKind.PRESET, refId = 1L, x = 0.9f, y = 0.9f, w = 2f, h = -1f)
        val scheme = LayoutScheme(
            id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
            touchpad = LayoutRect(0f, 0f, 10f, 10f), buttons = listOf(wild),
        )
        val normalized = WorkspaceGeometry.normalizeScheme(scheme)
        assertTrue(normalized.touchpad.w <= 1f)
        assertTrue(normalized.buttons[0].w in WorkspaceGeometry.BUTTON_MIN..WorkspaceGeometry.BUTTON_MAX)
        assertTrue(normalized.buttons[0].x + normalized.buttons[0].w <= 1f)
    }

    // ---------- filterOrphans ----------

    @Test
    fun `filterOrphans 无定义的 custom 按钮被过滤 preset 保留`() {
        val customs = listOf(CustomHotkey(7L, "静音组合", listOf(HotkeyStep(0, 0x41))))
        val buttons = listOf(
            button(ButtonKind.PRESET, 1L),
            button(ButtonKind.CUSTOM, 7L),
            button(ButtonKind.CUSTOM, 999L),
        )
        val kept = WorkspaceGeometry.filterOrphans(buttons, customs)
        assertEquals(listOf(1L, 7L), kept.map { it.refId })
    }

    // ---------- 文本输入组件（0.11.0） ----------

    @Test
    fun `normalizeScheme 保留并钳制文本组件`() {
        val text = ButtonWidget(
            id = 5L, kind = ButtonKind.TEXT, refId = WorkspaceGeometry.TEXT_WIDGET_REF_ID,
            x = 0.95f, y = 0.9f, w = 2f, h = 0.1f,
        )
        val scheme = LayoutScheme(
            id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
            touchpad = LayoutRect(0f, 0.5f, 1f, 0.5f), buttons = listOf(text),
        )
        val normalized = WorkspaceGeometry.normalizeScheme(scheme)
        assertEquals(1, normalized.buttons.size)
        assertEquals(ButtonKind.TEXT, normalized.buttons[0].kind)
        assertTrue(normalized.buttons[0].w in WorkspaceGeometry.BUTTON_MIN..WorkspaceGeometry.BUTTON_MAX)
        assertTrue(normalized.buttons[0].x + normalized.buttons[0].w <= 1f)
    }

    @Test
    fun `normalizeScheme 第二个文本组件被去重（每方案至多一个）`() {
        val scheme = LayoutScheme(
            id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
            touchpad = LayoutRect(0f, 0.5f, 1f, 0.5f),
            buttons = listOf(
                button(ButtonKind.TEXT, WorkspaceGeometry.TEXT_WIDGET_REF_ID),
                button(ButtonKind.PRESET, 1L),
                button(ButtonKind.TEXT, WorkspaceGeometry.TEXT_WIDGET_REF_ID, x = 0.5f),
            ),
        )
        val normalized = WorkspaceGeometry.normalizeScheme(scheme)
        assertEquals(2, normalized.buttons.size)
        assertEquals(1, normalized.buttons.count { it.kind == ButtonKind.TEXT })
        assertEquals(0f, normalized.buttons.first { it.kind == ButtonKind.TEXT }.x, 1e-4f)
    }

    @Test
    fun `filterOrphans 文本组件恒保留`() {
        val buttons = listOf(button(ButtonKind.TEXT, WorkspaceGeometry.TEXT_WIDGET_REF_ID))
        assertEquals(1, WorkspaceGeometry.filterOrphans(buttons, emptyList()).size)
    }

    // ---------- 旋钮组件（0.12.0） ----------

    private fun knob(id: Long, stepDegrees: Int = KnobConfig.DEFAULT_STEP_DEGREES) = ButtonWidget(
        id = id, kind = ButtonKind.KNOB, refId = id,
        x = 0.4f, y = 0.3f, w = 0.2f, h = 0.2f,
        knob = KnobConfig(stepDegrees = stepDegrees),
    )

    @Test
    fun `normalizeScheme 保留多个旋钮且去重不塌缩`() {
        // 旋钮 refId=创建时 widget id（方案内唯一）：多个旋钮经 (kind, refId) 去重后应全部保留
        val scheme = LayoutScheme(
            id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
            touchpad = LayoutRect(0f, 0.5f, 1f, 0.5f),
            buttons = listOf(knob(9L), knob(10L), button(ButtonKind.PRESET, 1L)),
        )
        val normalized = WorkspaceGeometry.normalizeScheme(scheme)
        assertEquals(3, normalized.buttons.size)
        assertEquals(2, normalized.buttons.count { it.kind == ButtonKind.KNOB })
    }

    @Test
    fun `normalizeScheme 钳制旋钮灵敏度到合法域`() {
        val normalized = WorkspaceGeometry.normalizeScheme(
            LayoutScheme(
                id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
                touchpad = LayoutRect(0f, 0.5f, 1f, 0.5f),
                buttons = listOf(knob(9L, stepDegrees = 200)),
            )
        )
        assertEquals(KnobConfig.STEP_MAX_DEGREES, normalized.buttons[0].knob!!.stepDegrees)
    }

    @Test
    fun `filterOrphans 旋钮恒保留（单侧绑定失效不丢组件）`() {
        // 旋钮绑定的自定义键被删 → 组件不消失（该向运行态无操作，配置弹层可重绑）
        val buttons = listOf(
            ButtonWidget(
                id = 9L, kind = ButtonKind.KNOB, refId = 9L, x = 0.4f, y = 0.3f, w = 0.2f, h = 0.2f,
                knob = KnobConfig(cw = KnobBinding(ButtonKind.CUSTOM, 999L), ccw = null),
            )
        )
        assertEquals(1, WorkspaceGeometry.filterOrphans(buttons, emptyList()).size)
    }

    // ---------- 滚轮组件（0.13.0） ----------

    private fun wheel(id: Long, stepDp: Int = WheelConfig.DEFAULT_STEP_DP) = ButtonWidget(
        id = id, kind = ButtonKind.WHEEL, refId = id,
        x = 0.4f, y = 0.1f, w = 0.1f, h = 0.3f,
        wheel = WheelConfig(stepDp = stepDp),
    )

    @Test
    fun `normalizeScheme 保留多个滚轮且去重不塌缩`() {
        // 滚轮 refId=创建时 widget id（同旋钮，方案内唯一）：多个滚轮经 (kind, refId) 去重后应全部保留
        val scheme = LayoutScheme(
            id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
            touchpad = LayoutRect(0f, 0.5f, 1f, 0.5f),
            buttons = listOf(wheel(11L), wheel(12L), button(ButtonKind.PRESET, 1L)),
        )
        val normalized = WorkspaceGeometry.normalizeScheme(scheme)
        assertEquals(3, normalized.buttons.size)
        assertEquals(2, normalized.buttons.count { it.kind == ButtonKind.WHEEL })
    }

    @Test
    fun `normalizeScheme 钳制滚轮灵敏度到合法域`() {
        val normalized = WorkspaceGeometry.normalizeScheme(
            LayoutScheme(
                id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
                touchpad = LayoutRect(0f, 0.5f, 1f, 0.5f),
                buttons = listOf(wheel(11L, stepDp = 500)),
            )
        )
        assertEquals(WheelConfig.STEP_MAX_DP, normalized.buttons[0].wheel!!.stepDp)
    }

    @Test
    fun `filterOrphans 滚轮恒保留（单侧绑定失效不丢组件）`() {
        // 滚轮绑定的自定义键被删 → 组件不消失（该向运行态无操作，配置弹层可重绑）
        val buttons = listOf(
            ButtonWidget(
                id = 11L, kind = ButtonKind.WHEEL, refId = 11L, x = 0.4f, y = 0.1f, w = 0.1f, h = 0.3f,
                wheel = WheelConfig(positive = KnobBinding(ButtonKind.CUSTOM, 999L), negative = null),
            )
        )
        assertEquals(1, WorkspaceGeometry.filterOrphans(buttons, emptyList()).size)
    }
}

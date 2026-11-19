package com.simpletouch.feature.workspace

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/** 出厂方案单测：默认/经典/空白模板的几何不变量。 */
class DefaultSchemesTest {

    @Test
    fun `出厂双方案 id 名称朝向固定`() {
        val schemes = DefaultSchemes.createDefaults()
        assertEquals(2, schemes.size)
        assertEquals(DefaultSchemes.DEFAULT_SCHEME_ID, schemes[0].id)
        assertEquals("默认", schemes[0].name)
        assertEquals(DefaultSchemes.CLASSIC_SCHEME_ID, schemes[1].id)
        assertEquals("经典", schemes[1].name)
        schemes.forEach { assertEquals(SchemeOrientation.LANDSCAPE, it.orientation) }
    }

    @Test
    fun `默认方案 触摸板底部全宽无组件`() {
        val tp = DefaultSchemes.defaultScheme().touchpad
        assertEquals(0f, tp.x, 1e-4f)
        assertEquals(1f, tp.w, 1e-4f)
        assertEquals(0.55f, tp.y, 1e-4f)
        assertEquals(0.45f, tp.h, 1e-4f)
        assertTrue(DefaultSchemes.defaultScheme().widgets.isEmpty())
    }

    @Test
    fun `经典方案 11 预置键网格全部在画布内且绑定唯一`() {
        val classic = DefaultSchemes.classicScheme()
        assertEquals(11, classic.widgets.size)
        val triggers = classic.widgets.map { (it as Action).trigger }
        assertEquals(11, triggers.distinct().size)
        assertEquals(
            WorkspacePresets.ALL.map { HotkeyBinding.Preset(it.id) }.toSet(),
            triggers.toSet(),
        )
        classic.widgets.forEach {
            assertTrue(it is Action)
            assertTrue("x+w 越界", it.rect.x + it.rect.w <= 1f + 1e-4f)
            assertTrue("y+h 越界", it.rect.y + it.rect.h <= 1f + 1e-4f)
            assertTrue("宽下限", it.rect.w >= WorkspaceGeometry.WIDGET_MIN)
        }
        assertEquals(LayoutRect(0f, 0f, 0.5f, 1f), classic.touchpad)
    }

    @Test
    fun `出厂方案经 normalizeScheme 幂等不变`() {
        DefaultSchemes.createDefaults().forEach { original ->
            assertEquals(original, WorkspaceGeometry.normalizeScheme(original))
        }
    }

    @Test
    fun `空白模板 触摸板底部全宽且钳制通过`() {
        listOf(SchemeOrientation.LANDSCAPE, SchemeOrientation.PORTRAIT).forEach { orientation ->
            val template = DefaultSchemes.blankTemplate(id = 99L, name = "新方案", orientation = orientation)
            assertEquals(orientation, template.orientation)
            assertEquals(0f, template.touchpad.x, 1e-4f)
            assertEquals(1f, template.touchpad.w, 1e-4f)
            assertTrue(template.touchpad.y + template.touchpad.h <= 1f)
            assertTrue(template.widgets.isEmpty())
            assertEquals(template, WorkspaceGeometry.normalizeScheme(template))
        }
    }
}

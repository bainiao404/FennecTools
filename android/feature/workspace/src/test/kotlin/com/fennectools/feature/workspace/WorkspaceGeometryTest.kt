package com.fennectools.feature.workspace

import com.fennectools.core.protocol.CustomHotkey
import com.fennectools.core.protocol.HotkeyStep
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/** 工作台几何约束单测（纯 JVM）：钳制/规整/去重（0.18.0 sealed 模型新规则）/孤儿过滤。 */
class WorkspaceGeometryTest {

    // ---------- findDropPosition（0.19.0 智能落位） ----------

    /** 测试侧重叠判定（与实现独立，按纯相交算——留不留 margin 由实现语义决定）。 */
    private fun intersects(a: LayoutRect, b: LayoutRect): Boolean =
        a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h

    @Test
    fun `findDropPosition 空画布落位在画布中心附近`() {
        val r = WorkspaceGeometry.findDropPosition(emptyList(), w = 0.1f, h = 0.14f, existingCount = 0)
        assertEquals(0.1f, r.w, 1e-4f)
        assertEquals(0.14f, r.h, 1e-4f)
        assertTrue(r.x + r.w <= 1f && r.y + r.h <= 1f)
        assertTrue(Math.abs(r.x + r.w / 2 - 0.5f) < 0.1f)
        assertTrue(Math.abs(r.y + r.h / 2 - 0.5f) < 0.1f)
    }

    @Test
    fun `findDropPosition 避开中心占用的既有矩形`() {
        val occupied = listOf(LayoutRect(0.3f, 0.3f, 0.4f, 0.4f))
        val r = WorkspaceGeometry.findDropPosition(occupied, w = 0.1f, h = 0.1f, existingCount = 1)
        assertTrue(occupied.none { intersects(r, it) })
    }

    @Test
    fun `findDropPosition 与既有矩形保持间隙`() {
        val occupied = listOf(LayoutRect(0f, 0f, 0.5f, 1f))
        val r = WorkspaceGeometry.findDropPosition(occupied, w = 0.1f, h = 0.1f, existingCount = 1)
        // 左半全占 → 落位在右侧，且与既有矩形间至少留出实现约定的间隙
        assertTrue(r.x >= 0.5f)
        assertTrue(occupied.none { intersects(r, it) })
    }

    @Test
    fun `findDropPosition 多个占用取离中心最近空位`() {
        // 顶部与底部各放一条，中心带空 → 落位应在两占用之间的中央空隙
        val occupied = listOf(
            LayoutRect(0f, 0f, 1f, 0.25f),
            LayoutRect(0f, 0.75f, 1f, 0.25f),
        )
        val r = WorkspaceGeometry.findDropPosition(occupied, w = 0.1f, h = 0.1f, existingCount = 2)
        assertTrue(r.y > 0.25f && r.y + r.h < 0.75f)
    }

    @Test
    fun `findDropPosition 无空位回退错位公式`() {
        val r = WorkspaceGeometry.findDropPosition(listOf(LayoutRect(0f, 0f, 1f, 1f)), w = 0.1f, h = 0.1f, existingCount = 0)
        // 0.10.0 错位公式 count=0：(0.45, 0.08)
        assertEquals(0.45f, r.x, 1e-4f)
        assertEquals(0.08f, r.y, 1e-4f)
        assertEquals(0.1f, r.w, 1e-4f)
    }

    @Test
    fun `findDropPosition 尺寸钳制到组件域`() {
        val r = WorkspaceGeometry.findDropPosition(emptyList(), w = 1.5f, h = 0.02f, existingCount = 0)
        assertEquals(WorkspaceGeometry.WIDGET_MAX, r.w, 1e-4f)
        assertEquals(WorkspaceGeometry.WIDGET_MIN, r.h, 1e-4f)
        assertTrue(r.x + r.w <= 1f && r.y + r.h <= 1f)
    }

    @Test
    fun `findDropPosition 确定性同输入同输出`() {
        val occupied = listOf(LayoutRect(0.3f, 0.3f, 0.2f, 0.2f), LayoutRect(0.7f, 0.7f, 0.2f, 0.2f))
        val a = WorkspaceGeometry.findDropPosition(occupied, 0.1f, 0.14f, 2)
        val b = WorkspaceGeometry.findDropPosition(occupied, 0.1f, 0.14f, 2)
        assertEquals(a, b)
    }

    @Test
    fun `WidgetFactory 默认落位避开触摸板`() {
        val scheme = singlePageScheme(LayoutRect(0f, 0.55f, 1f, 0.45f))
        val widget = WidgetFactory.action(scheme, 0, HotkeyBinding.Preset(1))
        assertTrue(widget.rect.y + widget.rect.h <= 0.55f)
        assertEquals(1L, widget.id)
    }

    @Test
    fun `WidgetFactory 连续创建不堆叠`() {
        var scheme = singlePageScheme(LayoutRect(0f, 0.55f, 1f, 0.45f))
        repeat(6) { i ->
            val widget = WidgetFactory.action(scheme, 0, HotkeyBinding.Preset(i + 1))
            scheme = scheme.withAddedWidget(0, widget)
        }
        // 两两不重叠（智能落位核心承诺）
        val rects = scheme.pages[0].widgets.map { it.rect }
        for (i in rects.indices) for (j in i + 1 until rects.size) {
            assertTrue(!intersects(rects[i], rects[j]))
        }
    }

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

    /** 0.27.0：单页方案测试构造（触摸板/组件语义与 0.26.x 相同，包一层 CanvasPage）。 */
    private fun singlePageScheme(
        touchpad: LayoutRect = LayoutRect(0f, 0.5f, 1f, 0.5f),
        widgets: List<CanvasWidget> = emptyList(),
        name: String = "t",
    ): LayoutScheme = LayoutScheme(
        id = 10L, name = name, orientation = SchemeOrientation.LANDSCAPE,
        pages = listOf(CanvasPage(touchpad = touchpad, widgets = widgets)),
    )

    private fun presetAction(id: Long, presetId: Int, x: Float = 0f) = Action(
        id = id, rect = LayoutRect(x, 0f, 0.1f, 0.1f), trigger = HotkeyBinding.Preset(presetId),
    )

    private fun textWidget(id: Long, x: Float = 0f) = Action(
        id = id, rect = LayoutRect(x, 0f, 0.1f, 0.1f), trigger = null,
    )

    @Test
    fun `normalizeScheme 同触发绑定去重保留先出现者`() {
        val scheme = singlePageScheme(widgets = listOf(presetAction(1L, 1), presetAction(2L, 1, x = 0.5f)))
        val normalized = WorkspaceGeometry.normalizeScheme(scheme)
        assertEquals(1, normalized.pages[0].widgets.size)
        assertEquals(0f, normalized.pages[0].widgets[0].rect.x, 1e-4f)
    }

    @Test
    fun `normalizeScheme 组件数截断到上限`() {
        val widgets = (1..40L).map { presetAction(it, presetId = it.toInt()) }
        val scheme = singlePageScheme(widgets = widgets)
        assertEquals(
            WorkspaceGeometry.MAX_WIDGETS_PER_PAGE,
            WorkspaceGeometry.normalizeScheme(scheme).pages[0].widgets.size,
        )
    }

    @Test
    fun `normalizeScheme 名称截断且空白回退`() {
        val longName = singlePageScheme(name = "a".repeat(30))
        assertEquals(WorkspaceGeometry.MAX_NAME_LENGTH, WorkspaceGeometry.normalizeScheme(longName).name.length)
        val blank = longName.copy(name = "   ")
        assertEquals("未命名", WorkspaceGeometry.normalizeScheme(blank).name)
    }

    @Test
    fun `normalizeScheme 全部组件被钳制`() {
        val wild = Action(
            id = 1L, rect = LayoutRect(0.9f, 0.9f, 2f, -1f), trigger = HotkeyBinding.Preset(1),
        )
        val scheme = singlePageScheme(touchpad = LayoutRect(0f, 0f, 10f, 10f), widgets = listOf(wild))
        val normalized = WorkspaceGeometry.normalizeScheme(scheme)
        assertTrue(normalized.pages[0].touchpad!!.w <= 1f)
        assertTrue(normalized.pages[0].widgets[0].rect.w in WorkspaceGeometry.WIDGET_MIN..WorkspaceGeometry.WIDGET_MAX)
        assertTrue(normalized.pages[0].widgets[0].rect.x + normalized.pages[0].widgets[0].rect.w <= 1f)
    }

    @Test
    fun `normalizeScheme 触摸板已移除保持为空`() {
        val scheme = LayoutScheme(
            id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
            pages = listOf(CanvasPage(touchpad = null, widgets = listOf(presetAction(1L, 1)))),
        )
        assertNull(WorkspaceGeometry.normalizeScheme(scheme).pages[0].touchpad)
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
        val scheme = singlePageScheme(widgets = listOf(text))
        val normalized = WorkspaceGeometry.normalizeScheme(scheme)
        assertEquals(1, normalized.pages[0].widgets.size)
        val first = normalized.pages[0].widgets[0] as Action
        assertTrue(first.trigger == null)
        assertTrue(normalized.pages[0].widgets[0].rect.w in WorkspaceGeometry.WIDGET_MIN..WorkspaceGeometry.WIDGET_MAX)
        assertTrue(normalized.pages[0].widgets[0].rect.x + normalized.pages[0].widgets[0].rect.w <= 1f)
    }

    @Test
    fun `normalizeScheme 第二个文本组件被去重（每方案至多一个）`() {
        val scheme = singlePageScheme(widgets = listOf(textWidget(5L), presetAction(1L, 1), textWidget(6L, x = 0.5f)))
        val normalized = WorkspaceGeometry.normalizeScheme(scheme)
        assertEquals(2, normalized.pages[0].widgets.size)
        assertEquals(1, normalized.pages[0].widgets.count { it is Action && it.trigger == null })
        assertEquals(0f, normalized.pages[0].widgets.first { it is Action && it.trigger == null }.rect.x, 1e-4f)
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
        val scheme = singlePageScheme(widgets = listOf(knob(9L), knob(10L), presetAction(1L, 1)))
        val normalized = WorkspaceGeometry.normalizeScheme(scheme)
        assertEquals(3, normalized.pages[0].widgets.size)
        assertEquals(2, normalized.pages[0].widgets.count { it is Knob })
    }

    @Test
    fun `normalizeScheme 钳制旋钮灵敏度到合法域`() {
        val normalized = WorkspaceGeometry.normalizeScheme(
            singlePageScheme(widgets = listOf(knob(9L, stepDegrees = 200)))
        )
        assertEquals(KnobConfig.STEP_MAX_DEGREES, (normalized.pages[0].widgets[0] as Knob).config.stepDegrees)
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
        val scheme = singlePageScheme(widgets = listOf(wheel(11L), wheel(12L), presetAction(1L, 1)))
        val normalized = WorkspaceGeometry.normalizeScheme(scheme)
        assertEquals(3, normalized.pages[0].widgets.size)
        assertEquals(2, normalized.pages[0].widgets.count { it is Wheel })
    }

    @Test
    fun `normalizeScheme 钳制滚轮灵敏度到合法域`() {
        val normalized = WorkspaceGeometry.normalizeScheme(
            singlePageScheme(widgets = listOf(wheel(11L, stepDp = 500)))
        )
        assertEquals(WheelConfig.STEP_MAX_DP, (normalized.pages[0].widgets[0] as Wheel).config.stepDp)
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

    // ---------- 剪贴板组件（0.35.0；0.38.0 起零配置内嵌列表） ----------

    private fun clipboard(id: Long = 20L) = Clipboard(
        id = id,
        rect = LayoutRect(0.3f, 0.35f, 0.34f, 0.12f),
    )

    @Test
    fun `clampWidget 剪贴板几何钳制`() {
        val widget = Clipboard(
            id = 20L,
            rect = LayoutRect(-0.2f, 0.95f, 0.9f, 0.01f),
        )
        val clamped = WorkspaceGeometry.clampWidget(widget) as Clipboard
        assertEquals(WorkspaceGeometry.WIDGET_MAX, clamped.rect.w, 1e-4f)
        assertEquals(WorkspaceGeometry.WIDGET_MIN, clamped.rect.h, 1e-4f)
        assertTrue(clamped.rect.x + clamped.rect.w <= 1f)
        assertTrue(clamped.rect.y + clamped.rect.h <= 1f)
    }

    @Test
    fun `normalizePage 同页多个剪贴板归并为一个`() {
        val page = CanvasPage(
            touchpad = LayoutRect(0f, 0.55f, 1f, 0.45f),
            widgets = listOf(clipboard(20L), clipboard(21L)),
        )
        val normalized = WorkspaceGeometry.normalizePage(page)
        assertEquals(1, normalized.widgets.count { it is Clipboard })
        assertEquals(20L, normalized.widgets.filterIsInstance<Clipboard>().single().id)
    }

    @Test
    fun `normalizeScheme 剪贴板跨页可各一个`() {
        val scheme = LayoutScheme(
            id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
            pages = listOf(
                CanvasPage(touchpad = LayoutRect(0f, 0.55f, 1f, 0.45f), widgets = listOf(clipboard(20L))),
                CanvasPage(touchpad = LayoutRect(0f, 0f, 1f, 0.5f), widgets = listOf(clipboard(21L))),
            ),
        )
        val normalized = WorkspaceGeometry.normalizeScheme(scheme)
        assertEquals(1, normalized.pages[0].widgets.count { it is Clipboard })
        assertEquals(1, normalized.pages[1].widgets.count { it is Clipboard })
    }

    @Test
    fun `WidgetFactory 剪贴板默认尺寸与智能落位避开触摸板`() {
        val scheme = singlePageScheme(LayoutRect(0f, 0.55f, 1f, 0.45f))
        val widget = WidgetFactory.clipboard(scheme, 0)
        assertEquals(1L, widget.id)
        assertTrue(widget.rect.y + widget.rect.h <= 0.55f)
        assertEquals(ButtonShape.RECT, widget.shape)
    }

    // ---------- 多页规整与跨页 id（0.27.0） ----------

    @Test
    fun `normalizeScheme 同预置键分布在不同页各自保留`() {
        // 去重域=页：同绑定跨页不塌缩（不同页=不同上下文）
        val scheme = LayoutScheme(
            id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
            pages = listOf(
                CanvasPage(touchpad = LayoutRect(0f, 0.5f, 1f, 0.5f), widgets = listOf(presetAction(1L, 1))),
                CanvasPage(touchpad = LayoutRect(0f, 0f, 1f, 0.5f), widgets = listOf(presetAction(2L, 1))),
            ),
        )
        val normalized = WorkspaceGeometry.normalizeScheme(scheme)
        assertEquals(2, normalized.pages.size)
        assertEquals(1, normalized.pages[0].widgets.size)
        assertEquals(1, normalized.pages[1].widgets.size)
    }

    @Test
    fun `normalizeScheme 每页组件数各自截断到上限`() {
        val widgets = (1..40L).map { presetAction(it, presetId = it.toInt()) }
        val scheme = LayoutScheme(
            id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
            pages = listOf(
                CanvasPage(touchpad = LayoutRect(0f, 0.5f, 1f, 0.5f), widgets = widgets),
                CanvasPage(touchpad = LayoutRect(0f, 0.5f, 1f, 0.5f), widgets = widgets),
            ),
        )
        val normalized = WorkspaceGeometry.normalizeScheme(scheme)
        assertEquals(WorkspaceGeometry.MAX_WIDGETS_PER_PAGE, normalized.pages[0].widgets.size)
        assertEquals(WorkspaceGeometry.MAX_WIDGETS_PER_PAGE, normalized.pages[1].widgets.size)
    }

    @Test
    fun `normalizeScheme 页数截断到上限且空页列表兜底单页`() {
        val pages = (1..6).map { CanvasPage(touchpad = LayoutRect(0f, 0.5f, 1f, 0.5f)) }
        val normalized = WorkspaceGeometry.normalizeScheme(
            LayoutScheme(id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE, pages = pages)
        )
        assertEquals(WorkspaceGeometry.MAX_PAGES, normalized.pages.size)
        val empty = WorkspaceGeometry.normalizeScheme(
            LayoutScheme(id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE, pages = emptyList())
        )
        assertEquals(1, empty.pages.size)
    }

    @Test
    fun `newWidgetId 跨页取最大 id 加一`() {
        val scheme = LayoutScheme(
            id = 10L, name = "t", orientation = SchemeOrientation.LANDSCAPE,
            pages = listOf(
                CanvasPage(touchpad = LayoutRect(0f, 0.5f, 1f, 0.5f), widgets = listOf(presetAction(1L, 1))),
                CanvasPage(touchpad = LayoutRect(0f, 0.5f, 1f, 0.5f), widgets = listOf(presetAction(7L, 2))),
            ),
        )
        assertEquals(8L, WorkspaceGeometry.newWidgetId(scheme))
    }
}

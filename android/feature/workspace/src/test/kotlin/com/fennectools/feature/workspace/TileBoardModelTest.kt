package com.fennectools.feature.workspace

import com.fennectools.core.protocol.Capabilities
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/** 磁贴板模型（0.42.0）：绑定归一化、per-type 尺寸、去重与 caps 门控。 */
class TileBoardModelTest {
    private val boardId = "00112233445566778899aabbccddeeff"

    @Test
    fun 绑定归一化只接受32位小写hex() {
        assertEquals(boardId, TileBoardConfig(boardId.uppercase()).normalized().boardId)
        assertNull(TileBoardConfig("bad").normalized().boardId)
        assertNull(TileBoardConfig("00112233").normalized().boardId)
        assertNull(TileBoardConfig(null).normalized().boardId)
    }

    @Test
    fun 磁贴板可放大到全屏且受最小尺寸约束() {
        val widget = TileBoard(
            id = 1,
            rect = LayoutRect(0f, 0f, 1f, 1f),
            config = TileBoardConfig(boardId),
        )
        val clamped = WorkspaceGeometry.clampWidget(widget) as TileBoard
        assertEquals(1f, clamped.rect.w)
        assertEquals(1f, clamped.rect.h)
        val tiny = WorkspaceGeometry.clampWidget(widget.copy(rect = LayoutRect(0f, 0f, 0.01f, 0.01f))) as TileBoard
        assertEquals(WorkspaceGeometry.TILE_BOARD_MIN_W, tiny.rect.w)
        assertEquals(WorkspaceGeometry.TILE_BOARD_MIN_H, tiny.rect.h)
    }

    @Test
    fun 其它组件仍受05上限约束() {
        val action = Action(id = 1, rect = LayoutRect(0f, 0f, 1f, 1f))
        val clamped = WorkspaceGeometry.clampWidget(action)
        assertEquals(WorkspaceGeometry.WIDGET_MAX, clamped.rect.w)
        assertEquals(WorkspaceGeometry.WIDGET_MAX, clamped.rect.h)
    }

    @Test
    fun 落位支持磁贴板全屏上限() {
        val rect = WorkspaceGeometry.findDropPosition(
            occupied = emptyList(),
            w = 0.9f,
            h = 0.9f,
            existingCount = 0,
            maxW = WorkspaceGeometry.TILE_BOARD_MAX,
            maxH = WorkspaceGeometry.TILE_BOARD_MAX,
        )
        assertEquals(0.9f, rect.w)
        assertEquals(0.9f, rect.h)
    }

    @Test
    fun 多实例按自身id去重() {
        val a = TileBoard(id = 1, rect = LayoutRect(0f, 0f, 0.6f, 0.4f))
        val b = TileBoard(id = 2, rect = LayoutRect(0f, 0f, 0.6f, 0.4f))
        assertTrue(a.dedupKey != b.dedupKey)
        assertEquals(CanvasWidget.TYPE_TILE_BOARD, a.dedupKey.first)
    }

    @Test
    fun caps门控() {
        val widget = TileBoard(id = 1, rect = LayoutRect(0f, 0f, 0.6f, 0.4f))
        assertTrue(WidgetCapabilities.isEnabled(widget, Capabilities(false, false, false, false, tiles = true), emptyList()))
        assertFalse(WidgetCapabilities.isEnabled(widget, Capabilities(false, false, false, false), emptyList()))
        assertEquals("磁贴", WidgetCapabilities.label(widget, emptyList()))
    }
}
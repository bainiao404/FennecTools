package com.fennectools.feature.workspace

import com.fennectools.core.protocol.Capabilities
import com.fennectools.core.protocol.CustomHotkey
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/** 0.36.0 文件夹组件模型/配置/几何/能力域 JVM 单测。 */
class FolderModelTest {

    @Test
    fun `FolderConfig 默认值与归一化`() {
        val def = FolderConfig.DEFAULT
        assertEquals(FolderConfig.MODE_DOCK, def.mode)
        assertEquals(null, def.folderId)
        assertEquals(FolderConfig.TAP_OPEN, def.tapAction)

        assertEquals(
            FolderConfig(mode = FolderConfig.MODE_DOCK, tapAction = FolderConfig.TAP_OPEN),
            FolderConfig(mode = "unknown", tapAction = "bad", folderId = "XYZ").normalized(),
        )
        assertEquals(
            FolderConfig(
                mode = FolderConfig.MODE_INLINE,
                folderId = "0123456789abcdef0123456789abcdef",
                tapAction = FolderConfig.TAP_PREVIEW,
            ),
            FolderConfig(
                mode = FolderConfig.MODE_INLINE,
                folderId = " 0123456789ABCDEF0123456789ABCDEF ",
                tapAction = FolderConfig.TAP_PREVIEW,
            ).normalized(),
        )
        // 非 32 位 hex → null（跟随第一个）
        assertEquals(
            null,
            FolderConfig(folderId = "1234").normalized().folderId,
        )
        assertEquals(4, FolderConfig.MODES.size)
        assertEquals(3, FolderConfig.TAP_ACTIONS.size)
    }

    @Test
    fun `Folder 组件使用自身 id 去重_允许多实例`() {
        val a = Folder(id = 10, rect = LayoutRect(0f, 0f, 0.2f, 0.2f))
        val b = Folder(id = 11, rect = LayoutRect(0f, 0f, 0.2f, 0.2f))
        assertEquals(CanvasWidget.TYPE_FOLDER to 10L, a.dedupKey)
        assertEquals(CanvasWidget.TYPE_FOLDER to 11L, b.dedupKey)
        assertEquals(null, a.feedbackOrNull)
        assertTrue(a.supportsShapeEditing)
    }

    @Test
    fun `normalizePage 保留多个文件夹组件并钳制配置`() {
        val page = CanvasPage(
            touchpad = LayoutRect(0f, 0.6f, 1f, 0.4f),
            widgets = listOf(
                Folder(id = 1, rect = LayoutRect(0f, 0f, 0.3f, 0.2f), config = FolderConfig(mode = "bad")),
                Folder(
                    id = 2,
                    rect = LayoutRect(0f, 0f, 0.3f, 0.2f),
                    config = FolderConfig(
                        mode = FolderConfig.MODE_CARD,
                        folderId = "0123456789ABCDEF0123456789ABCDEF",
                        tapAction = "bad",
                    ),
                ),
            ),
        )
        val normalized = WorkspaceGeometry.normalizePage(page)
        assertEquals(2, normalized.widgets.size)
        val first = normalized.widgets[0] as Folder
        assertEquals(FolderConfig.MODE_DOCK, first.config.mode)
        val second = normalized.widgets[1] as Folder
        assertEquals(FolderConfig.MODE_CARD, second.config.mode)
        assertEquals("0123456789abcdef0123456789abcdef", second.config.folderId)
        assertEquals(FolderConfig.TAP_OPEN, second.config.tapAction)
    }

    @Test
    fun `SchemeOps 文件夹配置与形状替换`() {
        val scheme = LayoutScheme(
            id = 1,
            name = "s",
            orientation = SchemeOrientation.LANDSCAPE,
            pages = listOf(
                CanvasPage(
                    touchpad = LayoutRect(0f, 0.6f, 1f, 0.4f),
                    widgets = listOf(Folder(id = 5, rect = LayoutRect(0.1f, 0.1f, 0.3f, 0.3f))),
                ),
            ),
        )
        val changed = scheme.withFolderConfig(
            pageIndex = 0,
            id = 5,
            folder = FolderConfig(mode = FolderConfig.MODE_SHORTCUT, folderId = "0123456789abcdef0123456789abcdef"),
        ).withShape(0, 5, ButtonShape.RECT)
        val folder = changed.pages[0].widgets.single() as Folder
        assertEquals(FolderConfig.MODE_SHORTCUT, folder.config.mode)
        assertEquals(ButtonShape.RECT, folder.shape)
        assertEquals("workspace_btn_folder_5", widgetTag(folder))
        assertEquals(
            "shortcut",
            FolderConfig(mode = "shortcut").normalized().mode,
        )
    }

    @Test
    fun `WidgetFactory 文件夹默认 dock 与模式尺寸`() {
        val scheme = DefaultSchemes.createDefaults().first()
        val dock = WidgetFactory.folder(scheme, 0)
        assertEquals(FolderConfig.MODE_DOCK, dock.config.mode)
        assertTrue(dock.rect.w in 0.3f..0.5f)
        val withDock = scheme.copy(
            pages = listOf(CanvasPage(scheme.pages[0].touchpad, listOf(dock))),
        )
        val inline = WidgetFactory.folder(
            withDock,
            pageIndex = 0,
            config = FolderConfig(mode = FolderConfig.MODE_INLINE),
        )
        assertEquals(FolderConfig.MODE_INLINE, inline.config.mode)
        assertTrue(inline.rect.h >= 0.3f)
        assertTrue(WorkspaceGeometry.normalizeScheme(
            scheme.copy(
                pages = listOf(CanvasPage(scheme.pages[0].touchpad, listOf(dock, inline))),
            )
        ).pages[0].widgets.size == 2)
    }

    @Test
    fun `WidgetCapabilities 文件夹按 caps 门控`() {
        val folder = Folder(id = 1, rect = LayoutRect(0f, 0f, 0.2f, 0.2f))
        assertFalse(WidgetCapabilities.isEnabled(folder, Capabilities(textInject = true, clipboard = true, macros = true, consumer = true), emptyList<CustomHotkey>()))
        assertTrue(
            WidgetCapabilities.isEnabled(
                folder,
                Capabilities(
                    textInject = true, clipboard = true, macros = true, consumer = true, folder = true,
                ),
                emptyList<CustomHotkey>(),
            ),
        )
        assertEquals("文件夹", WidgetCapabilities.label(folder, emptyList()))
    }
}
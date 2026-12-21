package com.fennectools.feature.clipboard

import com.fennectools.core.clipboard.*

import android.graphics.Bitmap
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertIsEnabled
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.junit4.createComposeRule
import androidx.compose.ui.test.longClick
import androidx.compose.ui.test.onAllNodesWithContentDescription
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performTextInput
import androidx.compose.ui.test.performTouchInput
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import java.io.File
import java.io.FileOutputStream
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith

/**
 * 剪贴板页 UI（0.31.0 androidTest）：空态/点文本或图片=快捷粘贴到 PC/长按菜单复制·存相册·删除/
 * 清空二次确认/caps 门控提示/接收与粘贴进度/取消。
 */
@RunWith(AndroidJUnit4::class)
class ClipboardScreenTest {

    @get:Rule
    val rule = createComposeRule()

    private fun textItem(id: Long = 1, s: String = "hello clipboard") =
        ClipboardItem(id = id, kind = ClipboardItem.Kind.TEXT, text = s, byteSize = s.length, receivedAtMs = 1_700_000_000_000)

    private fun imageItem(id: Long = 2) =
        ClipboardItem(
            id = id, kind = ClipboardItem.Kind.IMAGE, imagePath = null,
            width = 640, height = 480, byteSize = 120_000, receivedAtMs = 1_700_000_001_000,
        )

    private fun state(
        items: List<ClipboardItem> = emptyList(),
        receiving: ClipboardReceiving? = null,
        enabled: Boolean = true,
        peerText: Boolean = true,
        peerImage: Boolean = true,
        connected: Boolean = true,
        peerPaste: Boolean = true,
        pasting: ClipboardPasting? = null,
        selectedTable: Int = com.fennectools.core.protocol.ProtocolConsts.ClipboardTable.TABLE_ANDROID,
        tablesReady: Boolean = false,
    ) = ClipboardUiState(
        items = items,
        receiving = receiving,
        enabled = enabled,
        peerTextSupported = peerText,
        peerImageSupported = peerImage,
        connected = connected,
        peerPasteSupported = peerPaste,
        pasting = pasting,
        selectedTable = selectedTable,
        tablesReady = tablesReady,
    )

    @Test
    fun 空列表_显示空态且清空按钮禁用() {
        rule.setContent {
            ClipboardScreen(state(), {}, {}, {}, {})
        }
        rule.onNodeWithTag(CLIPBOARD_EMPTY_TAG).assertIsDisplayed()
        rule.onNodeWithTag(CLIPBOARD_CLEAR_TAG).assertIsNotEnabled()
        rule.onNodeWithText("暂无内容", substring = true).assertIsDisplayed()
    }

    @Test
    fun 文本条目_渲染预览与元信息_点按触发快捷粘贴() {
        var pasted: ClipboardItem? = null
        var copied: ClipboardItem? = null
        rule.setContent {
            ClipboardScreen(
                state(items = listOf(textItem())),
                onCopyText = { copied = it }, {}, {}, {},
                onPasteToPc = { pasted = it },
            )
        }
        rule.onNodeWithTag(CLIPBOARD_ITEM_TAG_PREFIX + 1).assertIsDisplayed()
        rule.onNodeWithText("hello clipboard").assertIsDisplayed()
        // 元信息行含时间（随设备时区变化）→ 用子串断言
        rule.onNodeWithText("15 字符", substring = true).assertIsDisplayed()
        rule.onNodeWithText("点按粘贴到 PC", substring = true).assertIsDisplayed()
        rule.onNodeWithTag(CLIPBOARD_ITEM_TAG_PREFIX + 1).performClick()
        assertEquals(1L, pasted?.id)
        assertEquals(null, copied) // 点按不再复制到手机
    }

    @Test
    fun 文本条目_长按菜单复制到手机() {
        var copied: ClipboardItem? = null
        var pasted: ClipboardItem? = null
        rule.setContent {
            ClipboardScreen(
                state(items = listOf(textItem())),
                onCopyText = { copied = it }, {}, {}, {},
                onPasteToPc = { pasted = it },
            )
        }
        rule.onNodeWithTag(CLIPBOARD_ITEM_TAG_PREFIX + 1).performTouchInput { longClick() }
        rule.waitForIdle()
        rule.onNodeWithTag(CLIPBOARD_MENU_COPY_TAG_PREFIX + 1).assertIsDisplayed().performClick()
        assertEquals(1L, copied?.id)
        assertEquals(null, pasted) // 长按菜单不触发粘贴
    }

    @Test
    fun 图片条目_渲染尺寸与大小_点按触发快捷粘贴() {
        var pasted: ClipboardItem? = null
        var saved: ClipboardItem? = null
        rule.setContent {
            ClipboardScreen(
                state(items = listOf(imageItem())), {}, onSaveImage = { saved = it }, {}, {},
                onPasteToPc = { pasted = it },
            )
        }
        rule.onNodeWithText("图片 640×480").assertIsDisplayed()
        rule.onNodeWithText("点按粘贴到 PC", substring = true).assertIsDisplayed()
        rule.onNodeWithTag(CLIPBOARD_ITEM_TAG_PREFIX + 2).performClick()
        assertEquals(2L, pasted?.id)
        assertEquals(null, saved)
    }

    @Test
    fun 图片条目_长按菜单保存到相册() {
        var saved: ClipboardItem? = null
        rule.setContent {
            ClipboardScreen(state(items = listOf(imageItem())), {}, onSaveImage = { saved = it }, {}, {})
        }
        rule.onNodeWithTag(CLIPBOARD_ITEM_TAG_PREFIX + 2).performTouchInput { longClick() }
        rule.waitForIdle()
        rule.onNodeWithTag(CLIPBOARD_MENU_SAVE_TAG_PREFIX + 2).assertIsDisplayed().performClick()
        assertEquals(2L, saved?.id)
    }

    @Test
    fun 长按条目_菜单删除() {
        var deleted: ClipboardItem? = null
        rule.setContent {
            ClipboardScreen(state(items = listOf(textItem(5))), {}, {}, onDelete = { deleted = it }, {})
        }
        assertEquals(null, deleted) // 长按只弹菜单，不直接删除
        rule.onNodeWithTag(CLIPBOARD_ITEM_TAG_PREFIX + 5).performTouchInput { longClick() }
        rule.waitForIdle()
        rule.onNodeWithTag(CLIPBOARD_MENU_DELETE_TAG_PREFIX + 5).assertIsDisplayed().performClick()
        assertEquals(5L, deleted?.id)
    }

    @Test
    fun 清空_需二次确认后才回调() {
        var cleared = false
        rule.setContent {
            ClipboardScreen(state(items = listOf(textItem(), imageItem())), {}, {}, {}, onClearAll = { cleared = true })
        }
        rule.onNodeWithTag(CLIPBOARD_CLEAR_TAG).assertIsEnabled().performClick()
        rule.onNodeWithText("清空剪贴板历史？").assertIsDisplayed()
        assertEquals(false, cleared) // 仅打开对话框
        rule.onNodeWithTag(CLIPBOARD_CLEAR_CONFIRM_TAG).performClick()
        assertTrue(cleared)
    }

    @Test
    fun 开关关闭与caps缺失_显示提示行() {
        rule.setContent {
            ClipboardScreen(
                state(items = listOf(textItem()), enabled = false, peerText = false, peerImage = false),
                {}, {}, {}, {},
            )
        }
        rule.onNodeWithText(
            "本机剪贴板同步已关闭（设置页可开启）；PC 未声明剪贴板能力（旧版 Agent）；PC 未声明图片同步（需 Agent ≥ 0.30.0）"
        ).assertIsDisplayed()
    }

    @Test
    fun 全能力可用_不显示任何提示行() {
        rule.setContent {
            ClipboardScreen(state(items = listOf(textItem())), {}, {}, {}, {})
        }
        // 提示行是单个 Text（未声明/已关闭/快捷粘贴降级 都在其中）；全开时这些文本节点不存在
        assertEquals(0, rule.onAllNodesWithText("未声明", substring = true).fetchSemanticsNodes().size)
        assertEquals(0, rule.onAllNodesWithText("已关闭", substring = true).fetchSemanticsNodes().size)
        assertEquals(0, rule.onAllNodesWithText("快捷粘贴不可用", substring = true).fetchSemanticsNodes().size)
        assertEquals(0, rule.onAllNodesWithText("不支持快捷粘贴", substring = true).fetchSemanticsNodes().size)
    }

    @Test
    fun 未连接_显示快捷粘贴不可用提示() {
        rule.setContent {
            ClipboardScreen(state(items = listOf(textItem()), connected = false, peerPaste = false), {}, {}, {}, {})
        }
        rule.onNodeWithText("PC 未连接，快捷粘贴不可用", substring = true).assertIsDisplayed()
    }

    @Test
    fun 旧PC无caps_显示版本不支持提示() {
        rule.setContent {
            ClipboardScreen(state(items = listOf(textItem()), connected = true, peerPaste = false), {}, {}, {}, {})
        }
        rule.onNodeWithText("PC 版本不支持快捷粘贴（需 Agent ≥ 0.31.0", substring = true).assertIsDisplayed()
    }

    @Test
    fun 接收中_显示进度文案() {
        rule.setContent {
            ClipboardScreen(
                state(items = listOf(textItem()), receiving = ClipboardReceiving(bytesDone = 512 * 1024, totalBytes = 1024 * 1024)),
                {}, {}, {}, {},
            )
        }
        rule.onNodeWithText("正在接收图片… 512KB / 1024KB").assertIsDisplayed()
    }

    @Test
    fun 粘贴发送中_显示进度且可取消() {
        var canceled = false
        rule.setContent {
            ClipboardScreen(
                state(
                    items = listOf(imageItem()),
                    pasting = ClipboardPasting(
                        kind = ClipboardItem.Kind.IMAGE,
                        bytesDone = 512 * 1024,
                        totalBytes = 1024 * 1024,
                    ),
                ),
                {}, {}, {}, {},
                onCancelPaste = { canceled = true },
            )
        }
        rule.onNodeWithTag(CLIPBOARD_PASTING_TAG).assertIsDisplayed()
        rule.onNodeWithText("正在发送图片到 PC… 512KB / 1024KB").assertIsDisplayed()
        rule.onNodeWithTag(CLIPBOARD_CANCEL_PASTE_TAG).assertIsEnabled().performClick()
        assertTrue(canceled)
    }

    @Test
    fun 等待PC确认_显示等待文案且无取消按钮() {
        rule.setContent {
            ClipboardScreen(
                state(
                    items = listOf(textItem()),
                    pasting = ClipboardPasting(
                        kind = ClipboardItem.Kind.TEXT,
                        bytesDone = 15,
                        totalBytes = 15,
                        waitingAck = true,
                    ),
                ),
                {}, {}, {}, {},
            )
        }
        rule.onNodeWithText("等待 PC 确认粘贴…").assertIsDisplayed()
        rule.onNodeWithTag(CLIPBOARD_CANCEL_PASTE_TAG).assertDoesNotExist()
    }

    @Test
    fun 搜索_过滤条目并支持清除筛选() {
        rule.setContent {
            ClipboardScreen(
                state(items = listOf(textItem(1, "hello clipboard"), textItem(2, "unrelated entry"))),
                {}, {}, {}, {},
            )
        }
        rule.onNodeWithTag(CLIPBOARD_SEARCH_TAG).performTextInput("hello")
        rule.waitForIdle()
        rule.onNodeWithTag(CLIPBOARD_ITEM_TAG_PREFIX + 1).assertIsDisplayed()
        rule.onNodeWithTag(CLIPBOARD_ITEM_TAG_PREFIX + 2).assertDoesNotExist()

        rule.onNodeWithTag(CLIPBOARD_SEARCH_TAG).performTextInput("zzz")
        rule.waitForIdle()
        rule.onNodeWithText("没有匹配的记录").assertIsDisplayed()
        rule.onNodeWithTag(CLIPBOARD_CLEAR_FILTER_TAG).performClick()
        rule.waitForIdle()
        rule.onNodeWithTag(CLIPBOARD_ITEM_TAG_PREFIX + 1).assertIsDisplayed()
        rule.onNodeWithTag(CLIPBOARD_ITEM_TAG_PREFIX + 2).assertIsDisplayed()
    }

    @Test
    fun 置顶筛选_只显示置顶条目() {
        rule.setContent {
            ClipboardScreen(
                state(items = listOf(textItem(1, "normal"), textItem(2, "pinned").copy(pinned = true))),
                {}, {}, {}, {},
            )
        }
        rule.onNodeWithTag(CLIPBOARD_FILTER_PINNED_TAG).performClick()
        rule.waitForIdle()
        rule.onNodeWithTag(CLIPBOARD_ITEM_TAG_PREFIX + 2).assertIsDisplayed()
        rule.onNodeWithTag(CLIPBOARD_ITEM_TAG_PREFIX + 1).assertDoesNotExist()
    }

    @Test
    fun 图片正文未同步_显示同步中文案() {
        rule.setContent {
            ClipboardScreen(
                state(items = listOf(imageItem().copy(contentReady = false))),
                {}, {}, {}, {},
            )
        }
        rule.onNodeWithText("同步中…", substring = true).assertIsDisplayed()
    }

    @Test
    fun 行内更多按钮_打开菜单并删除() {
        var deleted: ClipboardItem? = null
        rule.setContent {
            ClipboardScreen(
                state(items = listOf(textItem(7))), {}, {}, onDelete = { deleted = it }, {},
            )
        }
        rule.onNodeWithTag(CLIPBOARD_ROW_MENU_TAG_PREFIX + 7).performClick()
        rule.waitForIdle()
        rule.onNodeWithTag(CLIPBOARD_MENU_DELETE_TAG_PREFIX + 7).assertIsDisplayed().performClick()
        assertEquals(7L, deleted?.id)
    }

    @Test
    fun 图片缩略图与大图预览可用() {
        val file = File(
            InstrumentationRegistry.getInstrumentation().targetContext.cacheDir,
            "clipboard-ui-thumb.png",
        )
        Bitmap.createBitmap(64, 48, Bitmap.Config.ARGB_8888).apply {
            eraseColor(android.graphics.Color.RED)
            FileOutputStream(file).use { compress(Bitmap.CompressFormat.PNG, 100, it) }
        }
        val item = imageItem().copy(imagePath = file.absolutePath, contentReady = true)
        rule.setContent {
            ClipboardScreen(state(items = listOf(item)), {}, {}, {}, {})
        }
        rule.waitUntil(3_000) {
            rule.onAllNodesWithContentDescription("剪贴板图片缩略图")
                .fetchSemanticsNodes().isNotEmpty()
        }
        rule.onNodeWithTag(CLIPBOARD_ROW_MENU_TAG_PREFIX + 2).performClick()
        rule.waitForIdle()
        rule.onNodeWithTag(CLIPBOARD_MENU_VIEW_TAG_PREFIX + 2).assertIsDisplayed().performClick()
        rule.onNodeWithTag(CLIPBOARD_IMAGE_PREVIEW_TAG).assertIsDisplayed()
    }

    @Test
    fun PC表_重新同步按钮回调() {
        var synced = false
        rule.setContent {
            ClipboardScreen(
                state(
                    items = listOf(textItem()),
                    selectedTable = com.fennectools.core.protocol.ProtocolConsts.ClipboardTable.TABLE_PC,
                    tablesReady = true,
                ),
                {}, {}, {}, {},
                onResync = { synced = true },
            )
        }
        rule.onNodeWithTag(CLIPBOARD_RESYNC_TAG).performClick()
        assertTrue(synced)
    }
}
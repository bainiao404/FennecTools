package com.simpletouch.feature.clipboard

import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertIsEnabled
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.junit4.createComposeRule
import androidx.compose.ui.test.longClick
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performTouchInput
import androidx.test.ext.junit.runners.AndroidJUnit4
import com.simpletouch.protocol.Capabilities
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith

/**
 * 剪贴板页 UI（0.30.0 androidTest）：空态/文本行点击复制/图片行点击存相册/长按删除/
 * 清空二次确认/caps 门控提示/接收进度。
 */
@RunWith(AndroidJUnit4::class)
class ClipboardScreenTest {

    @get:Rule
    val rule = createComposeRule()

    private val allCaps = Capabilities(textInject = true, clipboard = true, macros = true, consumer = true, clipboardImage = true)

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
    ) = ClipboardUiState(
        items = items,
        receiving = receiving,
        enabled = enabled,
        peerTextSupported = peerText,
        peerImageSupported = peerImage,
    )

    @Test
    fun 空列表_显示空态且清空按钮禁用() {
        rule.setContent {
            ClipboardScreen(state(), {}, {}, {}, {})
        }
        rule.onNodeWithTag(CLIPBOARD_EMPTY_TAG).assertIsDisplayed()
        rule.onNodeWithTag(CLIPBOARD_CLEAR_TAG).assertIsNotEnabled()
        rule.onNodeWithText("暂无内容\n在 PC 上复制文本或图片即可同步到这里").assertIsDisplayed()
    }

    @Test
    fun 文本条目_渲染预览与元信息_点按触发复制() {
        var copied: ClipboardItem? = null
        rule.setContent {
            ClipboardScreen(state(items = listOf(textItem())), onCopyText = { copied = it }, {}, {}, {})
        }
        rule.onNodeWithTag(CLIPBOARD_ITEM_TAG_PREFIX + 1).assertIsDisplayed()
        rule.onNodeWithText("hello clipboard").assertIsDisplayed()
        // 元信息行含时间（随设备时区变化）→ 用子串断言
        rule.onNodeWithText("15 字符", substring = true).assertIsDisplayed()
        rule.onNodeWithText("点按复制", substring = true).assertIsDisplayed()
        rule.onNodeWithTag(CLIPBOARD_ITEM_TAG_PREFIX + 1).performClick()
        assertEquals(1L, copied?.id)
    }

    @Test
    fun 图片条目_渲染尺寸与大小_点按触发保存() {
        var saved: ClipboardItem? = null
        rule.setContent {
            ClipboardScreen(state(items = listOf(imageItem())), {}, onSaveImage = { saved = it }, {}, {})
        }
        rule.onNodeWithText("图片 640×480").assertIsDisplayed()
        rule.onNodeWithText("点按存相册", substring = true).assertIsDisplayed()
        rule.onNodeWithTag(CLIPBOARD_ITEM_TAG_PREFIX + 2).performClick()
        assertEquals(2L, saved?.id)
    }

    @Test
    fun 长按条目_触发删除() {
        var deleted: ClipboardItem? = null
        rule.setContent {
            ClipboardScreen(state(items = listOf(textItem(5))), {}, {}, onDelete = { deleted = it }, {})
        }
        rule.onNodeWithTag(CLIPBOARD_ITEM_TAG_PREFIX + 5).performTouchInput { longClick() }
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
        // 提示行是单个 Text（未声明/已关闭 都在其中）；全开时该文本节点不存在
        assertEquals(0, rule.onAllNodesWithText("未声明", substring = true).fetchSemanticsNodes().size)
        assertEquals(0, rule.onAllNodesWithText("已关闭", substring = true).fetchSemanticsNodes().size)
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
}
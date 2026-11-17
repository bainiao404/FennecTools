package com.simpletouch.feature.workspace

import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.material3.MaterialTheme
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.test.assertIsEnabled
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.junit4.createComposeRule
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performTouchInput
import androidx.test.ext.junit.runners.AndroidJUnit4
import com.simpletouch.protocol.Capabilities
import com.simpletouch.protocol.CustomHotkey
import com.simpletouch.protocol.HotkeyStep
import com.simpletouch.protocol.InputChannel
import com.simpletouch.protocol.InputEvent
import java.util.concurrent.CopyOnWriteArrayList
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith

/**
 * 工作台画布 androidTest（0.10.0）：
 * - 运行态渲染：触摸板槽位按方案几何落位（默认方案=底部全宽）
 * - 按钮点按发送：预置→HotkeyTrigger、自定义→HotkeyKeys；caps 门控灰显不发
 * - 编辑态：拖动按钮 → 草稿几何变化（onDraftChange 回调）
 *
 * 触摸板手势表面以假槽位注入（画布模块不依赖 feature-touchpad，真手势回归在
 * feature/touchpad 的 TouchpadScrollGestureTest + 真机 E2E 覆盖）。
 */
@RunWith(AndroidJUnit4::class)
class WorkspaceScreenTest {

    private class RecordingChannel : InputChannel {
        val events = CopyOnWriteArrayList<InputEvent>()
        override val capabilities = Capabilities(textInject = false, clipboard = false, macros = false, consumer = false)
        override fun send(event: InputEvent) {
            events.add(event)
        }
    }

    private companion object {
        const val FAKE_TP_TAG = "fake_touchpad_slot"
        const val CUSTOM_ID = 77L
        val CAPS_FULL = Capabilities(
            textInject = false, clipboard = false,
            macros = true, consumer = true, customKeys = true,
        )
        val CAPS_NONE = Capabilities(
            textInject = false, clipboard = false,
            macros = false, consumer = false, customKeys = false,
        )
    }

    /** 测试方案：触摸板底部全宽 + 预置「音量+」与自定义两个按钮。 */
    private fun scheme() = LayoutScheme(
        id = 10L, name = "测试", orientation = SchemeOrientation.LANDSCAPE,
        touchpad = LayoutRect(0f, 0.55f, 1f, 0.45f),
        buttons = listOf(
            ButtonWidget(id = 1L, kind = ButtonKind.PRESET, refId = 1L, x = 0.1f, y = 0.1f, w = 0.2f, h = 0.2f),
            ButtonWidget(id = 2L, kind = ButtonKind.CUSTOM, refId = CUSTOM_ID, x = 0.5f, y = 0.1f, w = 0.2f, h = 0.2f),
        ),
    )

    private val customs = listOf(CustomHotkey(CUSTOM_ID, "测试键", listOf(HotkeyStep(0, 0x41))))

    private fun setContent(
        channel: InputChannel,
        caps: Capabilities,
        editing: Boolean = false,
        drafts: CopyOnWriteArrayList<LayoutScheme>? = null,
    ) {
        composeRule.setContent {
            MaterialTheme {
                Box(modifier = Modifier.fillMaxSize().testTag("root")) {
                    WorkspaceScreen(
                        channel = channel,
                        caps = caps,
                        scheme = scheme(),
                        editing = editing,
                        customHotkeys = customs,
                        touchpad = { mod -> Box(modifier = mod.testTag(FAKE_TP_TAG)) },
                        onDraftChange = { drafts?.add(it) },
                        onSave = {},
                        onCancel = {},
                        onSaveAsNew = { true },
                        onEditCustom = {},
                        onCreateCustom = {},
                    )
                }
            }
        }
    }

    @get:Rule
    val composeRule = createComposeRule()

    @Test
    fun runMode_触摸板槽位按默认方案落位底部全宽() {
        setContent(RecordingChannel(), CAPS_FULL)
        val canvas = composeRule.onNodeWithTag(WORKSPACE_CANVAS_TAG).fetchSemanticsNode()
        val tp = composeRule.onNodeWithTag(FAKE_TP_TAG).fetchSemanticsNode()
        assertEquals(
            "触摸板横向覆盖全宽",
            canvas.boundsInRoot.width,
            tp.boundsInRoot.width,
            1f,
        )
        assertTrue(
            "触摸板位于画布下半部（y=0.55）",
            tp.boundsInRoot.top >= canvas.boundsInRoot.height * 0.5f,
        )
    }

    @Test
    fun runMode_点按预置按钮发送HotkeyTrigger_caps门控() {
        val channel = RecordingChannel()
        setContent(channel, CAPS_FULL)
        composeRule.onNodeWithTag(buttonTag(ButtonKind.PRESET, 1L)).assertIsEnabled().performClick()
        assertEquals(1, channel.events.size)
        val event = channel.events[0] as InputEvent.HotkeyTrigger
        assertEquals(1, event.presetId)
    }

    @Test
    fun runMode_点按自定义按钮发送HotkeyKeys() {
        val channel = RecordingChannel()
        setContent(channel, CAPS_FULL)
        composeRule.onNodeWithTag(buttonTag(ButtonKind.CUSTOM, CUSTOM_ID)).performClick()
        val event = channel.events[0] as InputEvent.HotkeyKeys
        assertEquals(listOf(HotkeyStep(0, 0x41)), event.steps)
    }

    @Test
    fun runMode_caps缺失按钮禁用且不发事件() {
        val channel = RecordingChannel()
        setContent(channel, CAPS_NONE)
        composeRule.onNodeWithTag(buttonTag(ButtonKind.PRESET, 1L)).assertIsNotEnabled()
        composeRule.onNodeWithTag(buttonTag(ButtonKind.CUSTOM, CUSTOM_ID)).assertIsNotEnabled()
        composeRule.onNodeWithTag(buttonTag(ButtonKind.PRESET, 1L)).performClick()
        assertEquals(0, channel.events.size)
    }

    @Test
    fun editMode_拖动按钮产生草稿几何变化() {
        val drafts = CopyOnWriteArrayList<LayoutScheme>()
        setContent(RecordingChannel(), CAPS_FULL, editing = true, drafts = drafts)
        composeRule.onNodeWithTag(buttonTag(ButtonKind.CUSTOM, CUSTOM_ID)).performTouchInput {
            down(center)
            moveBy(Offset(300f, 0f))
            moveBy(Offset(300f, 0f))
            up()
        }
        composeRule.waitForIdle()
        val last = drafts.lastOrNull() ?: error("拖动应产生草稿更新")
        val moved = last.findButton(2L) ?: error("草稿应包含被拖动按钮")
        assertTrue(
            "按钮 x 应向右移动（原始 0.5，实际 ${moved.x}）",
            moved.x > 0.5f,
        )
    }
}

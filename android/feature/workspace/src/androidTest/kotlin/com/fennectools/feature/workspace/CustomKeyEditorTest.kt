package com.fennectools.feature.workspace

import com.fennectools.core.workspace.*

import androidx.compose.ui.test.junit4.createComposeRule
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollTo
import androidx.compose.ui.test.performTextInput
import androidx.test.ext.junit.runners.AndroidJUnit4
import com.fennectools.core.designsystem.MiTheme
import com.fennectools.core.protocol.HotkeyStep
import org.junit.Assert.assertEquals
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith

/**
 * 自定义快捷键编辑器 androidTest（0.45.0）：键位目录新增鼠标/滚轮选项、
 * 鼠标步骤清除修饰键、保存为本地保留 VK、键盘/鼠标混排预览。
 */
@RunWith(AndroidJUnit4::class)
class CustomKeyEditorTest {

    @get:Rule
    val composeRule = createComposeRule()

    private fun renderEditor(onSave: (String, List<HotkeyStep>) -> Unit) {
        composeRule.setContent {
            MiTheme {
                HotkeyEditorDialog(
                    initial = null,
                    onDismiss = {},
                    onSave = { label, steps -> onSave(label, steps) },
                )
            }
        }
    }

    @Test
    fun 新建自定义键_键位目录含鼠标与滚轮_选左键清除修饰键并保存保留VK() {
        var saved: Pair<String, List<HotkeyStep>>? = null
        renderEditor { label, steps -> saved = label to steps }

        composeRule.onNodeWithTag(CUSTOM_KEY_NAME_TAG).performTextInput("左键")
        composeRule.onNodeWithTag(CUSTOM_KEY_PICK_BTN_PREFIX + 0).performClick()

        // 键盘组之外新增两组鼠标键位（用 chip tag 精确定位，避开分组标题模糊匹配）
        composeRule.onNodeWithTag(CUSTOM_KEY_VK_CHIP_PREFIX + CustomMouseKeys.LEFT).assertExists()
        composeRule.onNodeWithTag(CUSTOM_KEY_VK_CHIP_PREFIX + CustomMouseKeys.RIGHT).assertExists()
        composeRule.onNodeWithTag(CUSTOM_KEY_VK_CHIP_PREFIX + CustomMouseKeys.MIDDLE).assertExists()
        composeRule.onNodeWithTag(CUSTOM_KEY_VK_CHIP_PREFIX + CustomMouseKeys.WHEEL_UP).assertExists()
        composeRule.onNodeWithTag(CUSTOM_KEY_VK_CHIP_PREFIX + CustomMouseKeys.WHEEL_DOWN).assertExists()

        // 先选修饰键再改选鼠标键：修饰键必须被清除且隐藏
        composeRule.onNodeWithText("Ctrl").performClick()
        composeRule.onNodeWithTag(CUSTOM_KEY_VK_CHIP_PREFIX + CustomMouseKeys.LEFT)
            .performScrollTo()
            .performClick()
        composeRule.onNodeWithText("Ctrl").assertDoesNotExist()
        composeRule.onNodeWithText("鼠标动作：单击 / 一格滚动，不使用修饰键").assertExists()

        composeRule.onNodeWithTag(CUSTOM_KEY_SAVE_TAG).performScrollTo().performClick()
        assertEquals("左键", saved?.first)
        assertEquals(listOf(HotkeyStep(0, CustomMouseKeys.LEFT)), saved?.second)
    }

    @Test
    fun 键盘与鼠标步骤混排_预览按顺序显示且保存有序() {
        var saved: Pair<String, List<HotkeyStep>>? = null
        renderEditor { label, steps -> saved = label to steps }

        composeRule.onNodeWithTag(CUSTOM_KEY_NAME_TAG).performTextInput("混排")
        composeRule.onNodeWithTag(CUSTOM_KEY_PICK_BTN_PREFIX + 0).performClick()
        composeRule.onNodeWithTag(CUSTOM_KEY_VK_CHIP_PREFIX + 0x41).performClick()

        composeRule.onNodeWithText("＋ 添加步骤（1/8）").performScrollTo().performClick()
        // 新步骤自动展开键位目录，直接选鼠标左键
        composeRule.onNodeWithTag(CUSTOM_KEY_VK_CHIP_PREFIX + CustomMouseKeys.LEFT)
            .performScrollTo()
            .performClick()

        composeRule.onNodeWithText("预览：A → 左键").assertExists()

        composeRule.onNodeWithTag(CUSTOM_KEY_SAVE_TAG).performScrollTo().performClick()
        assertEquals("混排", saved?.first)
        assertEquals(
            listOf(HotkeyStep(0, 0x41), HotkeyStep(0, CustomMouseKeys.LEFT)),
            saved?.second,
        )
    }
}
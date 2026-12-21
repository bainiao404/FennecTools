package com.fennectools.feature.audio

import com.fennectools.core.audio.*

import androidx.compose.ui.test.assertCountEquals
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.junit4.createComposeRule
import androidx.compose.ui.test.onAllNodesWithTag
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.test.ext.junit.runners.AndroidJUnit4
import com.fennectools.core.designsystem.MiTheme
import com.fennectools.core.protocol.Capabilities
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith

/**
 * 音频页麦克风区块（0.33.0 androidTest）：caps 降级 / 权限卡与禁用按钮 / ACTIVE 统计与电平 /
 * 音频输出区块零回归（`audio_toggle` 仍在）。
 */
@RunWith(AndroidJUnit4::class)
class MicSectionUiTest {

    @get:Rule
    val rule = createComposeRule()

    private fun caps(mic: Boolean, audio: Boolean = true) = Capabilities(
        textInject = true, clipboard = true, macros = true, consumer = true,
        audio = audio, mic = mic,
    )

    private fun show(
        caps: Capabilities = caps(mic = true),
        micUi: MicUiState = MicUiState(),
        hasPermission: Boolean = true,
        blocked: Boolean = false,
        onRequestPermission: () -> Unit = {},
        onMicToggle: (Boolean) -> Unit = {},
    ) {
        rule.setContent {
            MiTheme {
                AudioStreamScreen(
                    caps = caps,
                    connected = true,
                    ui = AudioUiState(),
                    onToggle = {},
                    micUi = micUi,
                    hasMicPermission = hasPermission,
                    micPermissionBlocked = blocked,
                    onMicToggle = onMicToggle,
                    onRequestMicPermission = onRequestPermission,
                    onOpenMicSettings = {},
                )
            }
        }
    }

    @Test
    fun PC未声明_显示降级卡且无麦克风按钮() {
        show(caps = caps(mic = false))
        rule.onNodeWithText("PC 端未启用麦克风输入").assertIsDisplayed()
        rule.onAllNodesWithTag("mic_toggle").assertCountEquals(0)
        // 音频输出区块零回归
        rule.onNodeWithTag("audio_toggle").assertIsDisplayed()
    }

    @Test
    fun 未授权_显示权限卡且麦克风按钮禁用() {
        var requested = false
        show(hasPermission = false, onRequestPermission = { requested = true })
        rule.onNodeWithTag("mic_permission_card").assertIsDisplayed()
        rule.onNodeWithTag("mic_toggle").assertIsNotEnabled()
        rule.onNodeWithTag("mic_permission_request").performClick()
        assertTrue(requested)
    }

    @Test
    fun 永久拒绝_显示去设置文案() {
        show(hasPermission = false, blocked = true)
        rule.onNodeWithText("麦克风权限已被拒绝").assertIsDisplayed()
        rule.onNodeWithText("去系统设置").assertIsDisplayed()
    }

    @Test
    fun ACTIVE_显示上行统计与电平_按钮为停止() {
        show(
            micUi = MicUiState(
                phase = MicPhase.ACTIVE,
                cfg = MicCfgInfo(codec = 1, sampleRate = 48000, channels = 1, bitrateKbps = 48, ascBytes = 2),
                framesSent = 47,
                bytesSent = 6000,
                frameRate = 47,
                bufferedMs = 100,
                levelPercent = 42,
            ),
        )
        rule.onNodeWithText("停止麦克风").assertIsDisplayed()
        rule.onNodeWithText("上行状态").assertIsDisplayed()
        rule.onNodeWithText("AAC-LC · 48000Hz · 1 声道 · 48kbps").assertIsDisplayed()
        rule.onNodeWithTag("mic_level").assertIsDisplayed()
        rule.onNodeWithText("输入电平 42%").assertIsDisplayed()
    }

    @Test
    fun FAILED_显示PC冲突原因与重试按钮() {
        show(
            micUi = MicUiState(
                phase = MicPhase.FAILED,
                message = "端点冲突：PC 正把系统声音写入同一虚拟声卡（回环风险）。请切换音频模式或改用另一张虚拟声卡",
            ),
        )
        rule.onNodeWithText("重试").assertIsDisplayed()
        rule.onNodeWithText("麦克风提示").assertIsDisplayed()
    }
}
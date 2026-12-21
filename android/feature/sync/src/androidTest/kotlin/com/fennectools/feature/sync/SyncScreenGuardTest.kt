package com.fennectools.feature.sync

import com.fennectools.core.sync.*

import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.junit4.createComposeRule
import androidx.compose.ui.test.onNodeWithText
import androidx.test.ext.junit.runners.AndroidJUnit4
import com.fennectools.core.designsystem.MiTheme
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith

/**
 * 0.41.0 删除保护 UI：确认对话框结构 + 阈值 chips。
 *
 * 点击绑定由真机验收驱动用例覆盖（无障碍 ACTION_CLICK 点「确认本次删除」后手机文件被删除）；
 * 本机注入点击在对话框窗口存在坐标偏移，故这里只做结构/可见性断言。
 */
@RunWith(AndroidJUnit4::class)
class SyncScreenGuardTest {
    @get:Rule
    val compose = createComposeRule()

    private fun state(waitingConfirm: Boolean = true) = SyncUiState(
        profiles = listOf(
            SyncProfileItem(
                id = "p1", rootId = "r1", rootName = "文档", treeUri = "content://tree/x",
                lanAuto = true, btSync = false, deleteGuard = true, deleteThreshold = 100,
                keepConflictCopy = false, lastSyncAt = 0, lastResult = 0, lastError = "",
            ),
        ),
        status = SyncStatusItem(
            profileId = "p1", phase = "等待删除确认", message = "将删除 2 项",
            done = 0, total = 0, deleteCount = 2, waitingConfirm = waitingConfirm,
        ),
        rootOptions = emptyList(),
        connected = true,
        linkKind = "LAN",
        peerSupportsSync = true,
    )

    private fun render(waitingConfirm: Boolean = true) {
        compose.setContent {
            MiTheme {
                SyncScreen(
                    state = state(waitingConfirm),
                    onSyncNow = {},
                    onCancel = {},
                    onConfirmDeletes = {},
                    onSkipDeletes = {},
                    onUpdateProfile = {},
                    onRemoveProfile = {},
                    onAddProfile = { _, _, _, _, _, _, _, _ -> },
                    onShowConflicts = {},
                )
            }
        }
    }

    @Test
    fun guardDialogShowsBothChoices() {
        render()
        compose.onNodeWithText("确认批量删除").assertIsDisplayed()
        compose.onNodeWithText("确认本次删除").assertIsDisplayed()
        compose.onNodeWithText("跳过删除").assertIsDisplayed()
    }

    @Test
    fun thresholdChipsShowForGuardProfile() {
        render(waitingConfirm = false)
        compose.onNodeWithText("100 项").assertIsDisplayed()
        compose.onNodeWithText("500 项").assertIsDisplayed()
        compose.onNodeWithText("1000 项").assertIsDisplayed()
    }
}

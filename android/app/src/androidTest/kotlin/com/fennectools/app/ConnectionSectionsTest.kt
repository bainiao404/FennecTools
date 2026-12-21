package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.test.assertCountEquals
import androidx.compose.ui.test.assertIsEnabled
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.isToggleable
import androidx.compose.ui.test.junit4.createComposeRule
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.unit.dp
import androidx.test.ext.junit.runners.AndroidJUnit4
import com.fennectools.core.designsystem.MiTheme
import com.fennectools.core.transport.LinkKind
import org.junit.Assert.assertEquals
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith

/**
 * S4：连接页区块 Compose 状态矩阵。
 *
 * 覆盖拆分后的纯展示区块：Hero（未监听/监听/已连接 × 蓝牙/局域网）、
 * 快捷入口门控与回调、运行日志空态/填充。LanCard/弹层依赖真实控制器，留待端口化后覆盖。
 */
@RunWith(AndroidJUnit4::class)
class ConnectionSectionsTest {

    @get:Rule
    val composeRule = createComposeRule()

    private fun setContent(content: @Composable () -> Unit) {
        composeRule.setContent { MiTheme(darkTheme = false) { content() } }
    }

    @Test
    fun hero_disconnected_showsStartAction() {
        var starts = 0
        setContent {
            ConnectionHeroCard(
                statusText = "监听中…等待 PC 连接",
                listening = false,
                connected = false,
                connectedAtMs = null,
                transport = null,
                onStart = { starts++ },
                onStop = {},
            )
        }
        composeRule.onNodeWithText("FennecTools").assertExists()
        composeRule.onNodeWithText("监听中…等待 PC 连接").assertExists()
        composeRule.onNodeWithText("启动监听").assertIsEnabled().performClick()
        assertEquals(1, starts)
    }

    @Test
    fun hero_listening_showsStopAction() {
        var stops = 0
        setContent {
            ConnectionHeroCard(
                statusText = "监听中…等待 PC 连接",
                listening = true,
                connected = false,
                connectedAtMs = null,
                transport = null,
                onStart = {},
                onStop = { stops++ },
            )
        }
        composeRule.onNodeWithText("停止监听").assertIsEnabled().performClick()
        assertEquals(1, stops)
    }

    @Test
    fun hero_connectedBluetooth_rendersDeviceAndDuration() {
        setContent {
            ConnectionHeroCard(
                statusText = "已连接: DESKTOP-BOA23BV",
                listening = true,
                connected = true,
                // null 避免测试时钟推进无限计时循环；时长归零展示
                connectedAtMs = null,
                transport = LinkKind.BLUETOOTH,
                onStart = {},
                onStop = {},
            )
        }
        composeRule.onNodeWithText("DESKTOP-BOA23BV").assertExists()
        composeRule.onNodeWithText("已连接 00:00:00 · 蓝牙").assertExists()
        composeRule.onNodeWithText("停止监听").assertExists()
    }

    @Test
    fun hero_connectedLan_rendersLanChannel() {
        setContent {
            ConnectionHeroCard(
                statusText = "已连接: DESKTOP-BOA23BV",
                listening = true,
                connected = true,
                connectedAtMs = null,
                transport = LinkKind.LAN,
                onStart = {},
                onStop = {},
            )
        }
        composeRule.onNodeWithText("已连接 00:00:00 · 局域网").assertExists()
    }

    @Test
    fun quickEntries_disabledUntilConnected_andRoutesClicks() {
        var touchpadClicks = 0
        var textClicks = 0
        var messageClicks = 0
        setContent {
            QuickEntriesCard(
                touchpadEnabled = false,
                textEnabled = false,
                messagesEnabled = true,
                onOpenTouchpad = { touchpadClicks++ },
                onOpenText = { textClicks++ },
                onOpenMessages = { messageClicks++ },
            )
        }
        composeRule.onNodeWithText("触摸板").assertIsNotEnabled()
        composeRule.onNodeWithText("文本").assertIsNotEnabled()
        composeRule.onNodeWithText("消息").assertIsEnabled().performClick()
        composeRule.onAllNodesWithText("连接后可用").assertCountEquals(2)
        assertEquals(0, touchpadClicks)
        assertEquals(0, textClicks)
        assertEquals(1, messageClicks)
    }

    @Test
    fun runLog_empty_showsPlaceholder() {
        setContent {
            RunLogCard(
                logs = emptyList(),
                modifier = Modifier.fillMaxWidth().height(220.dp),
            )
        }
        composeRule.onNodeWithText("运行日志").assertExists()
        composeRule.onNodeWithText("共 0 条").assertExists()
        composeRule.onNodeWithText("暂无日志").assertExists()
    }

    @Test
    fun runLog_populated_rendersEntriesAndCount() {
        setContent {
            RunLogCard(
                logs = listOf(
                    "07:00:01  监听启动",
                    "07:00:02  连接断开: read return: -1",
                    "07:00:03  附件传输中止: 连接断开",
                ),
                modifier = Modifier.fillMaxWidth().height(220.dp),
            )
        }
        composeRule.onNodeWithText("共 3 条").assertExists()
        composeRule.onNodeWithText("监听启动").assertExists()
        composeRule.onNodeWithText("附件传输中止: 连接断开").assertExists()
        composeRule.onNodeWithText("暂无日志").assertDoesNotExist()
    }

    @Test
    fun lanCard_noPairs_showsPairActionsAndFirstHint() {
        var pairOpened = 0
        var discoveryOpened = 0
        var toggled: Boolean? = null
        setContent {
            LanCard(
                state = LanCardUiState(
                    pcName = null,
                    endpoint = null,
                    enabled = true,
                    pairing = false,
                    connecting = false,
                    transport = null,
                    pairCount = 0,
                    error = null,
                ),
                actions = object : LanCardActions {
                    override fun onToggleEnabled(enabled: Boolean) {
                        toggled = enabled
                    }

                    override fun onOpenPairing() {
                        pairOpened++
                    }

                    override fun onOpenDiscovery() {
                        discoveryOpened++
                    }

                    override fun onOpenManage() = Unit
                    override fun onConnect() = Unit
                },
            )
        }
        composeRule.onNodeWithText("局域网直连").assertExists()
        composeRule.onNodeWithText("未配对").assertExists()
        composeRule.onNodeWithText("发现附近 PC").assertIsEnabled().performClick()
        composeRule.onNodeWithText("配对新 PC").assertIsEnabled().performClick()
        composeRule.onNodeWithText("首次配对", substring = true).assertExists()
        composeRule.onNode(isToggleable()).performClick()
        assertEquals(1, pairOpened)
        assertEquals(1, discoveryOpened)
        assertEquals(false, toggled)
        composeRule.onNodeWithText("管理 0 台").assertDoesNotExist()
    }

    @Test
    fun lanCard_pairedOnBluetooth_showsManageAndSwitchAction() {
        var connectClicks = 0
        setContent {
            LanCard(
                state = LanCardUiState(
                    pcName = "工作站",
                    endpoint = "192.168.1.20:47821",
                    enabled = true,
                    pairing = false,
                    connecting = false,
                    transport = LinkKind.BLUETOOTH,
                    pairCount = 2,
                    error = null,
                ),
                actions = object : LanCardActions {
                    override fun onToggleEnabled(enabled: Boolean) = Unit
                    override fun onOpenPairing() = Unit
                    override fun onOpenDiscovery() = Unit
                    override fun onOpenManage() = Unit
                    override fun onConnect() {
                        connectClicks++
                    }
                },
            )
        }
        composeRule.onNodeWithText("管理 2 台").assertIsEnabled().performClick()
        composeRule.onNodeWithText("已连接 · 蓝牙").assertExists()
        composeRule.onNodeWithText("切换到局域网").assertIsEnabled().performClick()
        assertEquals(1, connectClicks)
    }

    @Test
    fun lanCard_connecting_showsProgressAndDisablesPairing() {
        setContent {
            LanCard(
                state = LanCardUiState(
                    pcName = "工作站",
                    endpoint = null,
                    enabled = true,
                    pairing = false,
                    connecting = true,
                    transport = null,
                    pairCount = 2,
                    error = null,
                ),
                actions = object : LanCardActions {
                    override fun onToggleEnabled(enabled: Boolean) = Unit
                    override fun onOpenPairing() = Unit
                    override fun onOpenDiscovery() = Unit
                    override fun onOpenManage() = Unit
                    override fun onConnect() = Unit
                },
            )
        }
        composeRule.onNodeWithText("正在连接…").assertExists()
        composeRule.onNodeWithText("配对新 PC").assertDoesNotExist()
        composeRule.onNodeWithText("发现附近 PC").assertDoesNotExist()
        composeRule.onNodeWithText("管理 2 台").assertIsNotEnabled()
        composeRule.onNodeWithText("已连接 · 蓝牙").assertDoesNotExist()
    }

    @Test
    fun lanCard_pairingAndError_rendersBothStates() {
        setContent {
            LanCard(
                state = LanCardUiState(
                    pcName = "工作站",
                    endpoint = null,
                    enabled = true,
                    pairing = true,
                    connecting = false,
                    transport = null,
                    pairCount = 1,
                    error = "配对码错误",
                ),
                actions = object : LanCardActions {
                    override fun onToggleEnabled(enabled: Boolean) = Unit
                    override fun onOpenPairing() = Unit
                    override fun onOpenDiscovery() = Unit
                    override fun onOpenManage() = Unit
                    override fun onConnect() = Unit
                },
            )
        }
        composeRule.onNodeWithText("正在配对…").assertExists()
        composeRule.onNodeWithText("配对码错误").assertExists()
        composeRule.onNodeWithText("管理 1 台").assertIsNotEnabled()
    }

    @Test
    fun lanCard_connectedLan_showsChannelWithoutSwitchAction() {
        setContent {
            LanCard(
                state = LanCardUiState(
                    pcName = "工作站",
                    endpoint = "192.168.1.20:47821",
                    enabled = true,
                    pairing = false,
                    connecting = false,
                    transport = LinkKind.LAN,
                    pairCount = 1,
                    error = null,
                ),
                actions = object : LanCardActions {
                    override fun onToggleEnabled(enabled: Boolean) = Unit
                    override fun onOpenPairing() = Unit
                    override fun onOpenDiscovery() = Unit
                    override fun onOpenManage() = Unit
                    override fun onConnect() = Unit
                },
            )
        }
        composeRule.onNodeWithText("已连接 · 局域网").assertExists()
        composeRule.onNodeWithText("切换到局域网").assertDoesNotExist()
        composeRule.onNodeWithText("连接已配对 PC").assertDoesNotExist()
        composeRule.onNodeWithText("发现附近 PC").assertExists()
        composeRule.onNodeWithText("配对新 PC").assertExists()
    }

    @Test
    fun lanCard_disabled_hidesActionsButKeepsManage() {
        var toggled: Boolean? = null
        setContent {
            LanCard(
                state = LanCardUiState(
                    pcName = "工作站",
                    endpoint = null,
                    enabled = false,
                    pairing = false,
                    connecting = false,
                    transport = null,
                    pairCount = 1,
                    error = null,
                ),
                actions = object : LanCardActions {
                    override fun onToggleEnabled(enabled: Boolean) {
                        toggled = enabled
                    }

                    override fun onOpenPairing() = Unit
                    override fun onOpenDiscovery() = Unit
                    override fun onOpenManage() = Unit
                    override fun onConnect() = Unit
                },
            )
        }
        composeRule.onNodeWithText("已关闭").assertExists()
        composeRule.onNodeWithText("开启后可发现并连接 PC").assertExists()
        composeRule.onNodeWithText("连接已配对 PC").assertDoesNotExist()
        composeRule.onNodeWithText("发现附近 PC").assertDoesNotExist()
        composeRule.onNodeWithText("配对新 PC").assertDoesNotExist()
        composeRule.onNodeWithText("管理 1 台").assertIsEnabled()
        composeRule.onNode(isToggleable()).performClick()
        assertEquals(true, toggled)
    }

    @Test
    fun lanCard_pairedDisconnected_showsPrimaryConnectAndNotice() {
        var connects = 0
        setContent {
            LanCard(
                state = LanCardUiState(
                    pcName = "工作站",
                    endpoint = "192.168.1.20:47821",
                    enabled = true,
                    pairing = false,
                    connecting = false,
                    transport = null,
                    pairCount = 1,
                    error = null,
                    notice = "PC 未监听",
                ),
                actions = object : LanCardActions {
                    override fun onToggleEnabled(enabled: Boolean) = Unit
                    override fun onOpenPairing() = Unit
                    override fun onOpenDiscovery() = Unit
                    override fun onOpenManage() = Unit
                    override fun onConnect() {
                        connects++
                    }
                },
            )
        }
        composeRule.onNodeWithText("未连接").assertExists()
        composeRule.onNodeWithText("工作站 · 192.168.1.20:47821").assertExists()
        composeRule.onNodeWithText("PC 未监听").assertExists()
        composeRule.onNodeWithText("连接已配对 PC").assertIsEnabled().performClick()
        composeRule.onNodeWithText("管理 1 台").assertExists()
        assertEquals(1, connects)
    }

    /** 整页测试用动作记录器（ConnectionPageActions 九个回调）。 */
    private class FakeConnectionActions : ConnectionPageActions {
        var starts = 0
        var stops = 0
        var touchpad = 0
        var text = 0
        var messages = 0
        var toggled: Boolean? = null
        var pairOpens = 0
        var discoveryOpens = 0
        var manageOpens = 0
        var connects = 0

        override fun onStart() {
            starts++
        }

        override fun onStop() {
            stops++
        }

        override fun onOpenTouchpad() {
            touchpad++
        }

        override fun onOpenText() {
            text++
        }

        override fun onOpenMessages() {
            messages++
        }

        override fun onToggleEnabled(enabled: Boolean) {
            toggled = enabled
        }

        override fun onOpenPairing() {
            pairOpens++
        }

        override fun onOpenDiscovery() {
            discoveryOpens++
        }

        override fun onOpenManage() {
            manageOpens++
        }

        override fun onConnect() {
            connects++
        }
    }

    @Test
    fun connectionScreen_disconnected_rendersAllSectionsAndGates() {
        val actions = FakeConnectionActions()
        setContent {
            ConnectionScreen(
                state = ConnectionPageUiState(
                    statusText = "监听中…等待 PC 连接",
                    listening = false,
                    connected = false,
                    connectedAtMs = null,
                    transport = null,
                    logs = listOf("07:00:01  监听启动"),
                    touchpadEnabled = false,
                    textEnabled = false,
                    messagesEnabled = true,
                    lan = LanCardUiState(
                        pcName = null,
                        endpoint = null,
                        enabled = true,
                        pairing = false,
                        connecting = false,
                        transport = null,
                        pairCount = 0,
                        error = null,
                    ),
                ),
                actions = actions,
            )
        }
        composeRule.onNodeWithText("启动监听").assertIsEnabled().performClick()
        composeRule.onNodeWithText("局域网直连").assertExists()
        composeRule.onNodeWithText("配对新 PC").assertIsEnabled()
        composeRule.onNodeWithText("触摸板").assertIsNotEnabled()
        composeRule.onNodeWithText("文本").assertIsNotEnabled()
        composeRule.onNodeWithText("消息").assertIsEnabled().performClick()
        composeRule.onNodeWithText("运行日志").assertExists()
        composeRule.onNodeWithText("共 1 条").assertExists()
        composeRule.onNodeWithText("监听启动").assertExists()
        assertEquals(1, actions.starts)
        assertEquals(1, actions.messages)
    }

    @Test
    fun connectionScreen_connected_rendersEnabledEntriesAndLanManage() {
        val actions = FakeConnectionActions()
        setContent {
            ConnectionScreen(
                state = ConnectionPageUiState(
                    statusText = "已连接: DESKTOP-BOA23BV",
                    listening = true,
                    connected = true,
                    connectedAtMs = null,
                    transport = LinkKind.BLUETOOTH,
                    logs = emptyList(),
                    touchpadEnabled = true,
                    textEnabled = true,
                    messagesEnabled = true,
                    lan = LanCardUiState(
                        pcName = "工作站",
                        endpoint = "192.168.98.155:47821",
                        enabled = true,
                        pairing = false,
                        connecting = false,
                        transport = LinkKind.BLUETOOTH,
                        pairCount = 1,
                        error = null,
                    ),
                ),
                actions = actions,
            )
        }
        composeRule.onNodeWithText("DESKTOP-BOA23BV").assertExists()
        composeRule.onNodeWithText("已连接 00:00:00 · 蓝牙").assertExists()
        composeRule.onNodeWithText("停止监听").assertIsEnabled().performClick()
        composeRule.onNodeWithText("触摸板").assertIsEnabled().performClick()
        composeRule.onNodeWithText("文本").assertIsEnabled().performClick()
        composeRule.onNodeWithText("管理 1 台").assertIsEnabled().performClick()
        composeRule.onNodeWithText("暂无日志").assertExists()
        assertEquals(1, actions.stops)
        assertEquals(1, actions.touchpad)
        assertEquals(1, actions.text)
        assertEquals(1, actions.manageOpens)
    }
}

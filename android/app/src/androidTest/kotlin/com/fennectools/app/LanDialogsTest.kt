package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import androidx.compose.runtime.Composable
import androidx.compose.ui.test.assertIsEnabled
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.junit4.createComposeRule
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performTextInput
import androidx.test.ext.junit.runners.AndroidJUnit4
import com.fennectools.core.designsystem.MiTheme
import com.fennectools.core.net.LanDiscoveredPc
import com.fennectools.core.protocol.ProtocolConsts
import com.fennectools.core.transport.LinkKind
import org.junit.Assert.assertEquals
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith

/**
 * S4：LAN 配对/发现/管理弹层状态矩阵（纯展示 + fake 动作）。
 *
 * 覆盖表单预填/提交、进行中禁用、错误回显；发现列表的空/扫描/已配对/未配对/
 * 需重新配对/局域网已连接；管理列表的空态/状态行/连接与忘记回调。
 */
@RunWith(AndroidJUnit4::class)
class LanDialogsTest {

    @get:Rule
    val composeRule = createComposeRule()

    private fun setContent(content: @Composable () -> Unit) {
        composeRule.setContent { MiTheme(darkTheme = false) { content() } }
    }

    private fun hexId(n: Int): String = "%032x".format(n)

    private fun pair(n: Int, name: String = "PC-$n", transport: String = "lan"): LanPair =
        LanPair(
            pcId = hexId(n),
            name = name,
            addresses = listOf("192.168.98.15$n"),
            port = 47821,
            token = ByteArray(32) { n.toByte() },
            lastTransport = transport,
            lastUsedAt = n.toLong(),
        )

    private fun discovered(
        n: Int,
        listening: Boolean = true,
        pairingEnabled: Boolean = true,
    ): LanDiscoveredPc = LanDiscoveredPc(
        pcId = hexId(n),
        name = "DESKTOP-$n",
        address = "192.168.98.15$n",
        port = 47821,
        flags = (if (listening) ProtocolConsts.Lan.FLAG_LISTENING else 0) or
            (if (pairingEnabled) ProtocolConsts.Lan.FLAG_PAIRING_ENABLED else 0),
    )

    @Test
    fun pairContent_prefillsEndpointAndSubmitsParsedValues() {
        var host: String? = null
        var port: Int? = null
        var code: String? = null
        setContent {
            PairLanPcDialogContent(
                state = PairLanPcUiState(
                    initialAddress = "192.168.1.20:47821",
                    initialPort = "47821",
                    pairing = false,
                    error = null,
                ),
                onPair = { h, p, c ->
                    host = h
                    port = p
                    code = c
                },
                onDismiss = {},
            )
        }
        composeRule.onNodeWithTag("lan_pair_code").performTextInput("ABC123")
        composeRule.onNodeWithTag("lan_pair_confirm").assertIsEnabled().performClick()
        assertEquals("192.168.1.20", host)
        assertEquals(47821, port)
        assertEquals("ABC123", code)
    }

    @Test
    fun pairContent_pairingDisablesFormAndShowsProgress() {
        setContent {
            PairLanPcDialogContent(
                state = PairLanPcUiState(
                    initialAddress = "192.168.1.20",
                    initialPort = "47821",
                    pairing = true,
                    error = null,
                ),
                onPair = { _, _, _ -> },
                onDismiss = {},
            )
        }
        composeRule.onNodeWithText("正在验证配对码…").assertExists()
        composeRule.onNodeWithTag("lan_pair_confirm").assertIsNotEnabled()
        composeRule.onNodeWithTag("lan_pair_address").assertIsNotEnabled()
        composeRule.onNodeWithTag("lan_pair_code").assertIsNotEnabled()
    }

    @Test
    fun pairContent_errorIsRendered() {
        setContent {
            PairLanPcDialogContent(
                state = PairLanPcUiState(
                    initialAddress = "",
                    initialPort = "47821",
                    pairing = false,
                    error = "配对码错误",
                ),
                onPair = { _, _, _ -> },
                onDismiss = {},
            )
        }
        composeRule.onNodeWithText("配对码错误").assertExists()
    }

    private fun setDiscovery(
        state: LanDiscoveryUiState,
        actions: LanDiscoveryActions,
    ) {
        setContent {
            DiscoverySheetContent(state = state, actions = actions, onDismiss = {})
        }
    }

    private class FakeDiscoveryActions : LanDiscoveryActions {
        var scans = 0
        var connectedPair: LanPair? = null
        var pairRequest: LanDiscoveredPc? = null

        override fun onScan() {
            scans++
        }

        override fun onConnect(pair: LanPair) {
            connectedPair = pair
        }

        override fun onPairRequested(result: LanDiscoveredPc) {
            pairRequest = result
        }
    }

    @Test
    fun discovery_emptyWithoutScanning_showsEmptyState() {
        setDiscovery(
            state = LanDiscoveryUiState(
                results = emptyList(),
                scanning = false,
                connecting = false,
                error = null,
                pairs = emptyList(),
                repair = emptySet(),
                transport = null,
            ),
            actions = FakeDiscoveryActions(),
        )
        composeRule.onNodeWithText("未发现 PC").assertExists()
        composeRule.onNodeWithText("正在扫描局域网…").assertDoesNotExist()
    }

    @Test
    fun discovery_scanning_showsProgressAndHidesEmptyState() {
        setDiscovery(
            state = LanDiscoveryUiState(
                results = emptyList(),
                scanning = true,
                connecting = false,
                error = null,
                pairs = emptyList(),
                repair = emptySet(),
                transport = null,
            ),
            actions = FakeDiscoveryActions(),
        )
        composeRule.onNodeWithText("正在扫描局域网…").assertExists()
        composeRule.onNodeWithText("未发现 PC").assertDoesNotExist()
    }

    @Test
    fun discovery_pairedResult_connectsToSavedPair() {
        val actions = FakeDiscoveryActions()
        val saved = pair(5)
        setDiscovery(
            state = LanDiscoveryUiState(
                results = listOf(discovered(5)),
                scanning = false,
                connecting = false,
                error = null,
                pairs = listOf(saved),
                repair = emptySet(),
                transport = LinkKind.BLUETOOTH,
            ),
            actions = actions,
        )
        composeRule.onNodeWithText("连接").assertIsEnabled().performClick()
        assertEquals(saved.pcId, actions.connectedPair?.pcId)
    }

    @Test
    fun discovery_unpairedResult_requestsPairing() {
        val actions = FakeDiscoveryActions()
        setDiscovery(
            state = LanDiscoveryUiState(
                results = listOf(discovered(6)),
                scanning = false,
                connecting = false,
                error = null,
                pairs = emptyList(),
                repair = emptySet(),
                transport = null,
            ),
            actions = actions,
        )
        composeRule.onNodeWithText("配对").assertIsEnabled().performClick()
        assertEquals(hexId(6), actions.pairRequest?.pcId)
    }

    @Test
    fun discovery_repairResult_showsRepairAndRequestsPairing() {
        val actions = FakeDiscoveryActions()
        val saved = pair(7)
        setDiscovery(
            state = LanDiscoveryUiState(
                results = listOf(discovered(7)),
                scanning = false,
                connecting = false,
                error = null,
                pairs = listOf(saved),
                repair = setOf(saved.pcId),
                transport = null,
            ),
            actions = actions,
        )
        composeRule.onNodeWithText("PC 已无此配对").assertExists()
        composeRule.onNodeWithText("重新配对").assertIsEnabled().performClick()
        assertEquals(saved.pcId, actions.pairRequest?.pcId)
    }

    @Test
    fun discovery_connectedLan_showsConnectedLabel() {
        setDiscovery(
            state = LanDiscoveryUiState(
                results = listOf(discovered(8)),
                scanning = false,
                connecting = false,
                error = null,
                pairs = listOf(pair(8)),
                repair = emptySet(),
                transport = LinkKind.LAN,
            ),
            actions = FakeDiscoveryActions(),
        )
        composeRule.onNodeWithText("已连接").assertExists()
        composeRule.onNodeWithText("连接").assertDoesNotExist()
        composeRule.onNodeWithText("配对").assertDoesNotExist()
    }

    private class FakePairsActions : LanPairsActions {
        var connected: LanPair? = null
        var forgotten: String? = null

        override fun onConnect(pair: LanPair) {
            connected = pair
        }

        override fun onForget(pcId: String) {
            forgotten = pcId
        }
    }

    @Test
    fun manage_empty_showsNoPairsHint() {
        setContent {
            ManageLanPairsDialogContent(
                state = LanPairsUiState(emptyList(), emptySet(), connecting = false),
                actions = FakePairsActions(),
                onDismiss = {},
            )
        }
        composeRule.onNodeWithText("尚未配对任何 PC").assertExists()
    }

    @Test
    fun manage_pairs_renderStatusAndActions() {
        val actions = FakePairsActions()
        val first = pair(1, name = "工作站", transport = "bt")
        val second = pair(2, name = "客厅 PC", transport = "lan")
        setContent {
            ManageLanPairsDialogContent(
                state = LanPairsUiState(
                    pairs = listOf(first, second),
                    repair = setOf(first.pcId),
                    connecting = false,
                ),
                actions = actions,
                onDismiss = {},
            )
        }
        composeRule.onNodeWithText("工作站").assertExists()
        composeRule.onNodeWithText("客厅 PC").assertExists()
        composeRule.onNodeWithText("上次：蓝牙", substring = true).assertExists()
        composeRule.onNodeWithText("上次：局域网", substring = true).assertExists()
        composeRule.onNodeWithText("需重新配对", substring = true).assertExists()

        composeRule.onAllNodesWithText("连接")[0].assertIsEnabled().performClick()
        assertEquals(first.pcId, actions.connected?.pcId)
        composeRule.onAllNodesWithText("忘记")[0].performClick()
        assertEquals(first.pcId, actions.forgotten)
    }

    @Test
    fun manage_connecting_disablesConnectButtons() {
        setContent {
            ManageLanPairsDialogContent(
                state = LanPairsUiState(
                    pairs = listOf(pair(1), pair(2)),
                    repair = emptySet(),
                    connecting = true,
                ),
                actions = FakePairsActions(),
                onDismiss = {},
            )
        }
        composeRule.onAllNodesWithText("连接")[0].assertIsNotEnabled()
        composeRule.onAllNodesWithText("连接")[1].assertIsNotEnabled()
    }
}

package com.simpletouch.app

import android.widget.Toast
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.platform.LocalContext
import com.simpletouch.protocol.ProtocolConsts
import com.simpletouch.transport.LinkKind

/**
 * S4：连接页宿主（控制器 → 纯状态/动作适配）。
 *
 * 读取 Session/Settings/Lan 的 Compose 状态组装 [ConnectionPageUiState]；
 * 局域网卡动作中的 Toast 与配对/发现/管理弹层在此收口；
 * 展示层 [ConnectionScreen] 不依赖任何控制器。
 */
@Composable
internal fun ConnectionPage(
    session: SessionController,
    settings: SettingsStore,
    lan: LanController,
    start: () -> Unit,
    stop: () -> Unit,
    touchpadEnabled: Boolean,
    textEnabled: Boolean,
    messagesEnabled: Boolean,
    openTouchpad: () -> Unit,
    openText: () -> Unit,
    openMessages: () -> Unit,
) {
    val context = LocalContext.current
    val transport = session.transport.value
    val info = lan.info.value
    val pairs = lan.pairs
    val pairing = lan.pairing.value
    val connecting = lan.connecting.value
    val lanListening = info != null &&
        info.flags and ProtocolConsts.Lan.FLAG_LISTENING != 0
    val endpoint: String? = info?.let { current ->
        current.addresses.firstOrNull()?.let { "$it:${current.port}" }
    } ?: pairs.firstOrNull()?.let { pair ->
        pair.addresses.firstOrNull()?.let { "$it:${pair.port}" }
    }
    val lanSubtitle = buildString {
        append(lan.status.value)
        if (transport == LinkKind.LAN) append(" · 当前通道局域网")
        if (endpoint != null) append(" · ").append(endpoint)
    }
    var showPair by remember { mutableStateOf(false) }
    var showManage by remember { mutableStateOf(false) }
    var showDiscovery by remember { mutableStateOf(false) }

    ConnectionScreen(
        state = ConnectionPageUiState(
            statusText = session.status.value,
            listening = session.listening.value,
            connected = session.channel.value != null,
            connectedAtMs = session.connectedAtMs.value,
            transport = transport,
            logs = session.logs,
            touchpadEnabled = touchpadEnabled,
            textEnabled = textEnabled,
            messagesEnabled = messagesEnabled,
            lan = LanCardUiState(
                subtitle = lanSubtitle,
                enabled = settings.lanClientEnabled,
                pairing = pairing,
                connecting = connecting,
                transport = transport,
                pairCount = pairs.size,
                error = lan.error.value,
                showFirstPairHint = info == null && pairs.isEmpty(),
            ),
        ),
        actions = object : ConnectionPageActions {
            override fun onStart() = start()

            override fun onStop() = stop()

            override fun onOpenTouchpad() = openTouchpad()

            override fun onOpenText() = openText()

            override fun onOpenMessages() = openMessages()

            override fun onToggleEnabled(enabled: Boolean) =
                settings.updateLanClientEnabled(enabled)

            override fun onOpenPairing() {
                if (info != null && !lanListening) {
                    Toast.makeText(context, "PC 未启用局域网服务", Toast.LENGTH_SHORT).show()
                } else {
                    lan.requestInfo()
                    showPair = true
                }
            }

            override fun onOpenDiscovery() {
                showDiscovery = true
            }

            override fun onOpenManage() {
                showManage = true
            }

            override fun onConnect() {
                lan.connect(manual = true) { ok, message ->
                    Toast.makeText(
                        context,
                        message,
                        if (ok) Toast.LENGTH_SHORT else Toast.LENGTH_LONG,
                    ).show()
                }
            }
        },
    )

    if (showPair) {
        PairLanPcDialog(lan = lan, onDismiss = { showPair = false })
    }
    if (showManage) {
        ManageLanPairsDialog(lan = lan, onDismiss = { showManage = false })
    }
    if (showDiscovery) {
        DiscoverySheet(lan = lan, session = session, onDismiss = { showDiscovery = false })
    }
}

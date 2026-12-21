package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import com.fennectools.core.designsystem.MiDimens
import com.fennectools.core.transport.LinkKind

/**
 * S4：连接页纯展示状态（由 [ConnectionPage] 从 Session/Settings/Lan 快照而来）。
 *
 * 页面不再直接读取控制器：状态 + [ConnectionPageActions] 足以渲染与驱动交互，
 * 便于 Compose 状态矩阵测试与后续迁移到 ViewModel。
 */
data class ConnectionPageUiState(
    val statusText: String,
    val listening: Boolean,
    val connected: Boolean,
    val connectedAtMs: Long?,
    val transport: LinkKind?,
    val logs: List<String>,
    val touchpadEnabled: Boolean,
    val textEnabled: Boolean,
    val messagesEnabled: Boolean,
    val lan: LanCardUiState,
)

/** 连接页动作端口：Hero 启停 + 快捷入口导航 + 局域网卡动作。 */
interface ConnectionPageActions : LanCardActions {
    fun onStart()
    fun onStop()
    fun onOpenTouchpad()
    fun onOpenText()
    fun onOpenMessages()
}

/**
 * 连接页（0.32.0 P2 自 MainActivity 抽出并按 MIUI 语言重排）：
 * 状态主卡 → 电池白名单引导卡 → 局域网直连卡 → 三宫格快捷入口 → 运行日志卡。
 *
 * S4：纯状态 + 动作；控制器读取、Toast 与配对/发现/管理弹层均在 [ConnectionPage]。
 */
@Composable
internal fun ConnectionScreen(
    state: ConnectionPageUiState,
    actions: ConnectionPageActions,
) {
    Column(
        modifier = Modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(
                start = MiDimens.PageHorizontal,
                end = MiDimens.PageHorizontal,
                top = MiDimens.PageTop,
                bottom = MiDimens.PageBottom,
            ),
        verticalArrangement = Arrangement.spacedBy(MiDimens.CardGap),
    ) {
        ConnectionHeroCard(
            statusText = state.statusText,
            listening = state.listening,
            connected = state.connected,
            connectedAtMs = state.connectedAtMs,
            transport = state.transport,
            onStart = actions::onStart,
            onStop = actions::onStop,
        )
        BatteryGuideCard()
        LanCard(state = state.lan, actions = actions)
        QuickEntriesCard(
            touchpadEnabled = state.touchpadEnabled,
            textEnabled = state.textEnabled,
            messagesEnabled = state.messagesEnabled,
            onOpenTouchpad = actions::onOpenTouchpad,
            onOpenText = actions::onOpenText,
            onOpenMessages = actions::onOpenMessages,
        )
        RunLogCard(
            logs = state.logs,
            modifier = Modifier
                .fillMaxWidth()
                .height(220.dp),
        )
    }
}
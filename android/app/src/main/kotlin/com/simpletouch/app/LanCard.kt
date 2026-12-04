package com.simpletouch.app

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.simpletouch.designsystem.MiDimens
import com.simpletouch.designsystem.MiExt
import com.simpletouch.designsystem.MiIcon
import com.simpletouch.designsystem.MiIcons
import com.simpletouch.designsystem.MiTokens
import com.simpletouch.designsystem.components.MiButton
import com.simpletouch.designsystem.components.MiButtonKind
import com.simpletouch.designsystem.components.MiCard
import com.simpletouch.transport.LinkKind

/**
 * S4：局域网直连卡的纯展示状态（由 ConnectionScreen 从 LanController 快照而来）。
 *
 * [subtitle] 已包含 lan.status、当前通道与 endpoint 拼接；卡片只负责渲染与动作回调。
 */
data class LanCardUiState(
    val subtitle: String,
    val enabled: Boolean,
    val pairing: Boolean,
    val connecting: Boolean,
    val transport: LinkKind?,
    val pairCount: Int,
    val error: String?,
    val showFirstPairHint: Boolean,
)

/** 局域网卡动作端口（宿主负责 Toast/弹层/控制器调用）。 */
interface LanCardActions {
    fun onToggleEnabled(enabled: Boolean)
    fun onOpenPairing()
    fun onOpenDiscovery()
    fun onOpenManage()
    fun onConnect()
}

/**
 * 0.37.0 局域网直连卡（手机 = Client）：展示 PC 地址/监听状态，
 * 配对新 PC（配对码 → 设备令牌）与已配对管理。
 *
 * S4：不直接依赖 SettingsStore/LanController/session，纯状态 + 动作；
 * 配对/发现/管理弹层由宿主按 [LanCardActions] 打开。
 */
@Composable
internal fun LanCard(state: LanCardUiState, actions: LanCardActions) {
    MiCard(modifier = Modifier.fillMaxWidth()) {
        Column(modifier = Modifier.fillMaxWidth().padding(MiDimens.CardPadding)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                MiIcon(
                    icon = MiIcons.Link,
                    contentDescription = null,
                    modifier = Modifier.size(26.dp),
                    tint = MiTokens.IconAccent,
                )
                Spacer(modifier = Modifier.width(14.dp))
                Column(modifier = Modifier.weight(1f)) {
                    Text(
                        text = "局域网直连",
                        style = MaterialTheme.typography.titleMedium.copy(
                            fontSize = 16.sp,
                            fontWeight = FontWeight.SemiBold,
                        ),
                    )
                    Text(
                        text = state.subtitle,
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                        maxLines = 2,
                        overflow = TextOverflow.Ellipsis,
                    )
                }
                Switch(
                    checked = state.enabled,
                    onCheckedChange = actions::onToggleEnabled,
                    enabled = !state.pairing,
                )
            }
            Spacer(modifier = Modifier.height(10.dp))
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                MiButton(
                    text = "配对新 PC",
                    onClick = actions::onOpenPairing,
                    kind = MiButtonKind.Primary,
                    modifier = Modifier.weight(1f),
                    enabled = !state.pairing && !state.connecting,
                )
                MiButton(
                    text = "发现附近 PC",
                    onClick = actions::onOpenDiscovery,
                    kind = MiButtonKind.Outline,
                    enabled = !state.pairing && !state.connecting,
                )
                if (state.pairCount > 0) {
                    MiButton(
                        text = "管理 ${state.pairCount}",
                        onClick = actions::onOpenManage,
                        kind = MiButtonKind.Text,
                        enabled = !state.pairing,
                    )
                }
            }
            if (state.connecting) {
                Spacer(modifier = Modifier.height(8.dp))
                Row(verticalAlignment = Alignment.CenterVertically) {
                    CircularProgressIndicator(
                        modifier = Modifier.size(16.dp),
                        strokeWidth = 2.dp,
                    )
                    Spacer(modifier = Modifier.width(8.dp))
                    Text("正在连接局域网…", style = MaterialTheme.typography.bodySmall)
                }
            } else if (state.pairCount > 0) {
                Spacer(modifier = Modifier.height(4.dp))
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text(
                        text = when (state.transport) {
                            LinkKind.LAN -> "当前通道：局域网"
                            LinkKind.BLUETOOTH -> "当前通道：蓝牙"
                            null -> "未连接"
                        },
                        modifier = Modifier.weight(1f),
                        style = MaterialTheme.typography.bodySmall,
                        color = if (state.transport == LinkKind.LAN) {
                            MaterialTheme.colorScheme.primary
                        } else {
                            MiExt.textTertiary
                        },
                    )
                    if (state.transport != LinkKind.LAN) {
                        MiButton(
                            text = if (state.transport == LinkKind.BLUETOOTH) {
                                "切换到局域网"
                            } else {
                                "连接已配对 PC"
                            },
                            onClick = actions::onConnect,
                            kind = MiButtonKind.Outline,
                            compact = true,
                            enabled = !state.pairing,
                        )
                    }
                }
            }
            if (state.pairing) {
                Spacer(modifier = Modifier.height(8.dp))
                Row(verticalAlignment = Alignment.CenterVertically) {
                    CircularProgressIndicator(
                        modifier = Modifier.size(16.dp),
                        strokeWidth = 2.dp,
                    )
                    Spacer(modifier = Modifier.width(8.dp))
                    Text("正在配对…", style = MaterialTheme.typography.bodySmall)
                }
            }
            state.error?.let { message ->
                Spacer(modifier = Modifier.height(4.dp))
                Text(
                    text = message,
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.error,
                )
            }
            if (state.showFirstPairHint) {
                Spacer(modifier = Modifier.height(6.dp))
                Text(
                    text = "首次配对：点「发现附近 PC」自动扫描局域网，或读取 PC 端配对码后手动输入。",
                    style = MaterialTheme.typography.bodySmall,
                    color = MiExt.textTertiary,
                )
            }
        }
    }
}
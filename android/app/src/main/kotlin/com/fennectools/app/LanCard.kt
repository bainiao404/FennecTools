package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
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
import com.fennectools.core.designsystem.MiDimens
import com.fennectools.core.designsystem.MiExt
import com.fennectools.core.designsystem.MiIcon
import com.fennectools.core.designsystem.MiIcons
import com.fennectools.core.designsystem.MiTokens
import com.fennectools.core.designsystem.components.MiBadge
import com.fennectools.core.designsystem.components.MiBadgeTone
import com.fennectools.core.designsystem.components.MiButton
import com.fennectools.core.designsystem.components.MiButtonKind
import com.fennectools.core.designsystem.components.MiCard
import com.fennectools.core.transport.LinkKind

/**
 * S4：局域网直连卡的纯展示状态（由 ConnectionScreen 从 LanController 快照而来）。
 *
 * [pcName]/[endpoint] 拆开是为了让卡片用「状态徽标 + 详情行」表达真实连接状态，
 * 不再把 LanController 的自由文本状态与通道/地址混在一行里。
 */
data class LanCardUiState(
    val pcName: String?,
    val endpoint: String?,
    val enabled: Boolean,
    val pairing: Boolean,
    val connecting: Boolean,
    val transport: LinkKind?,
    val pairCount: Int,
    val error: String?,
    /** 非连接类的 PC 侧提示（未监听/未启用配对/地址未知等）；有 error 时不显示。 */
    val notice: String? = null,
)

/** 局域网卡动作端口（宿主负责 Toast/弹层/控制器调用）。 */
interface LanCardActions {
    fun onToggleEnabled(enabled: Boolean)
    fun onOpenPairing()
    fun onOpenDiscovery()
    fun onOpenManage()
    fun onConnect()
}

private data class LanPrimaryAction(
    val label: String,
    val iconRes: Int,
    val onClick: () -> Unit,
)

/**
 * 0.37.0 局域网直连卡（手机 = Client）：展示 PC 地址/监听状态，
 * 配对新 PC（配对码 → 设备令牌）与已配对管理。
 *
 * UX 约束：
 * - 顶部只有「标题 + 真实连接状态徽标 + 详情」，不再出现「已连接」与「未连接」同屏矛盾；
 * - 同一时刻只有一个主操作（连接已配对/切换到局域网/首次发现），其余动作降为次要按钮；
 * - 配对/连接进行中隐藏操作按钮，由状态徽标 + 进度圈表达，避免误触；
 * - 关闭开关时隐藏全部操作，仅保留「开启后可发现并连接 PC」提示与已配对管理入口。
 */
@Composable
internal fun LanCard(state: LanCardUiState, actions: LanCardActions) {
    val busy = state.pairing || state.connecting
    val primary = primaryAction(state, actions)
    MiCard(modifier = Modifier.fillMaxWidth()) {
        Column(
            modifier = Modifier.fillMaxWidth().padding(MiDimens.CardPadding),
            verticalArrangement = Arrangement.spacedBy(10.dp),
        ) {
            LanHeader(state = state, busy = busy, onToggleEnabled = actions::onToggleEnabled)
            LanStatusRow(state = state, busy = busy, actions = actions)
            LanMessages(state)
            primary?.let { action ->
                MiButton(
                    text = action.label,
                    onClick = action.onClick,
                    kind = MiButtonKind.Primary,
                    iconRes = action.iconRes,
                    modifier = Modifier.fillMaxWidth(),
                    enabled = state.enabled && !busy,
                )
            }
            LanSecondaryActions(
                state = state,
                primaryIsDiscovery = primary?.label == "发现附近 PC",
                actions = actions,
            )
        }
    }
}

/** 标题/详情/开关；详情只展示 PC 名与端点，不再混入自由文本状态。 */
@Composable
private fun LanHeader(
    state: LanCardUiState,
    busy: Boolean,
    onToggleEnabled: (Boolean) -> Unit,
) {
    Row(verticalAlignment = Alignment.CenterVertically) {
        MiIcon(
            icon = MiIcons.Link,
            contentDescription = null,
            modifier = Modifier.size(24.dp),
            tint = MiTokens.IconAccent,
        )
        Spacer(modifier = Modifier.width(12.dp))
        Column(modifier = Modifier.weight(1f)) {
            Text(
                text = "局域网直连",
                style = MaterialTheme.typography.titleMedium.copy(
                    fontSize = 16.sp,
                    fontWeight = FontWeight.SemiBold,
                ),
            )
            Text(
                text = detailText(state),
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
                maxLines = 2,
                overflow = TextOverflow.Ellipsis,
            )
        }
        Switch(
            checked = state.enabled,
            onCheckedChange = onToggleEnabled,
            enabled = !busy,
        )
    }
}

/** 状态徽标 + 进度 + 右侧管理/手动配对入口。 */
@Composable
private fun LanStatusRow(state: LanCardUiState, busy: Boolean, actions: LanCardActions) {
    Row(verticalAlignment = Alignment.CenterVertically) {
        MiBadge(text = statusText(state), tone = statusTone(state))
        if (busy) {
            Spacer(modifier = Modifier.width(8.dp))
            CircularProgressIndicator(
                modifier = Modifier.size(14.dp),
                strokeWidth = 2.dp,
            )
        }
        Spacer(modifier = Modifier.weight(1f))
        if (state.pairCount > 0) {
            MiButton(
                text = "管理 ${state.pairCount} 台",
                onClick = actions::onOpenManage,
                kind = MiButtonKind.Text,
                iconRes = MiIcons.Settings,
                compact = true,
                enabled = !busy,
            )
        } else if (state.enabled && !busy) {
            MiButton(
                text = "配对新 PC",
                onClick = actions::onOpenPairing,
                kind = MiButtonKind.Text,
                iconRes = MiIcons.Plus,
                compact = true,
            )
        }
    }
}

/** PC 侧提示与最近一次错误：错误优先，避免两个红字/黄字同时出现。 */
@Composable
private fun LanMessages(state: LanCardUiState) {
    if (state.error == null) {
        state.notice?.let { notice ->
            Text(
                text = notice,
                style = MaterialTheme.typography.bodySmall,
                color = MiExt.warn,
            )
        }
        return
    }
    Row(verticalAlignment = Alignment.CenterVertically) {
        MiIcon(
            icon = MiIcons.Alert,
            contentDescription = null,
            modifier = Modifier.size(14.dp),
            tint = MaterialTheme.colorScheme.error,
        )
        Spacer(modifier = Modifier.width(6.dp))
        Text(
            text = state.error,
            modifier = Modifier.weight(1f),
            style = MaterialTheme.typography.bodySmall,
            color = MaterialTheme.colorScheme.error,
        )
    }
}

/** 次级操作：主操作是「发现」时手动配对已放到状态行右侧，此处不再重复。 */
@Composable
private fun LanSecondaryActions(
    state: LanCardUiState,
    primaryIsDiscovery: Boolean,
    actions: LanCardActions,
) {
    if (primaryIsDiscovery) return
    val idle = state.enabled && !state.pairing && !state.connecting
    if (!idle) return
    Row(
        modifier = Modifier.fillMaxWidth(),
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        MiButton(
            text = "发现附近 PC",
            onClick = actions::onOpenDiscovery,
            kind = MiButtonKind.Outline,
            iconRes = MiIcons.Search,
            compact = true,
            modifier = Modifier.weight(1f),
        )
        MiButton(
            text = "配对新 PC",
            onClick = actions::onOpenPairing,
            kind = MiButtonKind.Outline,
            iconRes = MiIcons.Plus,
            compact = true,
            modifier = Modifier.weight(1f),
        )
    }
}

private fun primaryAction(state: LanCardUiState, actions: LanCardActions): LanPrimaryAction? = when {
    !state.enabled || state.pairing || state.connecting -> null
    state.transport == LinkKind.BLUETOOTH ->
        LanPrimaryAction("切换到局域网", MiIcons.Rotate, actions::onConnect)
    state.transport == null && state.pairCount > 0 ->
        LanPrimaryAction("连接已配对 PC", MiIcons.Link, actions::onConnect)
    state.transport == null ->
        LanPrimaryAction("发现附近 PC", MiIcons.Search, actions::onOpenDiscovery)
    else -> null
}

private fun statusText(state: LanCardUiState): String = when {
    !state.enabled -> "已关闭"
    state.pairing -> "正在配对…"
    state.connecting -> "正在连接…"
    state.transport == LinkKind.LAN -> "已连接 · 局域网"
    state.transport == LinkKind.BLUETOOTH -> "已连接 · 蓝牙"
    state.pairCount == 0 -> "未配对"
    else -> "未连接"
}

private fun statusTone(state: LanCardUiState): MiBadgeTone = when {
    !state.enabled -> MiBadgeTone.Off
    state.pairing || state.connecting -> MiBadgeTone.Warn
    state.transport != null -> MiBadgeTone.Ok
    state.pairCount == 0 -> MiBadgeTone.Off
    else -> MiBadgeTone.Warn
}

private fun detailText(state: LanCardUiState): String {
    if (!state.enabled) return "开启后可发现并连接 PC"
    val parts = buildList {
        state.pcName?.takeIf { it.isNotBlank() }?.let(::add)
        state.endpoint?.takeIf { it.isNotBlank() }?.let(::add)
    }
    if (parts.isNotEmpty()) return parts.joinToString(" · ")
    return if (state.pairCount == 0) {
        "首次配对：扫描附近 PC，或输入 PC 端配对码"
    } else {
        "已配对 ${state.pairCount} 台 PC"
    }
}
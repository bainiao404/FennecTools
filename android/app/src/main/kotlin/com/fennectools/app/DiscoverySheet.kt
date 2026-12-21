package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import android.widget.Toast
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.fennectools.core.designsystem.MiExt
import com.fennectools.core.net.LanDiscoveredPc
import com.fennectools.core.transport.LinkKind

/** S4：发现弹层纯状态（结果/扫描/连接/错误 + 已配对簿/修复集合/当前通道）。 */
data class LanDiscoveryUiState(
    val results: List<LanDiscoveredPc>,
    val scanning: Boolean,
    val connecting: Boolean,
    val error: String?,
    val pairs: List<LanPair>,
    val repair: Set<String>,
    val transport: LinkKind?,
)

/** 发现弹层动作端口（宿主负责控制器调用/Toast/配对弹层）。 */
interface LanDiscoveryActions {
    fun onScan()
    fun onConnect(pair: LanPair)

    /** 未配对/需重新配对项 → 打开配对弹层（宿主持有 target）。 */
    fun onPairRequested(result: LanDiscoveredPc)
}

/**
 * P4 发现弹层（纯展示）：已配对项显示状态/连接，未配对项进入配对弹层。
 * 打开即扫描的副作用在宿主 [DiscoverySheet] 中执行。
 */
@Composable
internal fun DiscoverySheetContent(
    state: LanDiscoveryUiState,
    actions: LanDiscoveryActions,
    onDismiss: () -> Unit,
) {
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("发现附近 PC") },
        text = {
            Column(
                modifier = Modifier
                    .heightIn(max = 380.dp)
                    .verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(6.dp),
            ) {
                DiscoveryProgress(state)
                state.results.forEach { result ->
                    DiscoveryResultRow(state = state, result = result, actions = actions)
                }
                Text(
                    text = "后台每 60 秒自动刷新（可在设置关闭）。发现仅更新地址，不会切换当前连接方式。",
                    style = MaterialTheme.typography.labelSmall,
                    color = MiExt.textTertiary,
                )
            }
        },
        confirmButton = {
            TextButton(enabled = !state.scanning, onClick = actions::onScan) { Text("重新扫描") }
        },
        dismissButton = {
            TextButton(onClick = onDismiss) { Text("关闭") }
        },
    )
}

/** 扫描/连接中、错误与空结果提示。 */
@Composable
private fun DiscoveryProgress(state: LanDiscoveryUiState) {
    if (state.scanning) {
        ProgressRow(text = "正在扫描局域网…")
    }
    if (state.connecting) {
        ProgressRow(text = "正在连接局域网…")
    }
    state.error?.let { message ->
        Text(
            text = message,
            style = MaterialTheme.typography.bodySmall,
            color = MaterialTheme.colorScheme.error,
        )
    }
    if (!state.scanning && state.results.isEmpty() && state.error == null) {
        Text(
            text = "未发现 PC",
            style = MaterialTheme.typography.bodyMedium,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
        )
    }
}

@Composable
private fun ProgressRow(text: String) {
    Row(verticalAlignment = Alignment.CenterVertically) {
        CircularProgressIndicator(
            modifier = Modifier.size(16.dp),
            strokeWidth = 2.dp,
        )
        Spacer(modifier = Modifier.width(8.dp))
        Text(text, style = MaterialTheme.typography.bodySmall)
    }
}

/** 单条发现结果：名称/地址/配对状态 + 连接或配对动作。 */
@Composable
private fun DiscoveryResultRow(
    state: LanDiscoveryUiState,
    result: LanDiscoveredPc,
    actions: LanDiscoveryActions,
) {
    val pair = state.pairs.firstOrNull { it.pcId == result.pcId }
    val needRepair = pair != null && state.repair.contains(result.pcId)
    Row(
        modifier = Modifier.fillMaxWidth(),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Column(modifier = Modifier.weight(1f)) {
            Text(
                text = result.name,
                style = MaterialTheme.typography.bodyMedium,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
            Text(
                text = "${result.address}:${result.port}",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
            val status = buildList {
                if (pair == null) add("未配对")
                if (needRepair) add("PC 已无此配对")
                if (!result.listening) add("PC 未监听")
                if (!result.pairingEnabled) add("配对未开启")
            }
            if (status.isNotEmpty()) {
                Text(
                    text = status.joinToString(" · "),
                    style = MaterialTheme.typography.labelSmall,
                    color = if (needRepair || !result.listening) {
                        MaterialTheme.colorScheme.error
                    } else {
                        MiExt.textTertiary
                    },
                )
            }
        }
        DiscoveryResultAction(
            state = state,
            pair = pair,
            needRepair = needRepair,
            result = result,
            actions = actions,
        )
    }
}

@Composable
private fun DiscoveryResultAction(
    state: LanDiscoveryUiState,
    pair: LanPair?,
    needRepair: Boolean,
    result: LanDiscoveredPc,
    actions: LanDiscoveryActions,
) {
    when {
        pair != null && !needRepair && state.transport == LinkKind.LAN -> Text(
            text = "已连接",
            style = MaterialTheme.typography.bodySmall,
            color = MaterialTheme.colorScheme.primary,
        )
        pair != null && !needRepair -> TextButton(
            enabled = !state.scanning && !state.connecting,
            onClick = { actions.onConnect(pair) },
        ) {
            Text("连接")
        }
        else -> TextButton(
            enabled = result.listening && result.pairingEnabled && !state.scanning,
            onClick = { actions.onPairRequested(result) },
        ) {
            Text(if (needRepair) "重新配对" else "配对")
        }
    }
}

/** 宿主适配：打开即扫描；控制器调用/Toast/嵌套配对弹层在此收口。 */
@Composable
internal fun DiscoverySheet(lan: LanController, session: SessionController, onDismiss: () -> Unit) {
    val context = LocalContext.current
    var pairTarget by remember { mutableStateOf<LanDiscoveredPc?>(null) }

    LaunchedEffect(Unit) { lan.scan() }

    DiscoverySheetContent(
        state = LanDiscoveryUiState(
            results = lan.discovered.value,
            scanning = lan.discovering.value,
            connecting = lan.connecting.value,
            error = lan.discoveryError.value,
            pairs = lan.pairs,
            repair = lan.needsRepair.value,
            transport = session.transport.value,
        ),
        actions = object : LanDiscoveryActions {
            override fun onScan() {
                lan.scan()
            }

            override fun onConnect(pair: LanPair) {
                lan.connect(manual = true, pair = pair) { ok, message ->
                    Toast.makeText(
                        context,
                        message,
                        if (ok) Toast.LENGTH_SHORT else Toast.LENGTH_LONG,
                    ).show()
                }
            }

            override fun onPairRequested(result: LanDiscoveredPc) {
                pairTarget = result
            }
        },
        onDismiss = {
            lan.cancelScan()
            onDismiss()
        },
    )

    pairTarget?.let { target ->
        PairLanPcDialog(
            lan = lan,
            initialAddress = target.address,
            initialPort = target.port,
            onDismiss = { pairTarget = null },
        )
    }
}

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
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.fennectools.core.designsystem.MiExt

/** S4：已配对 PC 管理纯状态。 */
data class LanPairsUiState(
    val pairs: List<LanPair>,
    val repair: Set<String>,
    val connecting: Boolean,
)

/** 已配对 PC 管理动作端口（宿主负责连接/删除与 Toast）。 */
interface LanPairsActions {
    fun onConnect(pair: LanPair)
    fun onForget(pcId: String)
}

/** 已配对 PC 管理（纯展示）：忘记即删除本地令牌（PC 侧需另行重置）。 */
@Composable
internal fun ManageLanPairsDialogContent(
    state: LanPairsUiState,
    actions: LanPairsActions,
    onDismiss: () -> Unit,
) {
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("已配对 PC") },
        text = {
            if (state.pairs.isEmpty()) {
                Text("尚未配对任何 PC", style = MaterialTheme.typography.bodyMedium)
            } else {
                Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                    state.pairs.forEach { pair ->
                        Row(verticalAlignment = Alignment.CenterVertically) {
                            Column(modifier = Modifier.weight(1f)) {
                                Text(
                                    text = pair.name,
                                    style = MaterialTheme.typography.bodyMedium,
                                    maxLines = 1,
                                    overflow = TextOverflow.Ellipsis,
                                )
                                Text(
                                    text = pair.addresses.firstOrNull()
                                        ?.let { "$it:${pair.port}" }
                                        ?: "地址未记录",
                                    style = MaterialTheme.typography.bodySmall,
                                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                                )
                                val status = buildList {
                                    add(if (pair.lastTransport == "lan") "上次：局域网" else "上次：蓝牙")
                                    if (state.repair.contains(pair.pcId)) add("需重新配对")
                                }.joinToString(" · ")
                                Text(
                                    text = status,
                                    style = MaterialTheme.typography.labelSmall,
                                    color = if (state.repair.contains(pair.pcId)) {
                                        MaterialTheme.colorScheme.error
                                    } else {
                                        MiExt.textTertiary
                                    },
                                )
                            }
                            TextButton(
                                enabled = !state.connecting,
                                onClick = { actions.onConnect(pair) },
                            ) { Text("连接") }
                            TextButton(onClick = { actions.onForget(pair.pcId) }) {
                                Text("忘记", color = MaterialTheme.colorScheme.error)
                            }
                        }
                    }
                }
            }
        },
        confirmButton = {
            TextButton(onClick = onDismiss) { Text("关闭") }
        },
    )
}

/** 宿主适配：读取 LanController 并处理结果 Toast。 */
@Composable
internal fun ManageLanPairsDialog(lan: LanController, onDismiss: () -> Unit) {
    val context = LocalContext.current
    ManageLanPairsDialogContent(
        state = LanPairsUiState(
            pairs = lan.pairs,
            repair = lan.needsRepair.value,
            connecting = lan.connecting.value,
        ),
        actions = object : LanPairsActions {
            override fun onConnect(pair: LanPair) {
                lan.connect(manual = true, pair = pair) { ok, message ->
                    Toast.makeText(
                        context,
                        message,
                        if (ok) Toast.LENGTH_SHORT else Toast.LENGTH_LONG,
                    ).show()
                }
            }

            override fun onForget(pcId: String) = lan.forget(pcId)
        },
        onDismiss = onDismiss,
    )
}

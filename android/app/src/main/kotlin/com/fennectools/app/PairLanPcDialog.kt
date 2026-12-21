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
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import com.fennectools.core.protocol.ProtocolConsts

/** S4：配对弹层纯状态（表单初值由宿主解析；错误/进行中来自控制器快照）。 */
data class PairLanPcUiState(
    val initialAddress: String,
    val initialPort: String,
    val pairing: Boolean,
    val error: String?,
)

/**
 * 配对弹层（纯展示）：地址/端口 + PC 自定义配对码。
 * 表单本地编辑；提交只回调 [onPair]，结果错误经 state.error 回显。
 */
@Composable
internal fun PairLanPcDialogContent(
    state: PairLanPcUiState,
    onPair: (host: String, port: Int, code: String) -> Unit,
    onDismiss: () -> Unit,
) {
    var address by remember(state.initialAddress) { mutableStateOf(state.initialAddress) }
    var port by remember(state.initialPort) { mutableStateOf(state.initialPort) }
    var code by remember { mutableStateOf("") }

    AlertDialog(
        onDismissRequest = { if (!state.pairing) onDismiss() },
        title = { Text("配对新 PC") },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                Text(
                    text = "在 PC 端「局域网直连」卡片启用服务并读取配对码。地址可与端口一起填写（如 192.168.1.20:47821）。",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
                OutlinedTextField(
                    value = address,
                    onValueChange = { address = it },
                    label = { Text("PC 地址") },
                    singleLine = true,
                    enabled = !state.pairing,
                    modifier = Modifier.fillMaxWidth().testTag("lan_pair_address"),
                )
                OutlinedTextField(
                    value = port,
                    onValueChange = { port = it.filter(Char::isDigit).take(5) },
                    label = { Text("端口") },
                    singleLine = true,
                    enabled = !state.pairing,
                    modifier = Modifier.fillMaxWidth().testTag("lan_pair_port"),
                )
                OutlinedTextField(
                    value = code,
                    onValueChange = { code = it.take(32) },
                    label = { Text("配对码") },
                    singleLine = true,
                    enabled = !state.pairing,
                    modifier = Modifier.fillMaxWidth().testTag("lan_pair_code"),
                )
                if (state.pairing) {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        CircularProgressIndicator(
                            modifier = Modifier.size(16.dp),
                            strokeWidth = 2.dp,
                        )
                        Spacer(modifier = Modifier.width(8.dp))
                        Text("正在验证配对码…", style = MaterialTheme.typography.bodySmall)
                    }
                }
                state.error?.let { message ->
                    Text(
                        text = message,
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.error,
                    )
                }
            }
        },
        confirmButton = {
            TextButton(
                enabled = !state.pairing,
                onClick = {
                    val (host, parsedPort) = parseLanEndpoint(
                        address,
                        port.toIntOrNull() ?: 0,
                    )
                    onPair(host, parsedPort, code)
                },
                modifier = Modifier.testTag("lan_pair_confirm"),
            ) { Text("连接并保存") }
        },
        dismissButton = {
            TextButton(enabled = !state.pairing, onClick = onDismiss) { Text("取消") }
        },
    )
}

/** 宿主适配：读取 LanController 快照并处理结果 Toast/错误回显。 */
@Composable
internal fun PairLanPcDialog(
    lan: LanController,
    initialAddress: String? = null,
    initialPort: Int? = null,
    onDismiss: () -> Unit,
) {
    val context = LocalContext.current
    val suggested = remember { lan.suggestedEndpoint() }
    var errorText by remember { mutableStateOf<String?>(null) }
    PairLanPcDialogContent(
        state = PairLanPcUiState(
            initialAddress = initialAddress ?: suggested?.first ?: "",
            initialPort = (initialPort ?: suggested?.second ?: ProtocolConsts.Lan.TCP_PORT).toString(),
            pairing = lan.pairing.value,
            error = errorText,
        ),
        onPair = { host, port, code ->
            errorText = null
            lan.pair(host, port, code) { ok, message ->
                if (ok) {
                    Toast.makeText(context, message, Toast.LENGTH_SHORT).show()
                    onDismiss()
                } else {
                    errorText = message
                }
            }
        },
        onDismiss = onDismiss,
    )
}

/** 地址栏允许 "ip:port"；端口独立字段为回退（局域网仅 IPv4，单冒号）。 */
internal fun parseLanEndpoint(value: String, fallbackPort: Int): Pair<String, Int> {
    val trimmed = value.trim()
    if (trimmed.count { it == ':' } == 1) {
        val host = trimmed.substringBefore(':')
        val parsed = trimmed.substringAfter(':').toIntOrNull()
        if (host.isNotEmpty() && parsed != null && parsed in 1..65535) {
            return host to parsed
        }
    }
    return trimmed to fallbackPort
}

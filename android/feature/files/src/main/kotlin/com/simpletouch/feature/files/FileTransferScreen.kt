package com.simpletouch.feature.files

import android.net.Uri
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/**
 * 0.8.0 文件互传页（无状态组合，同 TextInjectScreen 约定）：
 * 发送经 SAF picker（OpenDocument）选文件后回调 :app 层；接收为自动落盘（双端自动接收的产品决策），
 * 历史区是传输结果的唯一可见性入口。caps.file=false（PC Agent <0.8.0）时按 HotkeyButtonGrid 惯例显示降级说明。
 */
@Composable
fun FileTransferScreen(
    caps: com.simpletouch.protocol.Capabilities,
    transfer: FileTransferUi?,
    history: List<FileTransferRecord>,
    onSendFile: (Uri) -> Unit,
    onCancelTransfer: () -> Unit,
    onBack: () -> Unit,
) {
    val picker = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) onSendFile(uri)
    }

    Column(
        modifier = Modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text("文件互传", style = MaterialTheme.typography.titleMedium, modifier = Modifier.weight(1f))
            OutlinedButton(onClick = onBack) { Text("返回") }
        }

        if (!caps.file) {
            Card(modifier = Modifier.fillMaxWidth()) {
                Column(modifier = Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                    Text("文件互传未启用", style = MaterialTheme.typography.titleSmall)
                    Text(
                        "PC Agent 版本较低（<0.8.0）或未开启文件能力。请升级 PC 端并重连后启用。",
                        style = MaterialTheme.typography.bodySmall,
                    )
                }
            }
            return
        }

        // 发送到 PC
        Card(modifier = Modifier.fillMaxWidth()) {
            Column(modifier = Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                Text("发送到 PC", style = MaterialTheme.typography.titleSmall)
                Button(
                    onClick = { picker.launch(arrayOf("*/*")) },
                    enabled = transfer?.busy != true,
                    modifier = Modifier.fillMaxWidth(),
                ) { Text(if (transfer?.busy == true) "传输进行中…" else "选择文件并发送") }
                Text(
                    "大文件经蓝牙传输较慢（约 100–300 KB/s），适合文档/小图；大文件建议等 WiFi 通道。",
                    style = MaterialTheme.typography.bodySmall,
                )
            }
        }

        // 传输状态（双向共用一张卡）
        transfer?.let { t ->
            Card(modifier = Modifier.fillMaxWidth()) {
                Column(modifier = Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                    val directionText = if (t.direction == FileTransferUi.Direction.SEND) "发送到 PC" else "从 PC 接收"
                    Text("$directionText · ${t.fileName}", style = MaterialTheme.typography.titleSmall)
                    LinearProgressIndicator(
                        progress = {
                            if (t.totalBytes > 0) (t.bytesDone.toFloat() / t.totalBytes) else 0f
                        },
                        modifier = Modifier.fillMaxWidth(),
                    )
                    Text(
                        stateLine(t) + "  ${formatBytes(t.bytesDone)} / ${formatBytes(t.totalBytes)}",
                        style = MaterialTheme.typography.bodySmall,
                    )
                    t.error?.let { Text(it, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.error) }
                    if (t.busy) {
                        OutlinedButton(onClick = onCancelTransfer, modifier = Modifier.fillMaxWidth()) {
                            Text("取消传输")
                        }
                    }
                }
            }
        }

        // 接收说明
        Text(
            "从 PC 接收：对方发起后自动存入系统「下载」目录（SHA-256 校验通过才落盘），结果见下方互传历史。",
            style = MaterialTheme.typography.bodySmall,
        )

        // 互传历史（本进程内保留最近 50 条）
        Text("互传历史", style = MaterialTheme.typography.titleSmall)
        if (history.isEmpty()) {
            Text("暂无记录", style = MaterialTheme.typography.bodySmall)
        } else {
            Card(modifier = Modifier.fillMaxWidth()) {
                Column(modifier = Modifier.padding(horizontal = 12.dp)) {
                    history.forEachIndexed { index, rec ->
                        HistoryRow(rec)
                        if (index < history.lastIndex) HorizontalDivider()
                    }
                }
            }
        }
    }
}

@Composable
private fun HistoryRow(rec: FileTransferRecord) {
    val time = SimpleDateFormat("MM-dd HH:mm", Locale.US).format(Date(rec.timeMillis))
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .padding(vertical = 8.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(
            if (rec.direction == FileTransferUi.Direction.SEND) "↑" else "↓",
            style = MaterialTheme.typography.titleMedium,
            color = if (rec.direction == FileTransferUi.Direction.SEND) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.tertiary,
        )
        Column(
            modifier = Modifier
                .weight(1f)
                .padding(horizontal = 10.dp),
        ) {
            Text(rec.fileName, style = MaterialTheme.typography.bodyMedium, maxLines = 1)
            Text(
                "${formatBytes(rec.totalBytes)} · ${resultLine(rec)}",
                style = MaterialTheme.typography.bodySmall,
                color = if (rec.state == FileTransferUi.State.COMPLETED) MaterialTheme.colorScheme.onSurfaceVariant
                else MaterialTheme.colorScheme.error,
            )
        }
        Text(time, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
    }
}

private fun resultLine(rec: FileTransferRecord): String = when (rec.state) {
    FileTransferUi.State.COMPLETED -> "完成 ✓"
    FileTransferUi.State.FAILED -> "失败 ✗${rec.error?.let { "（$it）" } ?: ""}"
    FileTransferUi.State.CANCELLED -> "已取消${rec.error?.let { "（$it）" } ?: ""}"
    else -> rec.state.name
}

private fun stateLine(t: FileTransferUi): String = when (t.state) {
    FileTransferUi.State.WAITING_ACCEPT -> "等待 PC 应答…"
    FileTransferUi.State.ACTIVE -> "传输中…"
    FileTransferUi.State.COMPLETED -> "完成 ✓（校验通过）"
    FileTransferUi.State.FAILED -> "失败 ✗"
    FileTransferUi.State.CANCELLED -> "已取消"
}

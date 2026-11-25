package com.simpletouch.feature.files

import android.net.Uri
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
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
import com.simpletouch.designsystem.components.MiDivider
import com.simpletouch.designsystem.components.MiGroupHeader
import com.simpletouch.designsystem.components.MiRow
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/**
 * 文件互传页（0.32.0 P3 MIUI 卡片版）：发送卡 → 进行中进度卡 → 接收说明 → 互传历史分组。
 *
 * 行为与 0.8.0 一致：SAF OpenDocument 选文件、caps.file 门控、进度/取消回调、
 * 历史 50 条（:app 层维护）。速度为本页本地估算（仅展示，不改传输状态机）。
 */
@Composable
fun FileTransferScreen(
    caps: com.simpletouch.protocol.Capabilities,
    transfer: FileTransferUi?,
    history: List<FileTransferRecord>,
    onSendFile: (Uri) -> Unit,
    onCancelTransfer: () -> Unit,
) {
    val picker = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) onSendFile(uri)
    }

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
        if (!caps.file) {
            MiCard(modifier = Modifier.fillMaxWidth()) {
                Column(modifier = Modifier.padding(18.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                    Text("文件互传未启用", style = MaterialTheme.typography.titleSmall)
                    Text(
                        "PC Agent 版本较低（<0.8.0）或未开启文件能力。请升级 PC 端并重连后启用。",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                }
            }
        } else {
            // 发送卡
            MiCard(modifier = Modifier.fillMaxWidth()) {
                Column(
                    modifier = Modifier.fillMaxWidth().padding(18.dp),
                    horizontalAlignment = Alignment.CenterHorizontally,
                ) {
                    MiButton(
                        text = if (transfer?.busy == true) "传输进行中…" else "选择文件并发送",
                        onClick = { picker.launch(arrayOf("*/*")) },
                        kind = MiButtonKind.Primary,
                        iconRes = MiIcons.Send,
                        enabled = transfer?.busy != true,
                        modifier = Modifier.fillMaxWidth(),
                    )
                    Spacer(modifier = Modifier.height(10.dp))
                    Text(
                        text = "大文件经蓝牙传输较慢（约 100–300 KB/s），适合文档/小图；大文件建议等 WiFi 通道。",
                        style = MaterialTheme.typography.bodySmall.copy(fontSize = 12.sp, lineHeight = 18.sp),
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                        textAlign = TextAlign.Center,
                    )
                }
            }

            // 进行中/最近一次传输
            transfer?.let { t ->
                TransferProgressCard(t = t, onCancel = onCancelTransfer)
            }

            Text(
                text = "从 PC 接收：对方发起后自动存入系统「下载」目录（SHA-256 校验通过才落盘），结果见下方互传历史。",
                style = MaterialTheme.typography.bodySmall.copy(fontSize = 12.sp, lineHeight = 18.sp),
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )

            // 互传历史
            MiGroupHeader(title = "互传历史（${history.size} 条）")
            if (history.isEmpty()) {
                MiCard(modifier = Modifier.fillMaxWidth()) {
                    Text(
                        text = "暂无记录",
                        modifier = Modifier.padding(18.dp),
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                }
            } else {
                MiCard(modifier = Modifier.fillMaxWidth()) {
                    history.forEachIndexed { index, rec ->
                        if (index > 0) {
                            MiDivider(startIndent = 58.dp, endIndent = 18.dp)
                        }
                        MiRow(
                            title = rec.fileName,
                            subtitle = "${formatBytes(rec.totalBytes)} · ${formatHistoryTime(rec.timeMillis)}",
                            leading = {
                                MiIcon(
                                    icon = if (rec.direction == FileTransferUi.Direction.SEND) MiIcons.Send else MiIcons.Download,
                                    contentDescription = null,
                                    modifier = Modifier.size(24.dp),
                                    tint = if (rec.direction == FileTransferUi.Direction.SEND) {
                                        MiTokens.IconAccent
                                    } else {
                                        MiTokens.IconClip
                                    },
                                )
                            },
                            trailing = {
                                Text(
                                    text = resultLabel(rec.state),
                                    style = MaterialTheme.typography.bodySmall.copy(fontWeight = FontWeight.SemiBold),
                                    color = if (rec.state == FileTransferUi.State.COMPLETED) {
                                        MiExt.success
                                    } else {
                                        MaterialTheme.colorScheme.error
                                    },
                                )
                            },
                        )
                    }
                }
            }
        }
    }
}

@Composable
private fun TransferProgressCard(t: FileTransferUi, onCancel: () -> Unit) {
    // 本地速度估算：仅在字节前进且采样间隔 ≥300ms 时更新（不改控制器状态机）
    var lastBytes by remember(t.fileName, t.direction) { mutableStateOf(t.bytesDone) }
    var lastTimeMs by remember(t.fileName, t.direction) { mutableStateOf(System.currentTimeMillis()) }
    var speedBytesPerSec by remember(t.fileName, t.direction) { mutableStateOf(0L) }
    LaunchedEffect(t.bytesDone) {
        val now = System.currentTimeMillis()
        val elapsed = now - lastTimeMs
        if (elapsed >= 300 && t.bytesDone >= lastBytes) {
            speedBytesPerSec = (t.bytesDone - lastBytes) * 1000 / elapsed
            lastBytes = t.bytesDone
            lastTimeMs = now
        }
    }

    val percent = if (t.totalBytes > 0) {
        ((t.bytesDone * 100) / t.totalBytes).toInt().coerceIn(0, 100)
    } else {
        0
    }
    val send = t.direction == FileTransferUi.Direction.SEND

    MiCard(modifier = Modifier.fillMaxWidth()) {
        Column(modifier = Modifier.fillMaxWidth().padding(16.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Box(modifier = Modifier.size(26.dp), contentAlignment = Alignment.Center) {
                    MiIcon(
                        icon = if (send) MiIcons.Send else MiIcons.Download,
                        contentDescription = null,
                        modifier = Modifier.size(24.dp),
                        tint = if (send) MiTokens.IconAccent else MiTokens.IconClip,
                    )
                }
                Spacer(modifier = Modifier.width(10.dp))
                Column(modifier = Modifier.weight(1f)) {
                    Text(
                        text = t.fileName,
                        style = MaterialTheme.typography.bodyMedium.copy(
                            fontSize = 14.sp,
                            fontWeight = FontWeight.SemiBold,
                        ),
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                    Text(
                        text = stateLine(t),
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                }
                Text(
                    text = "${formatBytes(t.bytesDone)} / ${formatBytes(t.totalBytes)}",
                    style = MaterialTheme.typography.bodySmall.copy(
                        fontSize = 11.5.sp,
                        fontFamily = FontFamily.Monospace,
                    ),
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
            }
            Spacer(modifier = Modifier.height(10.dp))
            LinearProgressIndicator(
                progress = { if (t.totalBytes > 0) (t.bytesDone.toFloat() / t.totalBytes) else 0f },
                modifier = Modifier.fillMaxWidth().height(4.dp),
                color = MaterialTheme.colorScheme.primary,
                trackColor = MiExt.track,
            )
            Row(
                modifier = Modifier.fillMaxWidth().padding(top = 10.dp),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Text(
                    text = buildString {
                        append("$percent%")
                        if (speedBytesPerSec > 0) {
                            append(" · ≈ ${formatBytes(speedBytesPerSec)}/s")
                        }
                        append(if (send) " · 发送" else " · 接收")
                    },
                    style = MaterialTheme.typography.bodySmall.copy(fontSize = 11.5.sp),
                    color = MiExt.textTertiary,
                )
                if (t.busy) {
                    MiButton(
                        text = "取消",
                        onClick = onCancel,
                        kind = MiButtonKind.GhostDanger,
                    )
                }
            }
            t.error?.let {
                Text(
                    text = it,
                    modifier = Modifier.padding(top = 6.dp),
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.error,
                )
            }
        }
    }
}

private fun resultLabel(state: FileTransferUi.State): String = when (state) {
    FileTransferUi.State.COMPLETED -> "已完成"
    FileTransferUi.State.FAILED -> "已中断"
    FileTransferUi.State.CANCELLED -> "已取消"
    else -> state.name
}

private fun stateLine(t: FileTransferUi): String = when (t.state) {
    FileTransferUi.State.WAITING_ACCEPT -> "等待 PC 应答…"
    FileTransferUi.State.ACTIVE -> "传输中…"
    FileTransferUi.State.COMPLETED -> "完成 ✓（校验通过）"
    FileTransferUi.State.FAILED -> "失败 ✗"
    FileTransferUi.State.CANCELLED -> "已取消"
}

private fun formatHistoryTime(epochMs: Long): String =
    SimpleDateFormat("MM-dd HH:mm", Locale.US).format(Date(epochMs))
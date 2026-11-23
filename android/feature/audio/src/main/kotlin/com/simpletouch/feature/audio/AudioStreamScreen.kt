package com.simpletouch.feature.audio

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Card
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import com.simpletouch.protocol.Capabilities

/**
 * 0.26.0 音频输出页（无状态组合，同 FileTransferScreen 约定）：
 * 开关经回调 :app 控制器（AUDIO_REQ 启停）；统计卡是流状态的唯一可见性入口。
 * caps.audio=false（PC Agent <0.26.0 或 Windows 缺 Media Foundation 的 N 版）时显示降级说明。
 *
 * 0.28.0 驱动模式：PC 端新增「镜像 / 驱动」输出路由选择（系统默认输出切到虚拟声卡），
 * **纯 PC 本地语义、协议零变更**——手机端开关/状态机/统计完全不变，仅说明卡文案改为模式中性。
 * 后续音频类功能（麦克风等）统一归入本页扩展。
 */
@Composable
fun AudioStreamScreen(
    caps: Capabilities,
    connected: Boolean,
    ui: AudioUiState,
    onToggle: (Boolean) -> Unit,
) {
    Column(
        modifier = Modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        Text("音频输出", style = MaterialTheme.typography.titleMedium)

        if (!connected) {
            InfoCard(title = "未连接 PC", body = "先在连接页启动监听并等待 PC Agent 连接后，再使用音频输出。")
        } else if (!caps.audio) {
            InfoCard(
                title = "音频输出未启用",
                body = "PC Agent 版本较低（<0.26.0），或当前 Windows 缺少 Media Foundation 组件" +
                    "（Windows N 版需安装 Media Feature Pack）。请升级/修复 PC 端并重连后启用。",
            )
        } else {
            // 开关按钮行：阶段驱动（IDLE/FAILED→开启，REQUESTING→请求中禁用，ACTIVE→停止，SUSPENDED→恢复）
            val label = when (ui.phase) {
                AudioPhase.IDLE -> "开启音频输出"
                AudioPhase.REQUESTING -> "请求中…"
                AudioPhase.ACTIVE -> "停止音频输出"
                AudioPhase.SUSPENDED -> "恢复音频输出"
                AudioPhase.FAILED -> "重试"
            }
            val turningOn = ui.phase != AudioPhase.ACTIVE && ui.phase != AudioPhase.SUSPENDED
            Button(
                onClick = { onToggle(turningOn) },
                enabled = ui.phase != AudioPhase.REQUESTING,
                colors = if (ui.phase == AudioPhase.ACTIVE) {
                    ButtonDefaults.buttonColors(containerColor = MaterialTheme.colorScheme.error)
                } else {
                    ButtonDefaults.buttonColors()
                },
                modifier = Modifier
                    .fillMaxWidth()
                    .testTag("audio_toggle"),
            ) { Text(label) }

            if (ui.message != null) {
                InfoCard(title = "提示", body = ui.message)
            }

            if (ui.cfg != null && (ui.phase == AudioPhase.ACTIVE || ui.phase == AudioPhase.SUSPENDED)) {
                Card(modifier = Modifier.fillMaxWidth()) {
                    Column(modifier = Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                        Text("流送状态", style = MaterialTheme.typography.titleSmall)
                        val codecName = if (ui.cfg.codec == 1) "AAC-LC" else "未知(${ui.cfg.codec})"
                        Text("编码：$codecName · ${ui.cfg.sampleRate}Hz · ${ui.cfg.channels} 声道 · ${ui.cfg.bitrateKbps}kbps")
                        Text("帧率：${ui.frameRate} 帧/s · 缓冲：${ui.bufferedMs}ms")
                        Text("已收 ${ui.framesReceived} 帧 · 欠载 ${ui.underrunCount} 次 · 丢弃 ${ui.droppedFrames} 帧")
                    }
                }
            }
        }

        InfoCard(
            title = "输出模式说明（在 PC 端设置）",
            body = "PC 端「设置 → 音频输出」可选两种路由，手机端操作完全相同：" +
                "① 镜像模式——手机同步播放 PC 当前声音，PC 扬声器照常出声；" +
                "② 驱动模式——PC 系统默认播放设备被接管到虚拟声卡（需装 VB-CABLE 等），" +
                "PC 扬声器静音、全部系统声音只经手机播放（停止/断开/退出 PC Agent 时自动还原）。" +
                "两者延迟相同，均由蓝牙链路决定（约 200–350ms），驱动模式不降低延迟。" +
                "手机端走媒体音量，与本地播放互不干扰。",
        )
    }
}

@Composable
private fun InfoCard(title: String, body: String) {
    Card(modifier = Modifier.fillMaxWidth()) {
        Column(modifier = Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
            Text(title, style = MaterialTheme.typography.titleSmall)
            Text(body, style = MaterialTheme.typography.bodySmall)
        }
    }
}

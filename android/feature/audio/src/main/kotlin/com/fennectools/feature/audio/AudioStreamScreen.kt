package com.fennectools.feature.audio

import com.fennectools.core.audio.*

import androidx.compose.foundation.layout.Arrangement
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
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.font.FontWeight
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
import com.fennectools.core.designsystem.components.MiDivider
import com.fennectools.core.designsystem.components.MiRow
import com.fennectools.core.protocol.Capabilities

/**
 * 音频页（0.33.0 起双区块）：
 * ①「音频输出」（0.26.0/0.28.0 行为不变）：连接/caps 降级卡 → 启停按钮 → 提示/流送状态卡；
 * ②「麦克风输入」（0.33.0 新增）：caps/权限门控 → 采集启停 → 上行统计/输入电平 → 使用说明。
 * 末尾共享镜像/驱动模式说明卡与互斥说明卡。
 *
 * 行为：AUDIO_REQ/AUDIO_STAT 与 MIC_REQ/MIC_STAT 各自独立状态机，可同时运行（全双工）；
 * 模式切换入口仍在 PC 端（0.28.0 决策：纯 PC 本地语义、协议零变更）。
 */
@Composable
fun AudioStreamScreen(
    caps: Capabilities,
    connected: Boolean,
    ui: AudioUiState,
    onToggle: (Boolean) -> Unit,
    micUi: MicUiState,
    hasMicPermission: Boolean,
    micPermissionBlocked: Boolean,
    onMicToggle: (Boolean) -> Unit,
    onRequestMicPermission: () -> Unit,
    onOpenMicSettings: () -> Unit,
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
        if (!connected) {
            InfoCard(title = "未连接 PC", body = "先在连接页启动监听并等待 PC Agent 连接后，再使用音频输出。")
        } else if (!caps.audio) {
            InfoCard(
                title = "音频输出未启用",
                body = "PC Agent 版本较低（<0.26.0），或当前 Windows 缺少 Media Foundation 组件" +
                    "（Windows N 版需安装 Media Feature Pack）。请升级/修复 PC 端并重连后启用。",
            )
        } else {
            // 阶段驱动按钮：IDLE/FAILED→开启，REQUESTING→请求中禁用，ACTIVE→停止，SUSPENDED→恢复
            val label = when (ui.phase) {
                AudioPhase.IDLE -> "开启音频输出"
                AudioPhase.REQUESTING -> "请求中…"
                AudioPhase.ACTIVE -> "停止音频输出"
                AudioPhase.SUSPENDED -> "恢复音频输出"
                AudioPhase.FAILED -> "重试"
            }
            val turningOn = ui.phase != AudioPhase.ACTIVE && ui.phase != AudioPhase.SUSPENDED
            MiButton(
                text = label,
                onClick = { onToggle(turningOn) },
                kind = if (ui.phase == AudioPhase.ACTIVE) MiButtonKind.Danger else MiButtonKind.Primary,
                iconRes = if (ui.phase == AudioPhase.ACTIVE) MiIcons.Pause else MiIcons.Play,
                enabled = ui.phase != AudioPhase.REQUESTING,
                modifier = Modifier
                    .fillMaxWidth()
                    .testTag("audio_toggle"),
            )

            val message = ui.message
            if (message != null) {
                InfoCard(title = "提示", body = message)
            }

            if (ui.cfg != null && (ui.phase == AudioPhase.ACTIVE || ui.phase == AudioPhase.SUSPENDED)) {
                StreamStatCard(ui)
            }
        }

        MicInputSection(
            caps = caps,
            connected = connected,
            ui = micUi,
            hasPermission = hasMicPermission,
            permissionBlocked = micPermissionBlocked,
            onToggle = onMicToggle,
            onRequestPermission = onRequestMicPermission,
            onOpenSettings = onOpenMicSettings,
        )

        ModeCard()
        InterlockCard()
    }
}

/** 0.33.0 麦克风输入区块（独立状态机；与音频输出可同时运行）。 */
@Composable
private fun MicInputSection(
    caps: Capabilities,
    connected: Boolean,
    ui: MicUiState,
    hasPermission: Boolean,
    permissionBlocked: Boolean,
    onToggle: (Boolean) -> Unit,
    onRequestPermission: () -> Unit,
    onOpenSettings: () -> Unit,
) {
    if (!connected) return

    Column(verticalArrangement = Arrangement.spacedBy(MiDimens.CardGap)) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            MiIcon(
                icon = MiIcons.Mic,
                contentDescription = null,
                modifier = Modifier.size(22.dp),
                tint = MiTokens.IconAudio,
            )
            Spacer(modifier = Modifier.width(8.dp))
            Text(
                text = "麦克风输入",
                style = MaterialTheme.typography.titleMedium,
            )
        }

        if (!caps.mic) {
            InfoCard(
                title = "PC 端未启用麦克风输入",
                body = "需要 PC Agent 0.33.0+、Windows Media Foundation AAC 解码器，且已安装" +
                    "虚拟声卡（VB-CABLE，与驱动模式同依赖）。请在 PC 端设置页确认「麦克风输入」" +
                    "状态后重新连接。",
            )
            return@Column
        }

        if (!hasPermission) {
            MiCard(modifier = Modifier.fillMaxWidth().testTag("mic_permission_card")) {
                Column(modifier = Modifier.padding(16.dp)) {
                    Text(
                        text = if (permissionBlocked) "麦克风权限已被拒绝" else "需要麦克风权限",
                        style = MaterialTheme.typography.titleSmall,
                    )
                    Spacer(modifier = Modifier.height(6.dp))
                    Text(
                        text = if (permissionBlocked) {
                            "已永久拒绝麦克风权限。请到系统设置 → 应用 → FennecTools → 权限中开启后再试。"
                        } else {
                            "开启后手机麦克风经蓝牙回传到 PC，由虚拟声卡交付给会议/语音软件。"
                        },
                        style = MaterialTheme.typography.bodySmall,
                        color = MiExt.textTertiary,
                    )
                    Spacer(modifier = Modifier.height(10.dp))
                    MiButton(
                        text = if (permissionBlocked) "去系统设置" else "授予麦克风权限",
                        onClick = if (permissionBlocked) onOpenSettings else onRequestPermission,
                        kind = MiButtonKind.Primary,
                        modifier = Modifier
                            .fillMaxWidth()
                            .testTag("mic_permission_request"),
                    )
                }
            }
        }

        val label = when (ui.phase) {
            MicPhase.IDLE -> "开启麦克风"
            MicPhase.REQUESTING -> "请求中…"
            MicPhase.ACTIVE -> "停止麦克风"
            MicPhase.FAILED -> "重试"
        }
        val active = ui.phase == MicPhase.ACTIVE
        MiButton(
            text = label,
            onClick = { onToggle(!active) },
            kind = if (active) MiButtonKind.Danger else MiButtonKind.Primary,
            iconRes = if (active) MiIcons.Pause else MiIcons.Mic,
            enabled = hasPermission && !permissionBlocked && ui.phase != MicPhase.REQUESTING,
            modifier = Modifier
                .fillMaxWidth()
                .testTag("mic_toggle"),
        )

        val message = ui.message
        if (message != null) {
            InfoCard(title = "麦克风提示", body = message)
        }

        if (active && ui.cfg != null) {
            MicStatCard(ui)
        }

        MicHelpCard()
    }
}

@Composable
private fun MicStatCard(ui: MicUiState) {
    val cfg = ui.cfg ?: return
    MiCard(modifier = Modifier.fillMaxWidth()) {
        Column(modifier = Modifier.fillMaxWidth().padding(16.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(text = "上行状态", modifier = Modifier.weight(1f), style = MaterialTheme.typography.titleSmall)
                MiBadge(
                    text = "上行 ${ui.frameRate} 帧/s",
                    tone = if (ui.frameRate >= 40) MiBadgeTone.Ok else MiBadgeTone.Warn,
                )
            }
            Spacer(modifier = Modifier.height(10.dp))
            val codecName = if (cfg.codec == 1) "AAC-LC" else "未知(${cfg.codec})"
            StatLine(
                label = "编码格式",
                value = "$codecName · ${cfg.sampleRate}Hz · ${cfg.channels} 声道 · ${cfg.bitrateKbps}kbps",
            )
            StatLine(label = "已发送", value = "${ui.framesSent} 帧 · ${ui.bytesSent / 1024} KB")
            StatLine(label = "PC 渲染缓冲", value = "${ui.bufferedMs}ms")
            StatLine(label = "PC 欠载 / 丢弃", value = "${ui.underrunCount} / ${ui.droppedFrames}")
            Spacer(modifier = Modifier.height(6.dp))
            LinearProgressIndicator(
                progress = { ui.levelPercent / 100f },
                modifier = Modifier.fillMaxWidth().height(4.dp).testTag("mic_level"),
                color = MaterialTheme.colorScheme.primary,
                trackColor = MiExt.track,
            )
            Spacer(modifier = Modifier.height(6.dp))
            Text(
                text = "输入电平 ${ui.levelPercent}%",
                style = MaterialTheme.typography.bodySmall,
                color = MiExt.textTertiary,
            )
        }
    }
}

@Composable
private fun MicHelpCard() {
    MiCard(modifier = Modifier.fillMaxWidth()) {
        MiRow(
            leading = {
                MiIcon(
                    icon = MiIcons.Info,
                    contentDescription = null,
                    modifier = Modifier.size(24.dp),
                    tint = MiExt.textTertiary,
                )
            },
            title = "使用说明",
            subtitle = "PC 需安装 VB-CABLE；会议/语音软件选择 CABLE Output 为麦克风" +
                "（PC 端设置页可自动接管默认录音设备）。同时开音频输出时建议使用耳机，避免回声。",
        )
    }
}

/** 双模式说明（镜像=蓝 / 驱动=绿；切换入口在 PC 端）。 */
@Composable
private fun ModeCard() {
    MiCard(modifier = Modifier.fillMaxWidth()) {
        MiRow(
            title = "驱动模式 · 手机成为 PC 声卡",
            subtitle = "PC 默认输出接管到虚拟声卡，全系统声音只走手机（需 VB-CABLE / VAC）",
            leading = {
                MiIcon(
                    icon = MiIcons.Tablet,
                    contentDescription = null,
                    modifier = Modifier.size(24.dp),
                    tint = MiTokens.IconClip,
                )
            },
        )
        MiDivider(startIndent = 58.dp, endIndent = 18.dp)
        MiRow(
            title = "镜像模式 · PC 与手机同时出声",
            subtitle = "PC 正常播放，同时把声音镜像推送到手机",
            leading = {
                MiIcon(
                    icon = MiIcons.Audio,
                    contentDescription = null,
                    modifier = Modifier.size(24.dp),
                    tint = MiTokens.IconAccent,
                )
            },
        )
        Text(
            text = "切换在 PC 端「设置 → 音频输出」；两者延迟相同，均由蓝牙链路决定（约 200–350ms）。",
            modifier = Modifier.padding(start = 18.dp, end = 18.dp, bottom = 14.dp),
            style = MaterialTheme.typography.bodySmall.copy(fontSize = 12.sp, lineHeight = 18.sp),
            color = MiExt.textTertiary,
        )
    }
}

/** 文件互传互斥 + 音量说明。 */
@Composable
private fun InterlockCard() {
    MiCard(modifier = Modifier.fillMaxWidth()) {
        MiRow(
            leading = {
                MiIcon(
                    icon = MiIcons.Info,
                    contentDescription = null,
                    modifier = Modifier.size(24.dp),
                    tint = MiExt.textTertiary,
                )
            },
            title = "互斥与音量",
            subtitle = "文件互传期间音频自动挂起，结束后自动恢复（协议级互斥）；" +
                "手机端走媒体音量，与本地播放互不干扰。",
        )
    }
}

@Composable
private fun StreamStatCard(ui: AudioUiState) {
    val cfg = ui.cfg ?: return
    MiCard(modifier = Modifier.fillMaxWidth()) {
        Column(modifier = Modifier.fillMaxWidth().padding(16.dp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(
                    text = "流送状态",
                    modifier = Modifier.weight(1f),
                    style = MaterialTheme.typography.titleSmall,
                )
                MiBadge(
                    text = if (ui.underrunCount == 0) "实时 · 零欠载" else "实时 · 欠载 ${ui.underrunCount} 次",
                    tone = if (ui.underrunCount == 0) MiBadgeTone.Ok else MiBadgeTone.Warn,
                )
            }
            Spacer(modifier = Modifier.height(10.dp))
            val codecName = if (cfg.codec == 1) "AAC-LC" else "未知(${cfg.codec})"
            StatLine(
                label = "采样格式",
                value = "$codecName · ${cfg.sampleRate}Hz · ${cfg.channels} 声道 · ${cfg.bitrateKbps}kbps",
            )
            StatLine(label = "帧率", value = "${ui.frameRate} 帧/s")
            StatLine(label = "缓冲液位", value = "${ui.bufferedMs}ms")
            Spacer(modifier = Modifier.height(6.dp))
            LinearProgressIndicator(
                progress = { (ui.bufferedMs / 120f).coerceIn(0f, 1f) },
                modifier = Modifier.fillMaxWidth().height(4.dp),
                color = MaterialTheme.colorScheme.primary,
                trackColor = MiExt.track,
            )
            Spacer(modifier = Modifier.height(8.dp))
            Text(
                text = "已收 ${ui.framesReceived} 帧 · 欠载 ${ui.underrunCount} 次 · 丢弃 ${ui.droppedFrames} 帧",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
    }
}

@Composable
private fun StatLine(label: String, value: String) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .padding(vertical = 5.dp),
        horizontalArrangement = Arrangement.SpaceBetween,
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(
            text = label,
            style = MaterialTheme.typography.bodySmall.copy(fontSize = 13.sp),
            color = MaterialTheme.colorScheme.onSurfaceVariant,
        )
        Spacer(modifier = Modifier.width(12.dp))
        Text(
            text = value,
            style = MaterialTheme.typography.bodySmall.copy(
                fontSize = 13.5.sp,
                fontWeight = FontWeight.SemiBold,
            ),
        )
    }
}

@Composable
private fun InfoCard(title: String, body: String) {
    MiCard(modifier = Modifier.fillMaxWidth()) {
        Column(
            modifier = Modifier.padding(18.dp),
            verticalArrangement = Arrangement.spacedBy(6.dp),
        ) {
            Text(title, style = MaterialTheme.typography.titleSmall)
            Text(
                body,
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
    }
}
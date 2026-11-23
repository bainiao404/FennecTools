package com.simpletouch.app

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Slider
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import kotlin.math.roundToInt

/**
 * 设置页（M2 触摸板参数 + 0.15.0/0.15.3 音效开关与音量 + 0.17.0 震动开关与强度；
 * 0.18.0 自 MainActivity 抽出独立文件）。改动即时生效并由 SettingsStore 落盘 JSON；
 * 反馈两开关只管触发路径（弹层试听/试震不受限）。
 */
@Composable
fun SettingsScreen(store: SettingsStore) {
    val config = store.config

    Column(
        modifier = Modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(16.dp),
    ) {
        Text("设置", style = MaterialTheme.typography.titleMedium)

        Text("指针灵敏度  %.1f×".format(config.sensitivity), style = MaterialTheme.typography.bodyMedium)
        Slider(
            value = config.sensitivity,
            onValueChange = { store.update(sensitivity = (it * 10).toInt() / 10f) },
            valueRange = 0.5f..3f,
            steps = 24, // 0.1 步进
        )
        Text("提示：Windows 指针加速会再叠加（综合 ≈2.2×），感觉过快就把滑杆调低", style = MaterialTheme.typography.bodySmall)

        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Column {
                Text("自然滚动", style = MaterialTheme.typography.bodyMedium)
                Text(
                    if (config.naturalScroll) "开：内容随手指示方向" else "关：传统滚轮方向",
                    style = MaterialTheme.typography.bodySmall,
                )
            }
            Switch(
                checked = config.naturalScroll,
                onCheckedChange = { store.update(naturalScroll = it) },
            )
        }

        Text("滚动阈值  %.0f px/格".format(config.scrollThreshold), style = MaterialTheme.typography.bodyMedium)
        Slider(
            value = config.scrollThreshold,
            onValueChange = { store.update(scrollThreshold = ((it / 4).toInt() * 4f)) },
            valueRange = 8f..64f,
            steps = 13, // 4 px 步进
        )

        // 触发音效总开关（0.15.0）：只管快捷键触发路径，编辑器里试听/导入不受限
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Column {
                Text("触发音效", style = MaterialTheme.typography.bodyMedium)
                Text(
                    if (store.soundEnabled) "开：快捷键触发时播放所配音效" else "关：触发静默（弹层试听不受影响）",
                    style = MaterialTheme.typography.bodySmall,
                )
            }
            Switch(
                checked = store.soundEnabled,
                onCheckedChange = { store.updateSoundEnabled(it) },
            )
        }

        // 音效音量（0.15.3）：触发与试听统一增益，5% 步进（roundToInt 防浮点向下取整偏差）
        Text("音效音量  ${(store.soundVolume * 100).roundToInt()}%", style = MaterialTheme.typography.bodyMedium)
        Slider(
            value = store.soundVolume,
            onValueChange = { store.updateSoundVolume(((it * 20).roundToInt() / 20f)) },
            valueRange = 0f..1f,
            steps = 19, // 5% 步进
        )

        // 触发震动总开关（0.17.0）：只管快捷键触发路径，弹层试震/编辑器不受限
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Column {
                Text("触发震动", style = MaterialTheme.typography.bodyMedium)
                Text(
                    if (store.vibrationEnabled) "开：快捷键触发时本地震动" else "关：触发不震（弹层试震不受影响）",
                    style = MaterialTheme.typography.bodySmall,
                )
            }
            Switch(
                checked = store.vibrationEnabled,
                onCheckedChange = { store.updateVibrationEnabled(it) },
            )
        }

        // 震动强度（0.17.0）：振幅缩放增益，5% 步进；无振幅控制硬件被系统忽略
        Text("震动强度  ${(store.vibrationIntensity * 100).roundToInt()}%", style = MaterialTheme.typography.bodyMedium)
        Slider(
            value = store.vibrationIntensity,
            onValueChange = { store.updateVibrationIntensity(((it * 20).roundToInt() / 20f)) },
            valueRange = 0f..1f,
            steps = 19, // 5% 步进
        )

        // 剪贴板同步总开关（0.30.0）：关=丢弃 PC 推送（图片回 ACK 4），历史不再增长
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Column {
                Text("PC 剪贴板同步", style = MaterialTheme.typography.bodyMedium)
                Text(
                    if (store.clipboardEnabled) "开：PC 复制的文本/图片自动同步到「剪贴板」页"
                    else "关：忽略 PC 推送（不占链路、不写历史）",
                    style = MaterialTheme.typography.bodySmall,
                )
            }
            Switch(
                checked = store.clipboardEnabled,
                onCheckedChange = { store.updateClipboardEnabled(it) },
            )
        }
    }
}

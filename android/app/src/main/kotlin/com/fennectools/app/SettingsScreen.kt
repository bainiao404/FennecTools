package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.fennectools.core.designsystem.MiDimens
import com.fennectools.core.designsystem.MiExt
import com.fennectools.core.designsystem.MiIcon
import com.fennectools.core.designsystem.MiIcons
import com.fennectools.core.designsystem.MiThemeMode
import com.fennectools.core.designsystem.MiTokens
import com.fennectools.core.designsystem.components.MiCard
import com.fennectools.core.designsystem.components.MiDivider
import com.fennectools.core.designsystem.components.MiGroupHeader
import com.fennectools.core.designsystem.components.MiRow
import com.fennectools.core.designsystem.components.MiSegmented
import com.fennectools.core.designsystem.components.MiSlider
import kotlin.math.roundToInt

/**
 * 设置页（0.32.0 P2 MIUI 分组卡片版）。
 *
 * 保留 0.31.0 的全部行为：8 项配置即时 `store.update*` 落盘、滑杆量化 steps 不变、
 * 音效/震动子项随总开关显隐、MIUI Switch/Slider 的测试注入路径不变（SetProgress）。
 */
@Composable
fun SettingsScreen(store: SettingsStore) {
    val config = store.config
    val context = LocalContext.current
    val versionName = remember {
        runCatching { context.packageManager.getPackageInfo(context.packageName, 0).versionName }
            .getOrNull() ?: ""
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
        verticalArrangement = Arrangement.spacedBy(MiDimens.GroupGap),
    ) {
        // 外观（P6）：主题模式三选（跟随系统/浅色/深色），即时生效并落盘
        SettingsGroup("外观") {
            ThemeModeSettingRow(store = store)
        }

        // 触摸板
        SettingsGroup("触摸板") {
            SliderSettingRow(
                icon = MiIcons.Gauge,
                iconTint = MiTokens.IconAccent,
                title = "指针灵敏度",
                valueText = "%.1f×".format(config.sensitivity),
                value = config.sensitivity,
                valueRange = 0.5f..3f,
                steps = 24, // 0.1 步进
                onValueChange = { store.update(sensitivity = (it * 10).toInt() / 10f) },
                subtitle = "提示：Windows 指针加速会再叠加（综合 ≈2.2×），感觉过快就把滑杆调低",
            )
            SettingsDivider()
            SwitchSettingRow(
                icon = MiIcons.Rotate,
                iconTint = MiTokens.IconText,
                title = "自然滚动",
                subtitle = if (config.naturalScroll) "开：内容随手指示方向" else "关：传统滚轮方向",
                checked = config.naturalScroll,
                onCheckedChange = { store.update(naturalScroll = it) },
            )
            SettingsDivider()
            SliderSettingRow(
                icon = MiIcons.Scroll,
                iconTint = MiTokens.IconAudio,
                title = "滚动阈值",
                valueText = "%.0f px/格".format(config.scrollThreshold),
                value = config.scrollThreshold,
                valueRange = 8f..64f,
                steps = 13, // 4 px 步进
                onValueChange = { store.update(scrollThreshold = ((it / 4).toInt() * 4f)) },
            )
        }

        // 触发反馈：子项随总开关显隐（参考稿 v-if 语义）
        SettingsGroup("触发反馈") {
            SwitchSettingRow(
                icon = MiIcons.Note,
                iconTint = MiTokens.IconFile,
                title = "触发音效",
                subtitle = if (store.soundEnabled) "开：快捷键触发时播放所配音效" else "关：触发静默（弹层试听不受影响）",
                checked = store.soundEnabled,
                onCheckedChange = { store.updateSoundEnabled(it) },
            )
            if (store.soundEnabled) {
                SettingsDivider()
                SliderSettingRow(
                    icon = MiIcons.VolUp,
                    iconTint = MiExt.textTertiary,
                    title = "音效音量",
                    valueText = "${(store.soundVolume * 100).roundToInt()}%",
                    value = store.soundVolume,
                    valueRange = 0f..1f,
                    steps = 19, // 5% 步进
                    onValueChange = { store.updateSoundVolume((it * 20).roundToInt() / 20f) },
                )
            }
            SettingsDivider()
            SwitchSettingRow(
                icon = MiIcons.Vibration,
                iconTint = MiTokens.IconVibe,
                title = "触发震动",
                subtitle = if (store.vibrationEnabled) "开：快捷键触发时本地震动" else "关：触发不震（弹层试震不受影响）",
                checked = store.vibrationEnabled,
                onCheckedChange = { store.updateVibrationEnabled(it) },
            )
            if (store.vibrationEnabled) {
                SettingsDivider()
                SliderSettingRow(
                    icon = MiIcons.Tune,
                    iconTint = MiExt.textTertiary,
                    title = "震动强度",
                    valueText = "${(store.vibrationIntensity * 100).roundToInt()}%",
                    value = store.vibrationIntensity,
                    valueRange = 0f..1f,
                    steps = 19, // 5% 步进
                    onValueChange = { store.updateVibrationIntensity((it * 20).roundToInt() / 20f) },
                )
            }
        }

        // 剪贴板
        SettingsGroup("剪贴板") {
            SwitchSettingRow(
                icon = MiIcons.Clipboard,
                iconTint = MiTokens.IconClip,
                title = "PC 剪贴板同步",
                subtitle = if (store.clipboardEnabled) "开：PC 表快照/增量同步到「剪贴板」页"
                else "关：忽略 PC 表镜像（安卓表仍可本地使用）",
                checked = store.clipboardEnabled,
                onCheckedChange = { store.updateClipboardEnabled(it) },
            )
            SwitchSettingRow(
                icon = MiIcons.Clipboard,
                iconTint = MiTokens.IconClip,
                title = "本机剪贴板采集",
                subtitle = if (store.clipboardLocalCaptureEnabled) "开：仅前台记录安卓复制的文本/图片"
                else "关：安卓表不再记录本机复制",
                checked = store.clipboardLocalCaptureEnabled,
                onCheckedChange = { store.updateClipboardLocalCaptureEnabled(it) },
            )
        }

        // 局域网（0.37.0 P4：直连/自动连接/周期发现）
        SettingsGroup("局域网") {
            SwitchSettingRow(
                icon = MiIcons.Link,
                iconTint = MiTokens.IconAccent,
                title = "局域网直连",
                subtitle = if (store.lanClientEnabled) "开：允许配对与局域网连接" else "关：只保留蓝牙通道",
                checked = store.lanClientEnabled,
                onCheckedChange = { store.updateLanClientEnabled(it) },
            )
            SettingsDivider()
            SwitchSettingRow(
                icon = MiIcons.Rotate,
                iconTint = MiTokens.IconText,
                title = "自动连接",
                subtitle = "开：未连接时优先尝试已配对 PC；失败后接受蓝牙兜底",
                checked = store.lanAutoConnect,
                onCheckedChange = { store.updateLanAutoConnect(it) },
            )
            SettingsDivider()
            SwitchSettingRow(
                icon = MiIcons.Gauge,
                iconTint = MiTokens.IconFile,
                title = "后台周期发现",
                subtitle = if (store.lanDiscoveryPeriodic) "开：监听期间每 60 秒扫描附近 PC" else "关：仅手动「发现附近 PC」",
                checked = store.lanDiscoveryPeriodic,
                onCheckedChange = { store.updateLanDiscoveryPeriodic(it) },
            )
        }

        // 关于
        SettingsGroup("关于") {
            MiRow(
                title = "版本",
                leading = {
                    MiIcon(
                        icon = MiIcons.Info,
                        contentDescription = null,
                        modifier = Modifier.size(24.dp),
                        tint = MiExt.textTertiary,
                    )
                },
                trailing = {
                    Text(
                        text = versionName.ifEmpty { "—" },
                        style = MaterialTheme.typography.bodySmall.copy(fontWeight = FontWeight.SemiBold),
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                },
            )
        }
    }
}

/** 卡外分组标题 + 卡内行（组间距由外层 spacedBy 控制）。 */
@Composable
private fun SettingsGroup(title: String, content: @Composable ColumnScope.() -> Unit) {
    Column(modifier = Modifier.fillMaxWidth()) {
        MiGroupHeader(title)
        MiCard(modifier = Modifier.fillMaxWidth()) {
            content()
        }
    }
}

/** 行分隔线：起点对齐标题列（18dp 内边距 + 26dp 图标位 + 14dp 间距 = 58dp）。 */
@Composable
private fun SettingsDivider() {
    MiDivider(startIndent = 58.dp, endIndent = 18.dp)
}

/**
 * 外观模式行（0.32.0 P6）：标题 + 当前值 + 三段实心分段选择器。
 * 语义与 settings.json `themeMode` 一一对应；选中即 `store.updateThemeMode`（即时重组 + 落盘）。
 */
@Composable
private fun ThemeModeSettingRow(store: SettingsStore) {
    val labels = listOf("跟随系统", "浅色", "深色")
    Column(
        modifier = Modifier
            .fillMaxWidth()
            .padding(start = 18.dp, end = 18.dp, top = 13.dp, bottom = 14.dp),
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Box(modifier = Modifier.size(26.dp), contentAlignment = Alignment.Center) {
                MiIcon(
                    icon = MiIcons.Moon,
                    contentDescription = null,
                    modifier = Modifier.size(24.dp),
                    tint = MiTokens.IconAccent,
                )
            }
            Spacer(modifier = Modifier.width(14.dp))
            Text(
                text = "深色模式",
                modifier = Modifier.weight(1f),
                style = MaterialTheme.typography.bodyMedium,
                color = MaterialTheme.colorScheme.onSurface,
            )
            Text(
                text = labels[store.themeMode.ordinal],
                style = MaterialTheme.typography.bodySmall.copy(
                    fontSize = 13.sp,
                    fontWeight = FontWeight.SemiBold,
                ),
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
        MiSegmented(
            options = labels,
            selectedIndex = store.themeMode.ordinal,
            onSelect = { store.updateThemeMode(MiThemeMode.entries[it]) },
            modifier = Modifier
                .fillMaxWidth()
                .padding(top = 10.dp)
                .testTag("settings_theme_mode"),
        )
        Text(
            text = "跟随系统：随 MIUI 深色模式自动切换；手动选择将固定当前外观",
            style = MaterialTheme.typography.bodySmall,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
        )
    }
}

@Composable
private fun SwitchSettingRow(
    icon: Int,
    iconTint: Color,
    title: String,
    subtitle: String,
    checked: Boolean,
    onCheckedChange: (Boolean) -> Unit,
) {
    MiRow(
        title = title,
        subtitle = subtitle,
        leading = {
            MiIcon(
                icon = icon,
                contentDescription = null,
                modifier = Modifier.size(24.dp),
                tint = iconTint,
            )
        },
        trailing = {
            Switch(
                checked = checked,
                onCheckedChange = onCheckedChange,
                colors = miSwitchColors(),
            )
        },
    )
}

/**
 * 滑杆行：标题 + 实时数值同行，滑杆独占下一行（参考稿 `.mi-row.col`）。
 * Slider 的 valueRange/steps/onValueChange 与旧版逐字段一致，SetProgress 测试路径不变。
 */
@Composable
private fun SliderSettingRow(
    icon: Int,
    iconTint: Color,
    title: String,
    valueText: String,
    value: Float,
    valueRange: ClosedFloatingPointRange<Float>,
    steps: Int,
    onValueChange: (Float) -> Unit,
    subtitle: String? = null,
) {
    Column(
        modifier = Modifier
            .fillMaxWidth()
            .padding(start = 18.dp, end = 18.dp, top = 13.dp, bottom = 14.dp),
    ) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Box(modifier = Modifier.size(26.dp), contentAlignment = Alignment.Center) {
                MiIcon(
                    icon = icon,
                    contentDescription = null,
                    modifier = Modifier.size(24.dp),
                    tint = iconTint,
                )
            }
            Spacer(modifier = Modifier.width(14.dp))
            Text(
                text = title,
                modifier = Modifier.weight(1f),
                style = MaterialTheme.typography.bodyMedium,
                color = MaterialTheme.colorScheme.onSurface,
            )
            Text(
                text = valueText,
                style = MaterialTheme.typography.bodySmall.copy(
                    fontSize = 13.sp,
                    fontWeight = FontWeight.SemiBold,
                ),
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
        MiSlider(
            value = value,
            onValueChange = onValueChange,
            modifier = Modifier
                .fillMaxWidth()
                .padding(top = 2.dp),
            valueRange = valueRange,
            steps = steps,
        )
        if (subtitle != null) {
            Text(
                text = subtitle,
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
    }
}

/** MIUI 开关：选中=强调色轨、白色拇指；未选中=14% 中性轨。 */
@Composable
private fun miSwitchColors() = SwitchDefaults.colors(
    checkedThumbColor = Color.White,
    checkedTrackColor = MaterialTheme.colorScheme.primary,
    checkedBorderColor = MaterialTheme.colorScheme.primary,
    uncheckedThumbColor = Color.White,
    uncheckedTrackColor = MiExt.track,
    uncheckedBorderColor = Color.Transparent,
)
package com.fennectools.feature.workspace

import com.fennectools.core.workspace.*

import android.net.Uri
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import com.fennectools.core.designsystem.MiIcons
import com.fennectools.core.designsystem.MiTokens
import kotlin.math.roundToInt

/**
 * 音效选择面板（0.15.0 弹层；0.19.0 改为统一属性面板内切 pane，确认制→实时回写）：
 * 内置音效组 + 自定义音效组（试听/选用/删除）+「无（静音）」+ 组件音量滑杆 + SAF 导入音频。
 *
 * - 选中/音量/清除/导入/删除全部经 [onApply] **实时落草稿**（无面板内保存按钮），
 *   「返回」仅切回主面板
 * - 音量滑杆初始值=[initialVolume] ?? [globalVolume]；拖动即视为自定义（覆盖全局），
 *   「跟随全局」回退（仅已自定义时显示）；试听传入当前滑杆值即时验证音量手感
 * - 导入在 [onImport]（app 层 SoundEffectPlayer.importSound，同步 IO）内完成复制/消毒/限长，
 *   结果主线程回填：成功自动选中并回写、失败面板内提示
 * - 删除自定义音效时若正被选中则自动回落「无」并回写，防悬挂引用（播放侧另有静默兜底）
 * - 试听/导入不受设置页「触发音效」总开关限制（开关只管触发路径）
 * - testTag 与 0.18.0 保持一致；「sound_save_btn」随确认制退役
 */
@Composable
internal fun SoundPickPane(
    initial: String?,
    initialVolume: Float?,
    sounds: List<ResourceItem>,
    globalVolume: Float,
    onPreview: (String, Float?) -> Unit,
    onDelete: (String) -> Unit,
    onImport: ((Uri) -> String?)?,
    onApply: (String?, Float?) -> Unit,
    onBack: () -> Unit,
) {
    var selected by remember { mutableStateOf(initial) }
    // 组件音量（0.15.4）：null=跟随全局；滑杆拖动=自定义，按钮回退
    var volume by remember { mutableStateOf(initialVolume ?: globalVolume) }
    var volumeCustomized by remember { mutableStateOf(initialVolume != null) }
    var importError by remember { mutableStateOf<String?>(null) }
    val launchImport = rememberImportAction(
        mimeTypes = arrayOf("audio/*"),
        onImport = onImport,
        onSuccess = { newId ->
            selected = newId
            importError = null
            onApply(selected, if (volumeCustomized) volume else null)
        },
        onError = { importError = "导入失败：仅支持音频文件，且不超过 2MB" },
    )
    val builtins = sounds.filter { it.builtin }
    val customs = sounds.filterNot { it.builtin }
    val previewGain = if (volumeCustomized) volume else null

    Text("选择音效", style = MaterialTheme.typography.titleMedium)
    // 返回置于顶部恒可见（0.16.0 经验：底部关键操作会被 560dp 滚动区裁剪——
    // 「跟随全局」按钮出现时内容超屏，底部返回滚出视口）
    Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.End) {
        TextButton(onClick = onBack) { Text("返回") }
    }
    Text(
        "快捷键触发时手机本地播放（不影响发送）；旋钮/滚轮慢转每格一声、快甩合并一声，摇杆不播",
        style = MaterialTheme.typography.bodySmall,
        color = MaterialTheme.colorScheme.onSurfaceVariant,
    )

    if (builtins.isNotEmpty()) {
        Text(
            "内置",
            style = MaterialTheme.typography.labelMedium,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
        )
        builtins.forEach { item ->
            ResourceOptionRow(
                tag = "sound_row_${item.id}",
                label = item.label,
                selected = selected == item.id,
                previewLabel = "试听",
                onPick = {
                    selected = item.id
                    onApply(selected, if (volumeCustomized) volume else null)
                },
                onPreview = { onPreview(item.id, previewGain) },
                leadingIcon = MiIcons.Note,
                leadingTint = MiTokens.IconFile,
            )
        }
    }

    if (customs.isNotEmpty()) {
        Text(
            "自定义",
            style = MaterialTheme.typography.labelMedium,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
        )
        customs.forEach { item ->
            ResourceOptionRow(
                tag = "sound_row_${item.id}",
                label = item.label,
                selected = selected == item.id,
                previewLabel = "试听",
                onPick = {
                    selected = item.id
                    onApply(selected, if (volumeCustomized) volume else null)
                },
                onPreview = { onPreview(item.id, previewGain) },
                leadingIcon = MiIcons.Note,
                leadingTint = MiTokens.IconFile,
                onDelete = {
                    if (selected == item.id) {
                        selected = null
                        onApply(null, if (volumeCustomized) volume else null)
                    }
                    onDelete(item.id)
                },
            )
        }
    }

    // 无（静音）：清除音效标识
    ClearOptionRow(
        label = "无（静音）",
        selected = selected == null,
        tag = "sound_row_none",
        onClear = {
            selected = null
            onApply(null, if (volumeCustomized) volume else null)
        },
    )

    // 组件音量（0.15.4）：拖动=自定义（覆盖全局）；「跟随全局」回退
    Row(
        modifier = Modifier.fillMaxWidth(),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Text("音量", style = MaterialTheme.typography.labelMedium)
        Text(
            "${(volume * 100).roundToInt()}%",
            style = MaterialTheme.typography.labelMedium,
            modifier = Modifier.testTag("sound_volume_label"),
        )
        if (volumeCustomized) {
            TextButton(
                onClick = {
                    volumeCustomized = false
                    volume = globalVolume
                    onApply(selected, null)
                },
                modifier = Modifier.testTag("sound_follow_global_btn"),
            ) { Text("跟随全局") }
        }
    }
    QuantizedSlider(
        value = volume,
        onValueChange = {
            volumeCustomized = true
            volume = it
            onApply(selected, it)
        },
        range = 0f..1f,
        step = VOLUME_STEP,
        modifier = Modifier.testTag("sound_volume_slider"),
    )

    if (onImport != null) {
        TextButton(
            onClick = launchImport,
            modifier = Modifier.testTag("sound_import_btn"),
        ) { Text("导入音频文件…") }
    }
    importError?.let {
        Text(it, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.error)
    }
}

/** 音量/强度类滑杆步进（5%）。 */
internal const val VOLUME_STEP = 0.05f

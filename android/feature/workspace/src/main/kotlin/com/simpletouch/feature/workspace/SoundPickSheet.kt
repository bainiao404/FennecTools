package com.simpletouch.feature.workspace

import android.net.Uri
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.material3.Button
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
import kotlin.math.roundToInt

/**
 * 音效选择弹层打开状态（0.15.0）：[editingId]=被编辑组件 id，[initial]=当前音效标识
 * （null=静音）；[initialVolume]=组件音量（0.15.4，null=跟随全局）。
 */
internal data class SoundSheetRequest(
    val editingId: Long,
    val initial: String?,
    val initialVolume: Float? = null,
)

/**
 * 触发音效选择弹层（0.15.0；0.18.0 基于弹层共用件重构，行为与 testTag 不变）：
 * 内置音效组 + 自定义音效组（试听/选用/删除）+「无（静音）」+ 组件音量滑杆（0.15.4）
 * + SAF 导入音频文件。
 *
 * - 保存回写经 [onSave]（sound=null 清除音效；volume=null=跟随设置页全局音量），
 *   由 WorkspaceScreen 落草稿
 * - 音量滑杆初始值=组件音量 ?? [globalVolume]；拖动即视为自定义，「跟随全局」按钮
 *   回退（仅已自定义时显示）；试听传入当前滑杆值即时验证音量手感
 * - 导入在 [onImport]（app 层 SoundEffectPlayer.importSound，同步 IO）内完成复制/消毒/限长，
 *   结果主线程回填：成功自动选中新音效、失败弹层内提示（不关闭弹层）
 * - 删除自定义音效时若正被选中则自动回落「无」，防保存悬挂引用（播放侧另有静默兜底）
 * - 弹层内不叠二级弹窗（0.12.0 经验 #36）；行内 TextButton 自带点击消费不触发行选中
 * - 导入音频属于用户主动行为，试听/导入不受设置页「触发音效」总开关限制（开关只管触发路径）
 */
@Composable
internal fun SoundPickSheet(
    request: SoundSheetRequest,
    sounds: List<ResourceItem>,
    globalVolume: Float,
    onPreview: (String, Float?) -> Unit,
    onDelete: (String) -> Unit,
    onImport: ((Uri) -> String?)?,
    onSave: (String?, Float?) -> Unit,
    onDismiss: () -> Unit,
) {
    var selected by remember(request) { mutableStateOf(request.initial) }
    // 组件音量（0.15.4）：null=跟随全局；滑杆拖动=自定义，按钮回退
    var volume by remember(request) { mutableStateOf(request.initialVolume ?: globalVolume) }
    var volumeCustomized by remember(request) { mutableStateOf(request.initialVolume != null) }
    var importError by remember { mutableStateOf<String?>(null) }
    val launchImport = rememberImportAction(
        mimeTypes = arrayOf("audio/*"),
        onImport = onImport,
        onSuccess = { newId ->
            selected = newId
            importError = null
        },
        onError = { importError = "导入失败：仅支持音频文件，且不超过 2MB" },
    )
    val builtins = sounds.filter { it.builtin }
    val customs = sounds.filterNot { it.builtin }
    val previewGain = if (volumeCustomized) volume else null

    SheetDialog(onDismiss = onDismiss, tag = "sound_pick_sheet") {
        Text("触发音效", style = MaterialTheme.typography.titleMedium)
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
                    onPick = { selected = item.id },
                    onPreview = { onPreview(item.id, previewGain) },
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
                    onPick = { selected = item.id },
                    onPreview = { onPreview(item.id, previewGain) },
                    onDelete = {
                        if (selected == item.id) selected = null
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
            onClear = { selected = null },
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

        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.End,
        ) {
            TextButton(onClick = onDismiss) { Text("取消") }
            Button(
                onClick = {
                    onSave(selected, if (volumeCustomized) volume else null)
                    onDismiss()
                },
                modifier = Modifier.testTag("sound_save_btn"),
            ) { Text("保存") }
        }
    }
}

/** 音量/强度类滑杆步进（5%）。 */
internal const val VOLUME_STEP = 0.05f

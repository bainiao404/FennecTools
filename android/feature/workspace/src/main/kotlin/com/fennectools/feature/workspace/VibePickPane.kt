package com.fennectools.feature.workspace

import com.fennectools.core.workspace.*

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.material3.Button
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import com.fennectools.core.designsystem.MiIcons
import com.fennectools.core.designsystem.MiTokens
import kotlin.math.roundToInt
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

/** 编辑器草稿（0.17.0）：非 null 时面板整体切到编辑视图（同弹层内容切换，0.12.0 经验 #36）。 */
private data class VibeDraft(
    val name: String,
    val segments: List<VibeSegment>,
)

/**
 * 震动模式选择面板（0.17.0 弹层；0.19.0 改为统一属性面板内切 pane，确认制→实时回写）：
 * 内置模式组 + 自定义模式组（试震/选用/编辑/删除）+「无（不震）」+ 组件强度滑杆 +
 * 自定义波形编辑器（面板内切：名称+段序列[强度/时长]+试震+保存文件）。
 *
 * - 选中/强度/清除/导入式保存/删除经 [onApply] **实时落草稿**（无列表内保存按钮），
 *   「返回」仅切回主面板；编辑器「保存」=保存自定义模式文件并自动选中（同步 IO，
 *   结果主线程回填——重名避让=每次保存新文件，旧文件可删）
 * - 强度滑杆初始值=[initialIntensity] ?? [globalIntensity]；拖动即视为自定义（覆盖全局），
 *   「跟随全局」回退（仅已自定义时显示）；试震传入当前滑杆值即时验证强度手感
 * - 编辑器「试震」播放未保存草稿经 [onPreviewDraft]（app 层 playSegments 同源缩放）；
 *   试震/编辑不受设置页「触发震动」总开关限制（开关只管触发路径）
 * - [supportsAmplitudeControl]=设备支持振幅调节（false 时编辑视图提示强度将被忽略，
 *   仅节奏生效——系统对无振幅控制硬件自动忽略 amplitudes，无需播放侧分支）
 * - 编辑视图点外部/返回键回主面板（草稿丢弃，与旧弹层关闭等价——草稿本就不落盘）
 * - testTag 与 0.18.0 保持一致；「vibe_save_btn」随确认制退役
 */
@Composable
internal fun VibePickPane(
    initial: String?,
    initialIntensity: Float?,
    patterns: List<ResourceItem>,
    globalIntensity: Float,
    supportsAmplitudeControl: Boolean,
    onPreview: (String, Float?) -> Unit,
    onPreviewDraft: (List<VibeSegment>, Float) -> Unit,
    onDelete: (String) -> Unit,
    onSaveCustom: (String, List<VibeSegment>) -> String?,
    onApply: (String?, Float?) -> Unit,
    onBack: () -> Unit,
) {
    var selected by remember { mutableStateOf(initial) }
    // 组件强度（0.17.0）：null=跟随全局；滑杆拖动=自定义，按钮回退
    var intensity by remember { mutableStateOf(initialIntensity ?: globalIntensity) }
    var intensityCustomized by remember { mutableStateOf(initialIntensity != null) }
    // 编辑器草稿（null=列表视图）
    var draft by remember { mutableStateOf<VibeDraft?>(null) }
    var actionError by remember { mutableStateOf<String?>(null) }
    val scope = rememberCoroutineScope()
    val builtins = patterns.filter { it.builtin }
    val customs = patterns.filterNot { it.builtin }
    val gainOrNull = if (intensityCustomized) intensity else null

    val d = draft
    if (d == null) {
        Text("选择震动模式", style = MaterialTheme.typography.titleMedium)
        // 返回置于顶部恒可见（同音效 pane：底部关键操作会被 560dp 滚动区裁剪）
        Row(modifier = Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.End) {
            TextButton(onClick = onBack) { Text("返回") }
        }
        Text(
            "快捷键触发时手机本地震动（不影响发送）；旋钮/滚轮慢转每格一震、快甩合并一震，摇杆不震",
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
                    tag = "vibe_row_${item.id}",
                    label = item.label,
                    selected = selected == item.id,
                    previewLabel = "试震",
                    onPick = {
                        selected = item.id
                        onApply(selected, gainOrNull)
                    },
                    onPreview = { onPreview(item.id, gainOrNull) },
                    leadingIcon = MiIcons.Vibration,
                    leadingTint = MiTokens.IconVibe,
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
                    tag = "vibe_row_${item.id}",
                    label = item.label,
                    selected = selected == item.id,
                    previewLabel = "试震",
                    onPick = {
                        selected = item.id
                        onApply(selected, gainOrNull)
                    },
                    onPreview = { onPreview(item.id, gainOrNull) },
                    leadingIcon = MiIcons.Vibration,
                    leadingTint = MiTokens.IconVibe,
                    onEdit = {
                        // 编辑=以该文件段序列为模板新建草稿（保存为新模式，原文件保留可删）
                        draft = VibeDraft(
                            name = item.label,
                            segments = item.segments?.map { it.normalized() }
                                ?: listOf(VibeSegment(100, 128)),
                        )
                        actionError = null
                    },
                    onDelete = {
                        if (selected == item.id) {
                            selected = null
                            onApply(null, gainOrNull)
                        }
                        onDelete(item.id)
                    },
                )
            }
        }

        // 无（不震）：清除震动标识
        ClearOptionRow(
            label = "无（不震）",
            selected = selected == null,
            tag = "vibe_row_none",
            onClear = {
                selected = null
                onApply(null, gainOrNull)
            },
        )

        // 组件强度：拖动=自定义（覆盖全局）；「跟随全局」回退
        Row(
            modifier = Modifier.fillMaxWidth(),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            Text("强度", style = MaterialTheme.typography.labelMedium)
            Text(
                "${(intensity * 100).roundToInt()}%",
                style = MaterialTheme.typography.labelMedium,
                modifier = Modifier.testTag("vibe_intensity_label"),
            )
            if (intensityCustomized) {
                TextButton(
                    onClick = {
                        intensityCustomized = false
                        intensity = globalIntensity
                        onApply(selected, null)
                    },
                    modifier = Modifier.testTag("vibe_follow_global_btn"),
                ) { Text("跟随全局") }
            }
        }
        QuantizedSlider(
            value = intensity,
            onValueChange = {
                intensityCustomized = true
                intensity = it
                onApply(selected, it)
            },
            range = 0f..1f,
            step = VOLUME_STEP,
            modifier = Modifier.testTag("vibe_intensity_slider"),
        )

        TextButton(
            onClick = {
                draft = VibeDraft(name = "自定义震动", segments = listOf(VibeSegment(100, 128)))
                actionError = null
            },
            modifier = Modifier.testTag("vibe_new_btn"),
        ) {
            Text("＋ 新建自定义模式")
        }
        actionError?.let {
            Text(it, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.error)
        }
    } else {
        EditorView(
            draft = d,
            intensity = intensity,
            supportsAmplitudeControl = supportsAmplitudeControl,
            error = actionError,
            onNameChange = { draft = d.copy(name = it) },
            onSegmentsChange = { draft = d.copy(segments = it) },
            onPreview = {
                if (d.segments.isNotEmpty()) {
                    onPreviewDraft(d.segments, if (intensityCustomized) intensity else globalIntensity)
                }
            },
            onSave = {
                val name = d.name.trim()
                when {
                    name.isEmpty() -> actionError = "请输入模式名称"
                    d.segments.isEmpty() -> actionError = "至少需要一个段"
                    else -> scope.launch(Dispatchers.IO) {
                        val newId = onSaveCustom(name, d.segments.map { it.normalized() })
                        withContext(Dispatchers.Main) {
                            if (newId != null) {
                                selected = newId
                                onApply(selected, gainOrNull)
                                draft = null
                                actionError = null
                            } else {
                                actionError = "保存失败：名称无效或参数越界"
                            }
                        }
                    }
                }
            },
            onBack = {
                draft = null
                actionError = null
            },
        )
    }
}

/** 编辑视图：名称 + 段序列（强度/时长滑杆，0=停顿）+ 试震 + 保存文件；同弹层切回（无二级弹窗）。 */
@Composable
private fun EditorView(
    draft: VibeDraft,
    intensity: Float,
    supportsAmplitudeControl: Boolean,
    error: String?,
    onNameChange: (String) -> Unit,
    onSegmentsChange: (List<VibeSegment>) -> Unit,
    onPreview: () -> Unit,
    onSave: () -> Unit,
    onBack: () -> Unit,
) {
    val totalMs = draft.segments.sumOf { it.durationMs }
    val limitHit = draft.segments.size >= VibeSegment.MAX_SEGMENTS || totalMs >= VibeSegment.MAX_TOTAL_MS
    Text("自定义震动模式", style = MaterialTheme.typography.titleMedium)
    OutlinedTextField(
        value = draft.name,
        onValueChange = { onNameChange(it.take(64)) },
        label = { Text("模式名称") },
        singleLine = true,
        modifier = Modifier.fillMaxWidth().testTag("vibe_editor_name"),
    )

    draft.segments.forEachIndexed { index, seg ->
        val pct = (seg.amplitude * 100f / VibeSegment.AMPLITUDE_MAX).roundToInt()
        Column(modifier = Modifier.fillMaxWidth()) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(
                    if (seg.isPause) "段 ${index + 1}：停顿 $pct%（无感）" else "段 ${index + 1}：震动 $pct%",
                    style = MaterialTheme.typography.labelMedium,
                    modifier = Modifier.weight(1f, fill = true),
                )
                TextButton(
                    onClick = { onSegmentsChange(draft.segments.filterIndexed { i, _ -> i != index }) },
                    modifier = Modifier.testTag("vibe_seg_del_$index"),
                ) { Text("删除") }
            }
            Row(
                modifier = Modifier.fillMaxWidth(),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(8.dp),
            ) {
                Text("强度", style = MaterialTheme.typography.labelSmall)
                QuantizedSlider(
                    value = seg.amplitude.toFloat() / VibeSegment.AMPLITUDE_MAX,
                    onValueChange = { q ->
                        val amp = (q * VibeSegment.AMPLITUDE_MAX).roundToInt()
                            .coerceIn(VibeSegment.AMPLITUDE_MIN, VibeSegment.AMPLITUDE_MAX)
                        onSegmentsChange(
                            draft.segments.mapIndexed { i, s -> if (i == index) s.copy(amplitude = amp) else s }
                        )
                    },
                    range = 0f..1f,
                    step = VOLUME_STEP,
                    modifier = Modifier.weight(1f).testTag("vibe_seg_amp_$index"),
                )
                Text("时长", style = MaterialTheme.typography.labelSmall)
                QuantizedSlider(
                    value = seg.durationMs.toFloat(),
                    onValueChange = { ms ->
                        onSegmentsChange(
                            draft.segments.mapIndexed { i, s ->
                                if (i == index) s.copy(durationMs = ms.toInt()) else s
                            }
                        )
                    },
                    range = VibeSegment.DURATION_MIN_MS.toFloat()..VibeSegment.DURATION_MAX_MS.toFloat(),
                    step = VIBE_SEGMENT_MS_STEP,
                    modifier = Modifier.weight(1f).testTag("vibe_seg_dur_$index"),
                )
            }
        }
    }

    if (!supportsAmplitudeControl) {
        Text(
            "设备不支持强度调节：各段强度将被忽略，仅节奏（时长/停顿）生效",
            style = MaterialTheme.typography.bodySmall,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
        )
    }
    Text(
        "总时长 ${totalMs}ms（段 ${draft.segments.size}/${VibeSegment.MAX_SEGMENTS}，上限 ${VibeSegment.MAX_TOTAL_MS}ms）",
        style = MaterialTheme.typography.labelMedium,
        color = if (limitHit) MaterialTheme.colorScheme.error else MaterialTheme.colorScheme.onSurfaceVariant,
    )
    TextButton(
        onClick = { onSegmentsChange(draft.segments + VibeSegment(100, 128)) },
        enabled = !limitHit,
        modifier = Modifier.testTag("vibe_editor_add_btn"),
    ) { Text("＋ 添加段") }

    error?.let {
        Text(it, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.error)
    }

    Row(
        modifier = Modifier.fillMaxWidth(),
        horizontalArrangement = Arrangement.End,
    ) {
        TextButton(onClick = onPreview, modifier = Modifier.testTag("vibe_editor_preview_btn")) {
            Text("试震")
        }
        TextButton(onClick = onBack) { Text("返回") }
        Button(onClick = onSave, modifier = Modifier.testTag("vibe_editor_save_btn")) { Text("保存") }
    }
}

/** 段时长滑杆步进（10ms）。 */
private const val VIBE_SEGMENT_MS_STEP = 10f

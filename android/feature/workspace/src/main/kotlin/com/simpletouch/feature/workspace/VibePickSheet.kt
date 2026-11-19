package com.simpletouch.feature.workspace

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Slider
import androidx.compose.material3.Surface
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
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import kotlin.math.roundToInt
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

/**
 * 震动模式条目（0.17.0）：[id]=模式标识（`builtin:<名>` / `file:<文件名>`），
 * [builtin]=内置/自定义分组；[segments] 仅自定义条目携带（编辑器预填用，内置表不外露——
 * 编辑内置会以它为模板新建自定义草稿，不改动内置目录）。
 */
data class VibeItem(
    val id: String,
    val label: String,
    val builtin: Boolean,
    val segments: List<VibeSegment>? = null,
)

/**
 * 震动模式选择弹层打开状态（0.17.0）：[editingId]=被编辑按钮组件 id，[initial]=当前
 * 模式标识（null=不震）；[initialIntensity]=组件强度（null=跟随全局）。
 */
internal data class VibeSheetRequest(
    val editingId: Long,
    val initial: String?,
    val initialIntensity: Float? = null,
)

/** 编辑器草稿（0.17.0）：非 null 时弹层整体切到编辑面板（同弹层内容切换，0.12.0 经验 #36）。 */
private data class VibeDraft(
    val name: String,
    val segments: List<VibeSegment>,
)

/**
 * 触发震动选择弹层（0.17.0，居中 Dialog 呈现，模式同 SoundPickSheet）：
 * 内置模式组 + 自定义模式组（试震/选用/编辑/删除）+「无（不震）」+ 组件强度滑杆
 * + 自定义波形编辑器（同弹层面板切换：名称+段序列[强度/时长]+试震+保存）。
 *
 * - 保存回写经 [onSave]（vibration=null 清除；intensity=null=跟随设置页全局强度），
 *   由 WorkspaceScreen 以 withWidgetVibration 落草稿
 * - 强度滑杆初始值=组件强度 ?? [globalIntensity]；拖动即视为自定义，「跟随全局」按钮
 *   回退（仅已自定义时显示）；试震传入当前滑杆值即时验证强度手感
 * - 编辑器保存经 [onSaveCustom]（app 层 VibrationPlayer.saveCustomPattern，同步 IO），
 *   结果主线程回填：成功自动选中新模式（重名避让=每次保存产生新文件，旧文件可删）
 *   、失败弹层内提示（不关闭弹层）
 * - 删除自定义模式时若正被选中则自动回落「无」，防保存悬挂引用（播放侧另有静默兜底）
 * - 编辑器「试震」播放未保存草稿经 [onPreviewDraft]（app 层 playSegments 同源缩放）；
 *   试震/编辑不受设置页「触发震动」总开关限制（开关只管触发路径）
 * - [supportsAmplitudeControl]=设备支持振幅调节（false 时编辑面板提示强度将被忽略，
 *   仅节奏生效——系统对无振幅控制硬件自动忽略 amplitudes，无需播放侧分支）
 */
@Composable
internal fun VibePickSheet(
    request: VibeSheetRequest,
    patterns: List<VibeItem>,
    globalIntensity: Float,
    supportsAmplitudeControl: Boolean,
    onPreview: (String, Float?) -> Unit,
    onPreviewDraft: (List<VibeSegment>, Float) -> Unit,
    onDelete: (String) -> Unit,
    onSaveCustom: (String, List<VibeSegment>) -> String?,
    onSave: (String?, Float?) -> Unit,
    onDismiss: () -> Unit,
) {
    var selected by remember(request) { mutableStateOf(request.initial) }
    // 组件强度（0.17.0）：null=跟随全局；滑杆拖动=自定义，按钮回退
    var intensity by remember(request) { mutableStateOf(request.initialIntensity ?: globalIntensity) }
    var intensityCustomized by remember(request) { mutableStateOf(request.initialIntensity != null) }
    // 编辑器草稿（null=列表面板）
    var draft by remember { mutableStateOf<VibeDraft?>(null) }
    var actionError by remember { mutableStateOf<String?>(null) }
    val scope = rememberCoroutineScope()
    val builtins = patterns.filter { it.builtin }
    val customs = patterns.filterNot { it.builtin }

    Dialog(onDismissRequest = onDismiss) {
        Surface(
            shape = RoundedCornerShape(16.dp),
            color = MaterialTheme.colorScheme.surface,
            modifier = Modifier.testTag("vibe_pick_sheet"),
        ) {
            val d = draft
            if (d == null) {
                ListPane(
                    request = request,
                    builtins = builtins,
                    customs = customs,
                    selected = selected,
                    intensity = intensity,
                    intensityCustomized = intensityCustomized,
                    globalIntensity = globalIntensity,
                    error = actionError,
                    onPick = { selected = it },
                    onPreview = { id -> onPreview(id, if (intensityCustomized) intensity else null) },
                    onEdit = { item ->
                        // 编辑=以该文件段序列为模板新建草稿（保存为新模式，原文件保留可删）
                        draft = VibeDraft(
                            name = item.label,
                            segments = item.segments?.map { it.normalized() }
                                ?: listOf(VibeSegment(100, 128)),
                        )
                        actionError = null
                    },
                    onDelete = { item ->
                        if (selected == item.id) selected = null
                        onDelete(item.id)
                    },
                    onNew = {
                        draft = VibeDraft(name = "自定义震动", segments = listOf(VibeSegment(100, 128)))
                        actionError = null
                    },
                    onFollowGlobal = {
                        intensityCustomized = false
                        intensity = globalIntensity
                    },
                    onIntensityChange = {
                        intensityCustomized = true
                        intensity = ((it * 20).roundToInt() / 20f)
                    },
                    onSave = {
                        onSave(selected, if (intensityCustomized) intensity else null)
                        onDismiss()
                    },
                    onDismiss = onDismiss,
                )
            } else {
                EditorPane(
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
    }
}

/** 列表面板：内置组 + 自定义组（试震/编辑/删除）+ 无（不震）+ 组件强度滑杆 + 新建入口 + 保存。 */
@Composable
private fun ListPane(
    request: VibeSheetRequest,
    builtins: List<VibeItem>,
    customs: List<VibeItem>,
    selected: String?,
    intensity: Float,
    intensityCustomized: Boolean,
    globalIntensity: Float,
    error: String?,
    onPick: (String?) -> Unit,
    onPreview: (String) -> Unit,
    onEdit: (VibeItem) -> Unit,
    onDelete: (VibeItem) -> Unit,
    onNew: () -> Unit,
    onFollowGlobal: () -> Unit,
    onIntensityChange: (Float) -> Unit,
    onSave: () -> Unit,
    onDismiss: () -> Unit,
) {
    Column(
        modifier = Modifier.fillMaxWidth()
            .heightIn(max = CONFIG_DIALOG_MAX_HEIGHT)
            .verticalScroll(rememberScrollState())
            .padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Text("触发震动", style = MaterialTheme.typography.titleMedium)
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
                VibeOptionRow(
                    item = item,
                    selected = selected == item.id,
                    onPick = { onPick(item.id) },
                    onPreview = { onPreview(item.id) },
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
                VibeOptionRow(
                    item = item,
                    selected = selected == item.id,
                    onPick = { onPick(item.id) },
                    onPreview = { onPreview(item.id) },
                    onEdit = { onEdit(item) },
                    onDelete = { onDelete(item) },
                )
            }
        }

        // 无（不震）：清除震动标识
        Row(
            modifier = Modifier.fillMaxWidth()
                .clip(RoundedCornerShape(8.dp))
                .clickable { onPick(null) }
                .testTag("vibe_row_none")
                .padding(horizontal = 8.dp, vertical = 6.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Text(
                if (selected == null) "◉" else "○",
                style = MaterialTheme.typography.bodyMedium,
                color = MaterialTheme.colorScheme.primary,
            )
            Text(
                "无（不震）",
                style = MaterialTheme.typography.bodyMedium,
                modifier = Modifier
                    .padding(start = 8.dp)
                    .weight(1f, fill = true),
            )
        }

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
                TextButton(onClick = onFollowGlobal, modifier = Modifier.testTag("vibe_follow_global_btn")) {
                    Text("跟随全局")
                }
            }
        }
        Slider(
            value = intensity,
            onValueChange = onIntensityChange,
            valueRange = 0f..1f,
            steps = 19, // 5% 步进（roundToInt 防浮点向下取整偏差，同设置页/音效弹层）
            modifier = Modifier.testTag("vibe_intensity_slider"),
        )

        TextButton(onClick = onNew, modifier = Modifier.testTag("vibe_new_btn")) {
            Text("＋ 新建自定义模式")
        }
        error?.let {
            Text(it, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.error)
        }

        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.End,
        ) {
            TextButton(onClick = onDismiss) { Text("取消") }
            Button(onClick = onSave, modifier = Modifier.testTag("vibe_save_btn")) { Text("保存") }
        }
    }
}

/** 编辑面板：名称 + 段序列（强度/时长滑杆，0=停顿）+ 试震 + 保存；同弹层切回（无二级弹窗）。 */
@Composable
private fun EditorPane(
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
    Column(
        modifier = Modifier.fillMaxWidth()
            .heightIn(max = CONFIG_DIALOG_MAX_HEIGHT)
            .verticalScroll(rememberScrollState())
            .padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(8.dp),
    ) {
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
                    Slider(
                        value = seg.amplitude.toFloat() / VibeSegment.AMPLITUDE_MAX,
                        onValueChange = {
                            val q = ((it * 20).roundToInt() / 20f)
                            val amp = (q * VibeSegment.AMPLITUDE_MAX).roundToInt()
                                .coerceIn(VibeSegment.AMPLITUDE_MIN, VibeSegment.AMPLITUDE_MAX)
                            onSegmentsChange(
                                draft.segments.mapIndexed { i, s -> if (i == index) s.copy(amplitude = amp) else s }
                            )
                        },
                        valueRange = 0f..1f,
                        steps = 19, // 5% 步进；0%=停顿段
                        modifier = Modifier.weight(1f).testTag("vibe_seg_amp_$index"),
                    )
                    Text("时长", style = MaterialTheme.typography.labelSmall)
                    Slider(
                        value = seg.durationMs.toFloat(),
                        onValueChange = {
                            val ms = ((it / 10).roundToInt() * 10)
                                .coerceIn(VibeSegment.DURATION_MIN_MS, VibeSegment.DURATION_MAX_MS)
                            onSegmentsChange(
                                draft.segments.mapIndexed { i, s -> if (i == index) s.copy(durationMs = ms) else s }
                            )
                        },
                        valueRange = VibeSegment.DURATION_MIN_MS.toFloat()..VibeSegment.DURATION_MAX_MS.toFloat(),
                        steps = 99, // 10ms 步进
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
}

/** 震动选项行：选中标记 + 名称（占满余量）+ 试震 + 可选编辑/删除（经验 #37：weight 全 fill）。 */
@Composable
private fun VibeOptionRow(
    item: VibeItem,
    selected: Boolean,
    onPick: () -> Unit,
    onPreview: () -> Unit,
    onEdit: (() -> Unit)? = null,
    onDelete: (() -> Unit)? = null,
) {
    Row(
        modifier = Modifier.fillMaxWidth()
            .clip(RoundedCornerShape(8.dp))
            .clickable(onClick = onPick)
            .testTag("vibe_row_${item.id}")
            .padding(horizontal = 8.dp, vertical = 2.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(
            if (selected) "◉" else "○",
            style = MaterialTheme.typography.bodyMedium,
            color = MaterialTheme.colorScheme.primary,
        )
        Text(
            item.label,
            style = MaterialTheme.typography.bodyMedium,
            modifier = Modifier
                .padding(start = 8.dp)
                .weight(1f, fill = true),
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
        )
        TextButton(onClick = onPreview) { Text("试震") }
        onEdit?.let { edit -> TextButton(onClick = edit, modifier = Modifier.testTag("vibe_edit_btn_${item.id}")) { Text("编辑") } }
        onDelete?.let { del -> TextButton(onClick = del) { Text("删除") } }
    }
}

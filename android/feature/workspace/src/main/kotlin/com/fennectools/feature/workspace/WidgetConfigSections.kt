package com.fennectools.feature.workspace

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.FilterChip
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.fennectools.core.protocol.CustomHotkey
import com.fennectools.core.workspace.*

// 旋钮 / 滚轮 / 任务栏 / 剪贴板 / 文件夹属性分区（实时回写草稿）。

@Composable
internal fun KnobSection(
    knob: Knob,
    customHotkeys: List<CustomHotkey>,
    soundItems: List<ResourceItem>,
    vibeItems: List<ResourceItem>,
    onConfigChange: (KnobConfig) -> Unit,
    onEditBinding: (BindingTarget) -> Unit,
    onEditSound: () -> Unit,
    onEditVibe: () -> Unit,
) {
    val config = knob.config
    Row(
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Text("灵敏度", style = MaterialTheme.typography.labelMedium)
        QuantizedSlider(
            value = config.stepDegrees.toFloat(),
            onValueChange = { onConfigChange(config.copy(stepDegrees = it.toInt())) },
            range = KnobConfig.STEP_MIN_DEGREES.toFloat()..KnobConfig.STEP_MAX_DEGREES.toFloat(),
            step = 5f,
            modifier = Modifier.weight(1f).testTag(KNOB_STEP_SLIDER_TAG),
        )
        Text("${config.stepDegrees}°/步", style = MaterialTheme.typography.labelMedium)
    }
    Text(
        "每转过 ${config.stepDegrees}° 触发一次绑定按键；手抬起后重新计段",
        style = MaterialTheme.typography.bodySmall,
        color = MaterialTheme.colorScheme.onSurfaceVariant,
    )
    BindingRow(
        label = "顺时针",
        binding = config.cw,
        customHotkeys = customHotkeys,
        modifier = Modifier.testTag(KNOB_CW_ROW_TAG),
        onClick = { onEditBinding(BindingTarget.KnobCW) },
        onClear = { onConfigChange(config.copy(cw = null)) },
    )
    BindingRow(
        label = "逆时针",
        binding = config.ccw,
        customHotkeys = customHotkeys,
        modifier = Modifier.testTag(KNOB_CCW_ROW_TAG),
        onClick = { onEditBinding(BindingTarget.KnobCCW) },
        onClear = { onConfigChange(config.copy(ccw = null)) },
    )
    FeedbackRows(knob.feedback, soundItems, vibeItems, onEditSound, onEditVibe)
}

@Composable
internal fun WheelSection(
    wheel: Wheel,
    customHotkeys: List<CustomHotkey>,
    soundItems: List<ResourceItem>,
    vibeItems: List<ResourceItem>,
    onConfigChange: (WheelConfig) -> Unit,
    onEditBinding: (BindingTarget) -> Unit,
    onEditSound: () -> Unit,
    onEditVibe: () -> Unit,
) {
    val config = wheel.config
    Row(
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Text("方向", style = MaterialTheme.typography.labelMedium)
        FilterChip(
            selected = config.orientation == WheelOrientation.VERTICAL,
            onClick = { onConfigChange(config.copy(orientation = WheelOrientation.VERTICAL)) },
            label = { Text("纵向") },
            modifier = Modifier.testTag(WHEEL_ORIENTATION_VERTICAL_TAG),
        )
        FilterChip(
            selected = config.orientation == WheelOrientation.HORIZONTAL,
            onClick = { onConfigChange(config.copy(orientation = WheelOrientation.HORIZONTAL)) },
            label = { Text("横向") },
            modifier = Modifier.testTag(WHEEL_ORIENTATION_HORIZONTAL_TAG),
        )
    }
    Row(
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Text("灵敏度", style = MaterialTheme.typography.labelMedium)
        QuantizedSlider(
            value = config.stepDp.toFloat(),
            onValueChange = { onConfigChange(config.copy(stepDp = it.toInt())) },
            range = WheelConfig.STEP_MIN_DP.toFloat()..WheelConfig.STEP_MAX_DP.toFloat(),
            step = 8f,
            modifier = Modifier.weight(1f).testTag(WHEEL_STEP_SLIDER_TAG),
        )
        Text("${config.stepDp}dp/格", style = MaterialTheme.typography.labelMedium)
    }
    Text(
        "每滑过 ${config.stepDp}dp 触发一次绑定按键；手抬起后重新计段",
        style = MaterialTheme.typography.bodySmall,
        color = MaterialTheme.colorScheme.onSurfaceVariant,
    )
    val horizontal = config.orientation == WheelOrientation.HORIZONTAL
    BindingRow(
        label = if (horizontal) "向左" else "向上",
        binding = config.positive,
        customHotkeys = customHotkeys,
        modifier = Modifier.testTag(WHEEL_POSITIVE_ROW_TAG),
        onClick = { onEditBinding(BindingTarget.WheelPositive) },
        onClear = { onConfigChange(config.copy(positive = null)) },
    )
    BindingRow(
        label = if (horizontal) "向右" else "向下",
        binding = config.negative,
        customHotkeys = customHotkeys,
        modifier = Modifier.testTag(WHEEL_NEGATIVE_ROW_TAG),
        onClick = { onEditBinding(BindingTarget.WheelNegative) },
        onClear = { onConfigChange(config.copy(negative = null)) },
    )
    FeedbackRows(wheel.feedback, soundItems, vibeItems, onEditSound, onEditVibe)
}
/** 任务栏分区（0.24.0 形状；0.25.0 增图标大小滑杆+堆叠开关——实时回写草稿）。 */
@Composable
internal fun TaskbarSection(
    taskbar: Taskbar,
    scheme: LayoutScheme,
    pageIndex: Int,
    onDraftChange: (LayoutScheme) -> Unit,
) {
    ShapeChipsRow(shape = taskbar.shape, onSelect = { onDraftChange(scheme.withShape(pageIndex, taskbar.id, it)) })
    val config = taskbar.config
    Row(
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Text("图标大小", style = MaterialTheme.typography.labelMedium)
        QuantizedSlider(
            value = config.iconSizeDp.toFloat(),
            onValueChange = {
                onDraftChange(scheme.withTaskbarConfig(pageIndex, taskbar.id, config.copy(iconSizeDp = it.toInt())))
            },
            range = TaskbarConfig.ICON_SIZE_MIN_DP.toFloat()..TaskbarConfig.ICON_SIZE_MAX_DP.toFloat(),
            step = 2f,
            modifier = Modifier.weight(1f).testTag(TASKBAR_ICON_SIZE_SLIDER_TAG),
        )
        Text("${config.iconSizeDp}dp", style = MaterialTheme.typography.labelMedium)
    }
    Row(
        modifier = Modifier.fillMaxWidth(),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.SpaceBetween,
    ) {
        Text("堆叠同应用窗口", style = MaterialTheme.typography.bodyMedium)
        Switch(
            checked = config.stack,
            onCheckedChange = {
                onDraftChange(scheme.withTaskbarConfig(pageIndex, taskbar.id, config.copy(stack = it)))
            },
            modifier = Modifier.testTag(TASKBAR_STACK_SWITCH_TAG),
        )
    }
    Text(
        "镜像 PC 系统任务栏（运行中窗口+固定未运行项）：点按图标=激活/最小化切换（固定项=启动）、" +
            "长按=关闭确认；组件高度容纳多行时图标换行为网格，堆叠开启时同应用多窗口合并一格、" +
            "点按/长按弹窗口列表",
        style = MaterialTheme.typography.bodySmall,
        color = MaterialTheme.colorScheme.onSurfaceVariant,
    )
}

/**
 * 剪贴板分区（0.35.0；0.38.0 内嵌列表改版后仅形状切换——点按行为配置已随历史弹层退役）。
 * 历史数据/粘贴动作不在属性面板（组件面直接渲染），面板只改方案侧配置。
 */
@Composable
internal fun ClipboardSection(
    clipboard: Clipboard,
    scheme: LayoutScheme,
    pageIndex: Int,
    onDraftChange: (LayoutScheme) -> Unit,
) {
    Text(
        "组件面直接显示所选表的历史：点按条目=粘贴到 PC 光标处，长按条目=复制/存相册/置顶/删除；" +
            "两表独立，每表最多 100 条，筛选/清空在「剪贴板」页",
        style = MaterialTheme.typography.bodySmall,
        color = MaterialTheme.colorScheme.onSurfaceVariant,
    )
    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        FilterChip(
            selected = clipboard.table == 1,
            onClick = { onDraftChange(scheme.withClipboardTable(pageIndex, clipboard.id, 1)) },
            label = { Text("安卓表") },
        )
        FilterChip(
            selected = clipboard.table == 0,
            onClick = { onDraftChange(scheme.withClipboardTable(pageIndex, clipboard.id, 0)) },
            label = { Text("PC 表") },
        )
    }
    ShapeChipsRow(shape = clipboard.shape, onSelect = { onDraftChange(scheme.withShape(pageIndex, clipboard.id, it)) })
}
/**
 * 文件夹分区（0.36.0）：呈现方式四选 + card/inline 绑定文件夹 + 文件点按动作。
 * 目录本身只在 PC 端配置（此面板只能从 PC 快照中选择，不提供增删改）。
 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
internal fun FolderSection(
    folder: Folder,
    roots: List<FolderRoot>,
    scheme: LayoutScheme,
    pageIndex: Int,
    onDraftChange: (LayoutScheme) -> Unit,
) {
    val config = folder.config
    fun update(next: FolderConfig) =
        onDraftChange(scheme.withFolderConfig(pageIndex, folder.id, next))

    ShapeChipsRow(shape = folder.shape, onSelect = { onDraftChange(scheme.withShape(pageIndex, folder.id, it)) })

    Text("呈现方式", style = MaterialTheme.typography.labelMedium, modifier = Modifier.padding(top = 4.dp))
    FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
        listOf(
            FolderConfig.MODE_DOCK to "文件夹坞",
            FolderConfig.MODE_CARD to "单卡片",
            FolderConfig.MODE_INLINE to "内嵌列表",
            FolderConfig.MODE_SHORTCUT to "快捷入口",
        ).forEach { (mode, label) ->
            FilterChip(
                selected = config.mode == mode,
                onClick = { update(config.copy(mode = mode)) },
                label = { Text(label) },
                modifier = Modifier.testTag(FOLDER_MODE_CHIP_PREFIX + mode),
            )
        }
    }

    if (config.mode == FolderConfig.MODE_CARD || config.mode == FolderConfig.MODE_INLINE) {
        Text("绑定文件夹", style = MaterialTheme.typography.labelMedium, modifier = Modifier.padding(top = 8.dp))
        if (roots.isEmpty()) {
            Text(
                "未连接 PC 或 PC 未配置共享文件夹；当前按「跟随第一个文件夹」运行",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
        FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            FilterChip(
                selected = config.folderId == null,
                onClick = { update(config.copy(folderId = null)) },
                label = { Text("跟随第一个") },
                modifier = Modifier.testTag(FOLDER_BIND_AUTO_TAG),
            )
            roots.forEachIndexed { index, root ->
                FilterChip(
                    selected = config.folderId == root.id,
                    onClick = { update(config.copy(folderId = root.id)) },
                    label = {
                        Text(
                            if (root.available) root.name else "${root.name}（不可用）",
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis,
                        )
                    },
                    modifier = Modifier.testTag(FOLDER_BIND_CHIP_PREFIX + index),
                )
            }
        }
        if (config.folderId != null && roots.none { it.id == config.folderId }) {
            Text(
                "已绑定的文件夹在 PC 端已移除/重命名（组件运行态显示不可用，请重新选择）",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.error,
            )
        }
    }

    if (config.mode != FolderConfig.MODE_SHORTCUT) {
        Text("文件点按", style = MaterialTheme.typography.labelMedium, modifier = Modifier.padding(top = 8.dp))
        FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            listOf(
                FolderConfig.TAP_OPEN to "在 PC 打开",
                FolderConfig.TAP_DOWNLOAD to "下载到手机",
                FolderConfig.TAP_PREVIEW to "预览",
            ).forEach { (action, label) ->
                FilterChip(
                    selected = config.tapAction == action,
                    onClick = { update(config.copy(tapAction = action)) },
                    label = { Text(label) },
                    modifier = Modifier.testTag(FOLDER_TAP_CHIP_PREFIX + action),
                )
            }
        }
    }

    Text(
        when (config.mode) {
            FolderConfig.MODE_DOCK ->
                "点按文件夹打开浏览弹层；长按=在 PC 资源管理器打开。目录只在 PC 端「文件」页配置。"
            FolderConfig.MODE_CARD ->
                "卡片显示绑定文件夹；点按浏览、长按=PC 资源管理器打开。"
            FolderConfig.MODE_INLINE ->
                "组件内直接浏览：表头可切换文件夹/返回上级/刷新；文件点按按上方动作，长按=完整菜单。"
            else ->
                "点按文件夹=在 PC 资源管理器中打开（不提供手机端浏览）。"
        },
        style = MaterialTheme.typography.bodySmall,
        color = MaterialTheme.colorScheme.onSurfaceVariant,
        modifier = Modifier.padding(top = 8.dp),
    )
}

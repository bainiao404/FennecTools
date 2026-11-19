package com.simpletouch.feature.workspace

import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.background
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import com.simpletouch.protocol.Capabilities
import com.simpletouch.protocol.CustomHotkey

/** 添加按键 picker 各行 testTag（androidTest 定位）。 */
const val PICKER_TEXT_ROW_TAG = "workspace_picker_text_row"
const val PICKER_KNOB_ROW_TAG = "workspace_picker_knob_row"
const val PICKER_WHEEL_ROW_TAG = "workspace_picker_wheel_row"
const val PICKER_JOYSTICK_ROW_TAG = "workspace_picker_joystick_row"

/**
 * 「添加按键」picker（0.10.0；0.18.0 自 WorkspaceScreen 抽出）：预置/自定义选键
 * （[KeyPickList]）+ 文本/旋钮/滚轮/摇杆行；组件构造统一走 [WidgetFactory]。
 */
@Composable
internal fun AddWidgetPicker(
    scheme: LayoutScheme,
    caps: Capabilities,
    customHotkeys: List<CustomHotkey>,
    onAdd: (CanvasWidget) -> Unit,
    onAddKnob: () -> Unit,
    onAddWheel: () -> Unit,
    onAddJoystick: () -> Unit,
    onCreateCustom: () -> Unit,
    onDismiss: () -> Unit,
) {
    // 已放置判断键（预置/自定义按绑定值、文本组件全方案唯一、手势组件按 id）
    val placedKeys = remember(scheme) {
        scheme.widgets.map { it.dedupKey }.toSet()
    }
    Dialog(onDismissRequest = onDismiss) {
        Surface(shape = RoundedCornerShape(16.dp), color = MaterialTheme.colorScheme.surface) {
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .heightIn(max = 420.dp)
                    .verticalScroll(rememberScrollState())
                    .padding(16.dp),
                verticalArrangement = Arrangement.spacedBy(4.dp),
            ) {
                Text("添加按键", style = MaterialTheme.typography.titleMedium)
                KeyPickList(
                    caps = caps,
                    customHotkeys = customHotkeys,
                    placedKeys = placedKeys,
                    onPick = { binding ->
                        onAdd(WidgetFactory.action(scheme.widgets, binding))
                    },
                    onCreateCustom = onCreateCustom,
                )

                Text("文本输入（TEXT 直注）", style = MaterialTheme.typography.titleSmall, modifier = Modifier.padding(top = 8.dp))
                val textPlaced = scheme.widgets.any { it is Action && it.trigger == null }
                PickerRow(
                    label = "文本输入" + if (caps.textInject) "" else "（PC 不支持）",
                    trailing = if (textPlaced) "已放置" else null,
                    enabled = !textPlaced && caps.textInject,
                    modifier = Modifier.testTag(PICKER_TEXT_ROW_TAG),
                    onClick = { onAdd(WidgetFactory.textWidget(scheme.widgets)) },
                )

                Text("旋钮（旋转触发，可设灵敏度）", style = MaterialTheme.typography.titleSmall, modifier = Modifier.padding(top = 8.dp))
                PickerRow(
                    label = "旋钮",
                    trailing = null,
                    enabled = true,
                    modifier = Modifier.testTag(PICKER_KNOB_ROW_TAG),
                    onClick = onAddKnob,
                )

                Text("滚轮（拖动触发，可设灵敏度与横竖向）", style = MaterialTheme.typography.titleSmall, modifier = Modifier.padding(top = 8.dp))
                PickerRow(
                    label = "滚轮",
                    trailing = null,
                    enabled = true,
                    modifier = Modifier.testTag(PICKER_WHEEL_ROW_TAG),
                    onClick = onAddWheel,
                )

                Text("摇杆（按方向按住触发，类似 WASD）", style = MaterialTheme.typography.titleSmall, modifier = Modifier.padding(top = 8.dp))
                PickerRow(
                    label = "摇杆",
                    trailing = null,
                    enabled = true,
                    modifier = Modifier.testTag(PICKER_JOYSTICK_ROW_TAG),
                    onClick = onAddJoystick,
                )
            }
        }
    }
}

/** picker 选项行（预置/自定义/文本/手势组件共用）：左标签右状态角标，禁用灰显。 */
@OptIn(ExperimentalFoundationApi::class)
@Composable
internal fun PickerRow(
    label: String,
    trailing: String?,
    enabled: Boolean,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
) {
    Row(
        modifier = modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(8.dp))
            .background(MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.5f))
            .combinedClickable(enabled = enabled, onClick = onClick)
            .padding(horizontal = 12.dp, vertical = 10.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(
            label,
            style = MaterialTheme.typography.bodyMedium,
            color = if (enabled) MaterialTheme.colorScheme.onSurface else MaterialTheme.colorScheme.onSurfaceVariant,
            modifier = Modifier.alpha(if (enabled) 1f else 0.5f),
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
        )
        Spacer(modifier = Modifier.weight(1f))
        if (trailing != null) {
            Text(trailing, style = MaterialTheme.typography.labelSmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
        }
    }
}

/**
 * 预置+自定义两分组的选键列表（不含文本行）：caps 门控灰显、「PC 不支持」文案、
 * [placedKeys] 已放置去重（旋钮方向绑定弹层传空集）。点击经 [onPick] 回传绑定。
 */
@Composable
internal fun KeyPickList(
    caps: Capabilities,
    customHotkeys: List<CustomHotkey>,
    onPick: (binding: HotkeyBinding) -> Unit,
    placedKeys: Set<Any> = emptySet(),
    onCreateCustom: (() -> Unit)? = null,
) {
    Text("预置（HOTKEY → PC 映射表）", style = MaterialTheme.typography.titleSmall)
    WorkspacePresets.ALL.forEach { preset ->
        val placed = HotkeyBinding.Preset(preset.id).dedupKey in placedKeys
        val capOk = if (preset.consumer) caps.consumer else caps.macros
        PickerRow(
            label = preset.label + if (capOk) "" else "（PC 不支持）",
            trailing = if (placed) "已放置" else null,
            enabled = !placed && capOk,
            onClick = { onPick(HotkeyBinding.Preset(preset.id)) },
        )
    }
    Text("自定义（键序直传）", style = MaterialTheme.typography.titleSmall, modifier = Modifier.padding(top = 8.dp))
    if (!caps.customKeys) {
        Text(
            "PC Agent 版本较低（<0.7.0），自定义快捷键不可用——升级 PC 端并重连后启用",
            style = MaterialTheme.typography.bodySmall,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
        )
    } else {
        customHotkeys.forEach { custom ->
            val placed = HotkeyBinding.Custom(custom.id).dedupKey in placedKeys
            PickerRow(
                label = custom.label,
                trailing = if (placed) "已放置" else null,
                enabled = !placed,
                onClick = { onPick(HotkeyBinding.Custom(custom.id)) },
            )
        }
        onCreateCustom?.let { create -> TextButton(onClick = create) { Text("＋ 新建自定义按键") } }
    }
}

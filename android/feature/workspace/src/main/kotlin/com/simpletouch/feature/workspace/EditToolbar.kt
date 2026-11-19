package com.simpletouch.feature.workspace

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.material3.Button
import androidx.compose.material3.FilterChip
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Slider
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp

/** 编辑工具栏设置入口（数据驱动，0.18.0）：每选中组件类型由 WorkspaceScreen 生成自己的入口列表。 */
internal data class ToolbarEntry(val label: String, val onClick: () -> Unit)

/**
 * 编辑态工具栏（0.10.0；0.18.0 重构）：添加/删除/[entries] 设置入口/形状 chips/宽高
 * 滑杆/保存取消另存为。设置入口从 16 个可空回调参数收敛为 [ToolbarEntry] 列表——
 * 「选中组件类型 → 可用入口」的映射单点在 WorkspaceScreen（types 引导，无 takeIf 链）。
 */
@Composable
internal fun EditToolbar(
    scheme: LayoutScheme,
    selectedId: Long?,
    entries: List<ToolbarEntry>,
    onResizeW: (Float) -> Unit,
    onResizeH: (Float) -> Unit,
    onSelectShape: (String) -> Unit,
    onAddClick: () -> Unit,
    onDeleteClick: () -> Unit,
    onSave: () -> Unit,
    onCancel: () -> Unit,
    onSaveAs: () -> Unit,
) {
    val isWidget = selectedId != null && selectedId != WorkspaceGeometry.TOUCHPAD_WIDGET_ID
    val selected = selectedId?.takeIf { isWidget }?.let { scheme.findWidget(it) }
    val selectedW = when {
        selectedId == null -> 0f
        selectedId == WorkspaceGeometry.TOUCHPAD_WIDGET_ID -> scheme.touchpad.w
        else -> selected?.rect?.w ?: 0f
    }
    val selectedH = when {
        selectedId == null -> 0f
        selectedId == WorkspaceGeometry.TOUCHPAD_WIDGET_ID -> scheme.touchpad.h
        else -> selected?.rect?.h ?: 0f
    }
    // 宽/高独立范围（0.10.1：长宽单独配置）
    val wRange = if (isWidget) {
        WorkspaceGeometry.WIDGET_MIN..WorkspaceGeometry.WIDGET_MAX
    } else {
        WorkspaceGeometry.TOUCHPAD_MIN_W..1f
    }
    val hRange = if (isWidget) {
        WorkspaceGeometry.WIDGET_MIN..WorkspaceGeometry.WIDGET_MAX
    } else {
        WorkspaceGeometry.TOUCHPAD_MIN_H..1f
    }
    Surface(tonalElevation = 2.dp) {
        Column(modifier = Modifier.fillMaxWidth().padding(horizontal = 8.dp, vertical = 4.dp)) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                TextButton(onClick = onAddClick) { Text("＋ 添加按键") }
                if (isWidget) TextButton(onClick = onDeleteClick) { Text("删除") }
                entries.forEach { entry ->
                    TextButton(onClick = entry.onClick) { Text(entry.label) }
                }
                Spacer(modifier = Modifier.weight(1f))
                TextButton(onClick = onSaveAs) { Text("另存为") }
                TextButton(onClick = onCancel) { Text("取消") }
                Button(onClick = onSave) { Text("保存") }
            }
            if (selectedId != null) {
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                ) {
                    // 形状 chips 仅点按语义组件（手势组件视觉自带形状，supportsShapeEditing 类型表达）
                    if (selected?.supportsShapeEditing == true) {
                        val action = selected as Action
                        Text("形状", style = MaterialTheme.typography.labelMedium)
                        FilterChip(
                            selected = action.shape == ButtonShape.PILL,
                            onClick = { onSelectShape(ButtonShape.PILL) },
                            label = { Text("胶囊") },
                        )
                        FilterChip(
                            selected = action.shape == ButtonShape.RECT,
                            onClick = { onSelectShape(ButtonShape.RECT) },
                            label = { Text("方角") },
                        )
                        Spacer(modifier = Modifier.width(8.dp))
                    }
                    Text("宽", style = MaterialTheme.typography.labelMedium)
                    Slider(
                        value = selectedW.coerceIn(wRange.start, wRange.endInclusive),
                        onValueChange = onResizeW,
                        valueRange = wRange.start..wRange.endInclusive,
                        modifier = Modifier.weight(1f),
                    )
                    Text("高", style = MaterialTheme.typography.labelMedium)
                    Slider(
                        value = selectedH.coerceIn(hRange.start, hRange.endInclusive),
                        onValueChange = onResizeH,
                        valueRange = hRange.start..hRange.endInclusive,
                        modifier = Modifier.weight(1f),
                    )
                }
            }
        }
    }
}

package com.simpletouch.feature.workspace

import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.Button
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp

/**
 * 编辑态工具栏（0.10.0；0.18.0 数据驱动入口收敛；0.19.0 瘦身）：单行
 * 「＋添加组件 | 删除 | 属性 | 另存为 | 取消 | 保存」——宽/高滑杆与形状 chips 退役
 * （选中组件右下角 [ResizeHandleOverlay] 直接拖拽改尺寸；绑定/形状/图标/音效/震动/
 * 灵敏度等全部收敛进统一属性面板）。选中非触摸板对象时显示「删除」与「属性」。
 */
@Composable
internal fun EditToolbar(
    selectedId: Long?,
    onAddClick: () -> Unit,
    onDeleteClick: () -> Unit,
    onPropertiesClick: () -> Unit,
    onSave: () -> Unit,
    onCancel: () -> Unit,
    onSaveAs: () -> Unit,
) {
    val isWidget = selectedId != null && selectedId != WorkspaceGeometry.TOUCHPAD_WIDGET_ID
    Surface(tonalElevation = 2.dp) {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .padding(horizontal = 8.dp, vertical = 4.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            TextButton(onClick = onAddClick) { Text("＋ 添加组件") }
            if (isWidget) TextButton(onClick = onDeleteClick) { Text("删除") }
            if (isWidget) TextButton(onClick = onPropertiesClick) { Text("属性") }
            Spacer(modifier = Modifier.weight(1f))
            TextButton(onClick = onSaveAs) { Text("另存为") }
            TextButton(onClick = onCancel) { Text("取消") }
            Button(onClick = onSave) { Text("保存") }
        }
    }
}

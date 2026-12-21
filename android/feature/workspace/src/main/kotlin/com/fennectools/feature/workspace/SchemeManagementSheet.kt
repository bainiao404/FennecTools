package com.fennectools.feature.workspace

import com.fennectools.core.workspace.*

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.FilterChip
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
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
import androidx.compose.ui.draw.clip
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog

/**
 * 方案管理弹层（0.10.0；0.18.0 自 MainActivity 迁入 workspace——方案库是工作台功能域，
 * 与画布/编辑器同居一模块）：切换（点行）/重命名/删除/新建。
 * 「默认」(id=1) 不可删（SettingsStore.deleteScheme 兜底），编辑态禁止切换（守卫同 store）。
 */
@Composable
fun SchemeManagementSheet(
    schemes: List<LayoutScheme>,
    activeId: Long,
    editing: Boolean,
    onSelect: (Long) -> Unit,
    onRename: (Long, String) -> Unit,
    onDelete: (Long) -> Unit,
    onAdd: (name: String, orientation: SchemeOrientation, copyCurrent: Boolean) -> Boolean,
    onDismiss: () -> Unit,
) {
    var showNewDialog by remember { mutableStateOf(false) }
    var renameTarget by remember { mutableStateOf<LayoutScheme?>(null) }
    Dialog(onDismissRequest = onDismiss) {
        Surface(shape = MaterialTheme.shapes.large, color = MaterialTheme.colorScheme.surface) {
            Column(
                modifier = Modifier.fillMaxWidth()
                    .heightIn(max = CONFIG_DIALOG_MAX_HEIGHT)
                    .verticalScroll(rememberScrollState())
                    .padding(horizontal = 16.dp, vertical = 8.dp),
                verticalArrangement = Arrangement.spacedBy(2.dp),
            ) {
                Text("布局方案", style = MaterialTheme.typography.titleMedium)
                Text(
                    "每个方案绑定横屏/竖屏场景，切换时自动旋转",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
                schemes.forEach { s ->
                    val active = s.id == activeId
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        Row(
                            modifier = Modifier
                                .weight(1f)
                                .clip(RoundedCornerShape(8.dp))
                                .clickable(enabled = !editing) { onSelect(s.id) }
                                .padding(horizontal = 8.dp, vertical = 6.dp),
                            verticalAlignment = Alignment.CenterVertically,
                        ) {
                            Text(
                                s.name,
                                style = MaterialTheme.typography.bodyLarge,
                                color = if (active) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.onSurface,
                            )
                            Spacer(modifier = Modifier.size(8.dp))
                            Text(
                                if (s.orientation == SchemeOrientation.LANDSCAPE) "横屏" else "竖屏",
                                style = MaterialTheme.typography.labelSmall,
                                color = MaterialTheme.colorScheme.onSurfaceVariant,
                            )
                            if (active) {
                                Spacer(modifier = Modifier.size(8.dp))
                                Text(
                                    "当前",
                                    style = MaterialTheme.typography.labelSmall,
                                    color = MaterialTheme.colorScheme.primary,
                                )
                            }
                        }
                        TextButton(enabled = !editing, onClick = { renameTarget = s }) { Text("重命名") }
                        TextButton(
                            enabled = !editing && s.id != DefaultSchemes.DEFAULT_SCHEME_ID && schemes.size > 1,
                            onClick = { onDelete(s.id) },
                        ) { Text("删除") }
                    }
                }
                if (editing) {
                    Text(
                        "编辑态不可切换方案——保存或取消后可切换",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                }
                Button(onClick = { showNewDialog = true }, modifier = Modifier.fillMaxWidth().padding(top = 8.dp)) {
                    Text("＋ 新建方案")
                }
            }
        }
    }
    if (showNewDialog) {
        NewSchemeDialog(
            currentOrientation = schemes.firstOrNull { it.id == activeId }?.orientation,
            onConfirm = { name, orientation, copyCurrent ->
                if (onAdd(name, orientation, copyCurrent)) showNewDialog = false
            },
            onDismiss = { showNewDialog = false },
        )
    }
    renameTarget?.let { target ->
        RenameSchemeDialog(
            initial = target.name,
            onConfirm = { name ->
                onRename(target.id, name)
                renameTarget = null
            },
            onDismiss = { renameTarget = null },
        )
    }
}

/** 新建方案：命名 + 朝向选择 + 起始内容（空白模板 / 复制当前方案——朝向不同时禁用复制）。 */
@Composable
private fun NewSchemeDialog(
    currentOrientation: SchemeOrientation?,
    onConfirm: (name: String, orientation: SchemeOrientation, copyCurrent: Boolean) -> Unit,
    onDismiss: () -> Unit,
) {
    var name by remember { mutableStateOf("") }
    var orientation by remember { mutableStateOf(currentOrientation ?: SchemeOrientation.LANDSCAPE) }
    var copyCurrent by remember { mutableStateOf(false) }
    AlertDialog(
        onDismissRequest = onDismiss,
        shape = MaterialTheme.shapes.large,
        title = { Text("新建方案") },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                OutlinedTextField(
                    value = name,
                    onValueChange = { name = it.take(WorkspaceGeometry.MAX_NAME_LENGTH) },
                    label = { Text("方案名") },
                    singleLine = true,
                )
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    FilterChip(
                        selected = orientation == SchemeOrientation.LANDSCAPE,
                        onClick = {
                            orientation = SchemeOrientation.LANDSCAPE
                            if (currentOrientation != SchemeOrientation.LANDSCAPE) copyCurrent = false
                        },
                        label = { Text("横屏") },
                    )
                    FilterChip(
                        selected = orientation == SchemeOrientation.PORTRAIT,
                        onClick = {
                            orientation = SchemeOrientation.PORTRAIT
                            if (currentOrientation != SchemeOrientation.PORTRAIT) copyCurrent = false
                        },
                        label = { Text("竖屏") },
                    )
                }
                FilterChip(
                    selected = copyCurrent,
                    enabled = currentOrientation != null && orientation == currentOrientation,
                    onClick = { copyCurrent = !copyCurrent },
                    label = { Text("复制当前方案布局") },
                )
                Text(
                    "空白模板：触摸板底部全宽、无按键",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
            }
        },
        confirmButton = {
            Button(enabled = name.isNotBlank(), onClick = { onConfirm(name.trim(), orientation, copyCurrent) }) {
                Text("创建")
            }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("取消") } },
    )
}

@Composable
private fun RenameSchemeDialog(initial: String, onConfirm: (String) -> Unit, onDismiss: () -> Unit) {
    var name by remember { mutableStateOf(initial) }
    AlertDialog(
        onDismissRequest = onDismiss,
        shape = MaterialTheme.shapes.large,
        title = { Text("重命名方案") },
        text = {
            OutlinedTextField(
                value = name,
                onValueChange = { name = it.take(WorkspaceGeometry.MAX_NAME_LENGTH) },
                label = { Text("方案名") },
                singleLine = true,
            )
        },
        confirmButton = {
            Button(enabled = name.isNotBlank(), onClick = { onConfirm(name.trim()) }) { Text("确定") }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("取消") } },
    )
}

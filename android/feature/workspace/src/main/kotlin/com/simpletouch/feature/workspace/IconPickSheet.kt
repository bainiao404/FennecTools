package com.simpletouch.feature.workspace

import android.net.Uri
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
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
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.painter.BitmapPainter
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

/** 图标条目（0.16.0）：[id]=图标标识（`builtin:<名>` / `file:<文件名>`），[builtin]=内置/自定义分组。 */
data class IconItem(val id: String, val label: String, val builtin: Boolean)

/**
 * 图标选择弹层打开状态（0.16.0）：语义同 [SoundSheetRequest]（无音量维度）——
 * [editingId]=被编辑按钮组件 id，[initial]=当前图标标识（null=文字标签模式）。
 */
internal data class IconSheetRequest(val editingId: Long, val initial: String?)

/**
 * 按钮图标选择弹层（0.16.0，居中 Dialog 呈现，模式同 SoundPickSheet）：
 * 内置图标网格（矢量随主题色着色）+ 自定义图片网格（app 层位图缓存原样显示）+
 * 「无（显示文字）」+ SAF 导入图片文件。
 *
 * - 保存回写经 [onSave]（icon=null 清除图标回文字标签），由 WorkspaceScreen 以
 *   withWidgetIcon 落草稿；图标替代文字标签的布局决策见 ButtonWidget.icon 注释
 * - [resolveCustom]=app 层 IconStore.resolveIcon（组合期纯缓存查询，未就绪项显示占位框）
 * - 导入在 [onImport]（app 层 IconStore.importIcon，同步 IO）内完成复制/消毒/限长/解码校验，
 *   结果主线程回填：成功自动选中新图标、失败弹层内提示（不关闭弹层）
 * - 删除自定义图标时若正被选中则自动回落「无」，防保存悬挂引用（渲染侧另有文字回退兜底）
 * - 弹层内不叠二级弹窗（0.12.0 经验 #36）；网格 4 列 chunked 行（等宽 fill，防行尾截断）
 */
@Composable
internal fun IconPickSheet(
    request: IconSheetRequest,
    icons: List<IconItem>,
    resolveCustom: ((String) -> ImageBitmap?)?,
    onDelete: (String) -> Unit,
    onImport: ((Uri) -> String?)?,
    onSave: (String?) -> Unit,
    onDismiss: () -> Unit,
) {
    var selected by remember(request) { mutableStateOf(request.initial) }
    var importError by remember { mutableStateOf<String?>(null) }
    val scope = rememberCoroutineScope()
    val importLauncher = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri == null || onImport == null) return@rememberLauncherForActivityResult
        scope.launch(Dispatchers.IO) {
            val newId = onImport(uri)
            withContext(Dispatchers.Main) {
                if (newId != null) {
                    selected = newId
                    importError = null
                } else {
                    importError = "导入失败：仅支持图片文件，且不超过 2MB"
                }
            }
        }
    }
    val builtins = icons.filter { it.builtin }
    val customs = icons.filterNot { it.builtin }
    // 删除行锚定当前选中的自定义图标（内置无删除语义）
    val selectedCustom = icons.firstOrNull { !it.builtin && it.id == selected }

    Dialog(onDismissRequest = onDismiss) {
        Surface(
            shape = RoundedCornerShape(16.dp),
            color = MaterialTheme.colorScheme.surface,
            modifier = Modifier.testTag("icon_pick_sheet"),
        ) {
            Column(
                modifier = Modifier.fillMaxWidth()
                    .heightIn(max = CONFIG_DIALOG_MAX_HEIGHT)
                    .verticalScroll(rememberScrollState())
                    .padding(16.dp),
                verticalArrangement = Arrangement.spacedBy(8.dp),
            ) {
                Text("按钮图标", style = MaterialTheme.typography.titleMedium)
                Text(
                    "设置后图标替代文字标签（内置随主题色着色、导入图片原样显示）；图标失效时自动回退文字",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )

                // 已选自定义图标操作行：删除（防悬挂引用——先回落「无」再删）。
                // 置于弹层顶部恒可见：内置网格撑高时底部内容会被 560dp 滚动区裁剪，
                // 顶部操作行不依赖滚动即可点（删除/导入等关键操作不进裁剪区）
                if (selectedCustom != null) {
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        Text(
                            "已选：${selectedCustom.label}",
                            style = MaterialTheme.typography.bodySmall,
                            modifier = Modifier.weight(1f, fill = true),
                        )
                        TextButton(
                            onClick = {
                                selected = null
                                onDelete(selectedCustom.id)
                            },
                            modifier = Modifier.testTag("icon_delete_selected_btn"),
                        ) { Text("删除") }
                    }
                }

                if (builtins.isNotEmpty()) {
                    Text(
                        "内置",
                        style = MaterialTheme.typography.labelMedium,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                    builtins.chunked(ICON_GRID_COLUMNS).forEach { rowItems ->
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.spacedBy(6.dp),
                        ) {
                            rowItems.forEach { item ->
                                IconCell(
                                    item = item,
                                    selected = selected == item.id,
                                    bitmap = null,
                                    onPick = { selected = item.id },
                                    modifier = Modifier.weight(1f),
                                )
                            }
                            // 行尾补位空格（不足 4 列时保持等宽网格，不左聚）
                            repeat(ICON_GRID_COLUMNS - rowItems.size) {
                                Box(modifier = Modifier.weight(1f))
                            }
                        }
                    }
                }

                if (customs.isNotEmpty()) {
                    Text(
                        "自定义",
                        style = MaterialTheme.typography.labelMedium,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                    customs.chunked(ICON_GRID_COLUMNS).forEach { rowItems ->
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.spacedBy(6.dp),
                        ) {
                            rowItems.forEach { item ->
                                IconCell(
                                    item = item,
                                    selected = selected == item.id,
                                    bitmap = resolveCustom?.invoke(item.id),
                                    onPick = { selected = item.id },
                                    modifier = Modifier.weight(1f),
                                )
                            }
                            repeat(ICON_GRID_COLUMNS - rowItems.size) {
                                Box(modifier = Modifier.weight(1f))
                            }
                        }
                    }
                }

                // 无（文字标签）：清除图标标识
                Row(
                    modifier = Modifier.fillMaxWidth()
                        .clip(RoundedCornerShape(8.dp))
                        .clickable { selected = null }
                        .testTag("icon_row_none")
                        .padding(horizontal = 8.dp, vertical = 6.dp),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Text(
                        if (selected == null) "◉" else "○",
                        style = MaterialTheme.typography.bodyMedium,
                        color = MaterialTheme.colorScheme.primary,
                    )
                    Text(
                        "无（显示文字）",
                        style = MaterialTheme.typography.bodyMedium,
                        modifier = Modifier
                            .padding(start = 8.dp)
                            .weight(1f, fill = true),
                    )
                }

                if (onImport != null) {
                    TextButton(
                        onClick = { importLauncher.launch(arrayOf("image/*")) },
                        modifier = Modifier.testTag("icon_import_btn"),
                    ) { Text("导入图片文件…") }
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
                            onSave(selected)
                            onDismiss()
                        },
                        modifier = Modifier.testTag("icon_save_btn"),
                    ) { Text("保存") }
                }
            }
        }
    }
}

/**
 * 图标网格单元：缩略图（内置=矢量着色 / 自定义=位图原样，未就绪显示占位框）+ 名称，
 * 选中描边。[modifier] 由调用方传 weight(1f)（等宽网格）。
 */
@Composable
private fun IconCell(
    item: IconItem,
    selected: Boolean,
    bitmap: ImageBitmap?,
    onPick: () -> Unit,
    modifier: Modifier = Modifier,
) {
    Column(
        modifier = modifier
            .clip(RoundedCornerShape(8.dp))
            .clickable(onClick = onPick)
            .testTag("icon_cell_${item.id}")
            .border(
                width = 2.dp,
                color = if (selected) MaterialTheme.colorScheme.primary else Color.Transparent,
                shape = RoundedCornerShape(8.dp),
            )
            .padding(vertical = 8.dp, horizontal = 4.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        val accent = if (selected) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.onSurface
        val builtinDef = if (item.builtin) BuiltinIcons.byId(item.id) else null
        when {
            builtinDef != null -> Icon(
                painter = painterResource(builtinDef.res),
                contentDescription = null,
                tint = accent,
                modifier = Modifier.size(ICON_CELL_THUMB),
            )
            bitmap != null -> Image(
                painter = BitmapPainter(bitmap),
                contentDescription = null,
                modifier = Modifier.size(ICON_CELL_THUMB),
            )
            else -> Box(
                modifier = Modifier
                    .size(ICON_CELL_THUMB)
                    .background(MaterialTheme.colorScheme.surfaceVariant, RoundedCornerShape(4.dp)),
            )
        }
        Text(
            item.label,
            style = MaterialTheme.typography.labelSmall,
            textAlign = TextAlign.Center,
            maxLines = 1,
            modifier = Modifier.padding(top = 4.dp),
        )
    }
}

/** 图标网格列数（等宽 chunked 行）。 */
private const val ICON_GRID_COLUMNS = 4

/** 图标网格缩略图边长。 */
private val ICON_CELL_THUMB = 28.dp

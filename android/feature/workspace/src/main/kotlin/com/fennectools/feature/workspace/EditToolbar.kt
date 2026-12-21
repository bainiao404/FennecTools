package com.fennectools.feature.workspace

import com.fennectools.core.workspace.*

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.fennectools.core.designsystem.LocalCanvasColors
import com.fennectools.core.designsystem.MiIcon
import com.fennectools.core.designsystem.MiIcons

/**
 * 编辑态底部浮动工具栏（0.10.0；0.18.0 数据驱动入口收敛；0.19.0 瘦身；0.32.0 P5.6 对齐
 * 参考稿）：底部居中**深色玻璃胶囊**（`rgba(28,29,34,.78)` + 白 8% 1dp 边 + 0 8px 24px
 * 阴影；内边距 7×10、按钮 9×14 / 13sp SemiBold、竖分隔线、保存=实心蓝 + 勾图标）。
 *
 * 结构/回调/文案与 0.19.0 一致（「＋ 添加组件 | 删除 | 属性 | 另存为 | 取消 | 保存」，
 * 选中触摸板时同样显示「删除」（触摸板可移除），「属性」仅选中画布组件时显示）；外层
 * Box 固定 57dp 槽位高度——保持画布可用高度与 0.19.0 全宽条一致，进出编辑态不改变组件
 * 比例几何。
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
    val hasSelection = selectedId != null
    val isWidget = selectedId != null && selectedId != WorkspaceGeometry.TOUCHPAD_WIDGET_ID
    val canvas = LocalCanvasColors.current
    Box(
        modifier = Modifier
            .fillMaxWidth()
            .height(57.dp),
        contentAlignment = Alignment.Center,
    ) {
        Row(
            modifier = Modifier
                .shadow(elevation = if (canvas.dark) 8.dp else 5.dp, shape = CircleShape, clip = false)
                .clip(CircleShape)
                .background(canvas.glass)
                .border(1.dp, canvas.line, CircleShape)
                .padding(horizontal = 10.dp, vertical = 7.dp),
            horizontalArrangement = Arrangement.spacedBy(4.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            // 文案保持「＋ 添加组件」以兼容既有 androidTest / 用户肌肉记忆（参考稿为图标+文字）
            ToolbarAction(
                text = "＋ 添加组件",
                color = canvas.accent,
                onClick = onAddClick,
            )
            Box(
                modifier = Modifier
                    .padding(horizontal = 2.dp)
                    .size(width = 1.dp, height = 18.dp)
                    .background(canvas.text.copy(alpha = 0.12f)),
            )
            if (hasSelection) {
                ToolbarAction(
                    text = "删除",
                    color = MaterialTheme.colorScheme.error,
                    onClick = onDeleteClick,
                )
            }
            if (isWidget) {
                ToolbarAction(
                    text = "属性",
                    color = canvas.text.copy(alpha = 0.82f),
                    onClick = onPropertiesClick,
                )
            }
            ToolbarAction(
                text = "另存为",
                color = canvas.text.copy(alpha = 0.82f),
                onClick = onSaveAs,
            )
            ToolbarAction(
                text = "取消",
                color = canvas.text.copy(alpha = 0.65f),
                onClick = onCancel,
            )
            ToolbarSaveAction(onClick = onSave)
        }
    }
}

/** 胶囊文字按钮（参考稿 .tb：9×14 内边距 / 13sp 600）。 */
@Composable
private fun ToolbarAction(text: String, color: Color, onClick: () -> Unit) {
    Row(
        modifier = Modifier
            .clip(CircleShape)
            .clickable(onClick = onClick)
            .padding(horizontal = 14.dp, vertical = 9.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(
            text = text,
            style = MaterialTheme.typography.bodySmall.copy(
                fontSize = 13.sp,
                fontWeight = FontWeight.SemiBold,
            ),
            color = color,
        )
    }
}

/** 保存主操作（参考稿 .tb.save：实心蓝 + 勾图标；文字仍为「保存」供测试/语义定位）。 */
@Composable
private fun ToolbarSaveAction(onClick: () -> Unit) {
    val canvas = LocalCanvasColors.current
    Row(
        modifier = Modifier
            .clip(CircleShape)
            .background(canvas.accent)
            .clickable(onClick = onClick)
            .padding(horizontal = 14.dp, vertical = 9.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        MiIcon(
            icon = MiIcons.Check,
            contentDescription = null,
            modifier = Modifier.size(15.dp),
            tint = Color.White,
        )
        Spacer(modifier = Modifier.width(6.dp))
        Text(
            text = "保存",
            style = MaterialTheme.typography.bodySmall.copy(
                fontSize = 13.sp,
                fontWeight = FontWeight.SemiBold,
            ),
            color = Color.White,
        )
    }
}
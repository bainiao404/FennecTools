package com.simpletouch.feature.workspace

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.simpletouch.designsystem.LocalCanvasColors
import com.simpletouch.designsystem.MiIcon
import com.simpletouch.designsystem.MiIcons

/**
 * 剪贴板画布组件（0.35.0）：玻璃面 + 剪贴板图标 + 「剪贴板 · N 条」+ 最新内容预览。
 *
 * 状态（见 docs/clipboard-widget-plan.md §3.4）：
 * - 运行·有历史：预览文本两行 / 图片「图片 W×H」，随 PC 同步实时刷新
 * - 运行·空历史：「暂无内容」；运行·粘贴中：「正在粘贴到 PC…」；灰显：「PC 不支持快捷粘贴」
 * - 编辑态：固定「剪贴板」占位（与任务栏同语义，不读实时数据）
 * - 小尺寸（高 < 44dp 或宽 < 120dp）：退化为单行，防文字挤压
 *
 * 点按/长按语义由调用方按 [ClipboardConfig.tapAction] 注入（另一手势=另一种操作）；
 * 本组件只负责视觉与命中，不直接依赖剪贴板控制器（数据经 [ClipboardPort] 注入）。
 */
@Composable
internal fun ClipboardWidget(
    widget: Clipboard,
    canvasW: Float,
    canvasH: Float,
    editing: Boolean,
    selected: Boolean,
    enabled: Boolean,
    items: List<ClipboardEntry>,
    pasting: Boolean,
    onSelect: () -> Unit,
    onDrag: (Offset) -> Unit,
    onClick: () -> Unit,
    onLongClick: () -> Unit,
) {
    val canvas = LocalCanvasColors.current
    val latest = items.firstOrNull()
    val active = editing || enabled
    val contentColor = if (active) canvas.text else canvas.textDim
    val captionColor = if (active) canvas.textDim else canvas.textDim.copy(alpha = 0.75f)
    val iconTint = if (active) canvas.accent else canvas.textDim

    Box(
        modifier = Modifier
            .canvasNode(
                widget = widget,
                canvasW = canvasW,
                canvasH = canvasH,
                editing = editing,
                enabled = enabled,
                onSelect = onSelect,
                onDrag = onDrag,
                onClick = onClick,
                onLongClick = onLongClick,
            )
            .buttonChrome(widget.shape, filled = active, selected = selected)
            .padding(horizontal = 10.dp, vertical = 6.dp),
        contentAlignment = Alignment.CenterStart,
    ) {
        BoxWithConstraints(modifier = Modifier.fillMaxSize()) {
            val compact = maxHeight < 44.dp || maxWidth < 120.dp
            val iconSize = (minOf(maxWidth, maxHeight) * 0.38f).coerceIn(18.dp, 30.dp)
            val caption = when {
                editing -> "剪贴板"
                pasting -> "剪贴板 · 粘贴中"
                !enabled -> "剪贴板"
                else -> "剪贴板 · ${items.size} 条"
            }
            val body = when {
                editing -> "历史快捷粘贴"
                !enabled -> "PC 不支持快捷粘贴"
                pasting -> "正在粘贴到 PC…"
                latest == null -> "暂无内容"
                else -> latest.preview
            }
            Row(
                modifier = Modifier.fillMaxSize(),
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                MiIcon(
                    icon = MiIcons.Clipboard,
                    contentDescription = null,
                    modifier = Modifier.size(iconSize),
                    tint = iconTint,
                )
                Column(
                    modifier = Modifier.weight(1f),
                    verticalArrangement = Arrangement.spacedBy(1.dp),
                ) {
                    Text(
                        text = caption,
                        style = MaterialTheme.typography.labelSmall.copy(
                            fontSize = 10.sp,
                            fontWeight = FontWeight.Medium,
                        ),
                        color = captionColor,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                    if (!compact) {
                        Text(
                            text = body,
                            style = MaterialTheme.typography.bodyMedium.copy(
                                fontSize = 13.sp,
                                fontWeight = FontWeight.SemiBold,
                            ),
                            color = contentColor,
                            maxLines = 2,
                            overflow = TextOverflow.Ellipsis,
                        )
                    }
                }
            }
        }
    }
}
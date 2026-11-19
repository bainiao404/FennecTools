package com.simpletouch.feature.workspace

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.simpletouch.protocol.CustomHotkey

/**
 * 方向绑定行（0.12.0 旋钮/0.13.0 滚轮配置弹层共用）：左侧方向名，右侧当前绑定 label
 * （未绑定/已失效灰显）+ 清除按钮。绑定为 [KnobBinding]（preset/custom 两类）。
 */
@Composable
internal fun BindingRow(
    label: String,
    binding: KnobBinding?,
    customHotkeys: List<CustomHotkey>,
    onClick: () -> Unit,
    onClear: () -> Unit,
    modifier: Modifier = Modifier,
) {
    Row(
        modifier = modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(8.dp))
            .background(MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.5f))
            .clickable(onClick = onClick)
            .padding(horizontal = 12.dp, vertical = 6.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        // 权重全部 fill=true：「清除」恒钉在行右端（fill=false 的未用满份额会留在行尾，
        // 把按钮推到行中心吃掉行点击——0.12.0 instrumentation 实测）
        Text(label, style = MaterialTheme.typography.bodyMedium)
        Spacer(modifier = Modifier.weight(1f))
        Text(
            bindingLabel(binding, customHotkeys),
            style = MaterialTheme.typography.labelMedium,
            color = if (binding == null) {
                MaterialTheme.colorScheme.onSurfaceVariant
            } else {
                MaterialTheme.colorScheme.onSurface
            },
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
            textAlign = TextAlign.End,
            modifier = Modifier.weight(3f),
        )
        TextButton(onClick = onClear) { Text("清除") }
    }
}

/** 绑定显示名：预置查 [WorkspacePresets]、自定义查 [customHotkeys]，查不到显示「已失效」。 */
internal fun bindingLabel(binding: KnobBinding?, customHotkeys: List<CustomHotkey>): String =
    when (binding?.kind) {
        ButtonKind.PRESET -> WorkspacePresets.byId(binding.refId)?.label ?: "已失效"
        ButtonKind.CUSTOM -> customHotkeys.firstOrNull { it.id == binding.refId }?.label ?: "已失效"
        else -> "未绑定"
    }

/**
 * 居中配置弹层（0.12.0+ Dialog 容器：旋钮/滚轮/摇杆设置与方案管理）内容最大高度——
 * 内容超高（选键面板/多方案列表）时容器内部滚动，弹层恒不出屏。
 */
val CONFIG_DIALOG_MAX_HEIGHT = 560.dp

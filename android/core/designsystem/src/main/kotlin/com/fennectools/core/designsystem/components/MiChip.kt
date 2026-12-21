package com.fennectools.core.designsystem.components

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.fennectools.core.designsystem.MiTokens

/** chip 配色域（0.32.0 P5.5）：浅色页面用 [Light]，工作台深色画布用 [Dark]；0.34.0 浅色画布用 [Light]。 */
enum class MiChipTone { Light, Dark }

/**
 * MIUI 胶囊筛选/选项 chip（§6.4 筛选、P5 方案 chip 共用）：
 * 未选=surfaceVariant 底 + 文字 2；选中=accent-tint 底 + accent 文字。
 * [MiChipTone.Dark]（工作台沉浸态）：未选=白 10% 玻璃底 + CanvasText 文字，
 * 选中=强调色 22% 底 + 强调色文字（浅色调用零变化）。
 */
@Composable
fun MiChip(
    text: String,
    selected: Boolean,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    count: Int? = null,
    trailing: (@Composable () -> Unit)? = null,
    tone: MiChipTone = MiChipTone.Light,
) {
    val background = when {
        tone == MiChipTone.Dark && selected -> MiTokens.Accent.copy(alpha = 0.22f)
        tone == MiChipTone.Dark -> Color.White.copy(alpha = 0.10f)
        selected -> MaterialTheme.colorScheme.primaryContainer
        else -> MaterialTheme.colorScheme.surfaceVariant
    }
    val foreground = when {
        tone == MiChipTone.Dark && selected -> MiTokens.Accent
        tone == MiChipTone.Dark -> MiTokens.CanvasText
        selected -> MaterialTheme.colorScheme.primary
        else -> MaterialTheme.colorScheme.onSurfaceVariant
    }
    Row(
        modifier = modifier
            .clip(CircleShape)
            .background(background)
            .clickable(onClick = onClick)
            .padding(horizontal = 14.dp, vertical = 7.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(
            text = text,
            style = MaterialTheme.typography.bodySmall.copy(
                fontSize = 13.sp,
                fontWeight = if (selected) FontWeight.SemiBold else FontWeight.Medium,
            ),
            color = foreground,
        )
        if (count != null) {
            Spacer(modifier = Modifier.width(5.dp))
            Text(
                text = count.toString(),
                style = MaterialTheme.typography.labelSmall.copy(fontSize = 11.sp),
                color = foreground.copy(alpha = 0.65f),
            )
        }
        if (trailing != null) {
            Spacer(modifier = Modifier.width(5.dp))
            trailing()
        }
    }
}
package com.fennectools.core.designsystem.components

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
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
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.fennectools.core.designsystem.MiExt

/** 状态角标色调：已连接（绿）/ 监听中（琥珀）/ 未监听（中性）。 */
enum class MiBadgeTone { Ok, Warn, Off }

/**
 * 状态角标：tint 底 + 圆点（tint 仅允许出现在这类极小面积，§3.4 规则 1）。
 */
@Composable
fun MiBadge(
    text: String,
    tone: MiBadgeTone = MiBadgeTone.Ok,
    modifier: Modifier = Modifier,
) {
    val color = when (tone) {
        MiBadgeTone.Ok -> MiExt.success
        MiBadgeTone.Warn -> MiExt.warn
        MiBadgeTone.Off -> MiExt.textTertiary
    }
    val background = when (tone) {
        MiBadgeTone.Ok -> color.copy(alpha = 0.14f)
        MiBadgeTone.Warn -> color.copy(alpha = 0.16f)
        MiBadgeTone.Off -> MaterialTheme.colorScheme.surfaceVariant
    }
    Row(
        modifier = modifier
            .clip(CircleShape)
            .background(background)
            .padding(horizontal = 12.dp, vertical = 5.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(
            modifier = Modifier
                .size(7.dp)
                .clip(CircleShape)
                .background(color),
        )
        Spacer(modifier = Modifier.width(6.dp))
        Text(
            text = text,
            style = MaterialTheme.typography.labelSmall.copy(fontWeight = FontWeight.SemiBold),
            color = color,
        )
    }
}
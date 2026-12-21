package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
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
import com.fennectools.core.designsystem.MiExt
import com.fennectools.core.designsystem.MiIcon
import com.fennectools.core.designsystem.MiIcons
import com.fennectools.core.designsystem.MiTokens
import com.fennectools.core.designsystem.components.MiCard

/** 三宫格快捷入口：彩色图标直达，无背景容器（§3.4 规则 2）。 */
@Composable
internal fun QuickEntriesCard(
    touchpadEnabled: Boolean,
    textEnabled: Boolean,
    messagesEnabled: Boolean,
    onOpenTouchpad: () -> Unit,
    onOpenText: () -> Unit,
    onOpenMessages: () -> Unit,
) {
    MiCard(modifier = Modifier.fillMaxWidth()) {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .padding(horizontal = 6.dp, vertical = 16.dp),
        ) {
            QuickEntry(
                label = "触摸板",
                icon = MiIcons.Touch,
                tint = MiTokens.IconAccent,
                enabled = touchpadEnabled,
                onClick = onOpenTouchpad,
                modifier = Modifier.weight(1f),
            )
            QuickEntry(
                label = "文本",
                icon = MiIcons.Text,
                tint = MiTokens.IconText,
                enabled = textEnabled,
                onClick = onOpenText,
                modifier = Modifier.weight(1f),
            )
            QuickEntry(
                label = "消息",
                icon = MiIcons.Chat,
                tint = MiTokens.IconAccent,
                enabled = messagesEnabled,
                onClick = onOpenMessages,
                modifier = Modifier.weight(1f),
            )
        }
    }
}

@Composable
private fun QuickEntry(
    label: String,
    icon: Int,
    tint: Color,
    enabled: Boolean,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
) {
    Column(
        modifier = modifier
            .clip(MaterialTheme.shapes.medium)
            .clickable(enabled = enabled, onClick = onClick)
            .padding(vertical = 6.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        Box(modifier = Modifier.height(46.dp), contentAlignment = Alignment.Center) {
            MiIcon(
                icon = icon,
                contentDescription = null,
                modifier = Modifier.size(30.dp),
                tint = if (enabled) tint else tint.copy(alpha = 0.38f),
            )
        }
        Spacer(modifier = Modifier.height(9.dp))
        Text(
            text = label,
            style = MaterialTheme.typography.bodySmall.copy(
                fontSize = 13.sp,
                fontWeight = FontWeight.Medium,
            ),
            color = if (enabled) MaterialTheme.colorScheme.onSurface else MiExt.textTertiary,
        )
        if (!enabled) {
            Text(
                text = "连接后可用",
                style = MaterialTheme.typography.labelSmall.copy(fontSize = 10.sp),
                color = MiExt.textTertiary,
            )
        }
    }
}

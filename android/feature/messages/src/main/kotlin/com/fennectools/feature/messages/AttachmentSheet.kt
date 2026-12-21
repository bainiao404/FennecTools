package com.fennectools.feature.messages

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.fennectools.core.chat.*
import com.fennectools.core.designsystem.MiExt
import com.fennectools.core.designsystem.MiIcon
import com.fennectools.core.designsystem.MiIcons
import com.fennectools.core.designsystem.MiTokens

/* ================================================================ 附件面板 */

@Composable
internal fun AttachmentSheet(onPick: (String) -> Unit, onDismiss: () -> Unit) {
    Column(
        modifier = Modifier
            .fillMaxWidth()
            .padding(horizontal = 16.dp, vertical = 8.dp),
    ) {
        Text(
            text = "发送附件",
            modifier = Modifier.padding(start = 4.dp, bottom = 12.dp),
            style = MaterialTheme.typography.titleMedium.copy(
                fontSize = 16.sp,
                fontWeight = FontWeight.SemiBold,
            ),
        )
        AttachmentOption(
            icon = MiIcons.Folder,
            tint = MiTokens.Accent,
            tintBackground = MiTokens.AccentTint,
            title = "文件",
            subtitle = "任意类型，自动接收",
            onClick = { onPick("*/*") },
        )
        Spacer(Modifier.height(8.dp))
        AttachmentOption(
            icon = MiIcons.Image,
            tint = MiExt.success,
            tintBackground = MiTokens.OkTint,
            title = "图片",
            subtitle = "相册选择，带缩略图",
            onClick = { onPick("image/*") },
        )
        Spacer(Modifier.height(10.dp))
        Surface(
            modifier = Modifier
                .fillMaxWidth()
                .clickable(onClick = onDismiss),
            shape = RoundedCornerShape(16.dp),
            color = MaterialTheme.colorScheme.surfaceVariant,
        ) {
            Text(
                text = "取消",
                modifier = Modifier.padding(vertical = 13.dp),
                style = MaterialTheme.typography.bodyMedium.copy(
                    fontSize = 14.sp,
                    fontWeight = FontWeight.SemiBold,
                ),
                color = MiTokens.Accent,
                textAlign = TextAlign.Center,
            )
        }
        Spacer(Modifier.height(14.dp))
    }
}

@Composable
private fun AttachmentOption(
    icon: Int,
    tint: Color,
    tintBackground: Color,
    title: String,
    subtitle: String,
    onClick: () -> Unit,
) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(16.dp))
            .background(MaterialTheme.colorScheme.surfaceVariant)
            .clickable(onClick = onClick)
            .padding(horizontal = 13.dp, vertical = 11.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        Box(
            modifier = Modifier
                .size(40.dp)
                .clip(RoundedCornerShape(12.dp))
                .background(tintBackground),
            contentAlignment = Alignment.Center,
        ) {
            MiIcon(
                icon = icon,
                contentDescription = null,
                modifier = Modifier.size(23.dp),
                tint = tint,
            )
        }
        Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(2.dp)) {
            Text(
                text = title,
                style = MaterialTheme.typography.bodyMedium.copy(
                    fontSize = 14.sp,
                    fontWeight = FontWeight.SemiBold,
                ),
            )
            Text(
                text = subtitle,
                style = MaterialTheme.typography.labelSmall.copy(fontSize = 11.sp),
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
        MiIcon(
            icon = MiIcons.ChevronRight,
            contentDescription = null,
            modifier = Modifier.size(17.dp),
            tint = MiExt.textTertiary,
        )
    }
}

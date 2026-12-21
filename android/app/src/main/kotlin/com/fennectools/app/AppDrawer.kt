package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalDrawerSheet
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.fennectools.core.designsystem.MiExt
import com.fennectools.core.designsystem.MiIcon
import com.fennectools.core.designsystem.MiIcons
import com.fennectools.core.designsystem.MiTokens

/**
 * S4：全局抽屉（自 MainActivity 抽出）。导航项由 [AppDestination] 元数据驱动，
 * 新增页面只需加 enum 条目，不再改抽屉文案/图标/门控三处。
 */
@Composable
fun AppDrawerContent(
    selected: AppDestination,
    channelReady: Boolean,
    messageUnread: Int = 0,
    onSelect: (AppDestination) -> Unit,
) {
    val context = LocalContext.current
    val versionName = remember {
        runCatching {
            context.packageManager.getPackageInfo(context.packageName, 0).versionName
        }.getOrNull() ?: ""
    }
    // API 30 无真实模糊：不透明 surface + 右侧 26dp 圆角降级（方案 §5.1）
    ModalDrawerSheet(
        modifier = Modifier.width(280.dp),
        drawerShape = RoundedCornerShape(topEnd = 26.dp, bottomEnd = 26.dp),
        drawerContainerColor = MaterialTheme.colorScheme.surface,
    ) {
        Column(modifier = Modifier.fillMaxSize()) {
            // 品牌头：蓝渐变方块 logo + 应用名 + 连接说明
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .padding(start = 20.dp, end = 20.dp, top = 24.dp, bottom = 18.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Box(
                    modifier = Modifier
                        .size(42.dp)
                        .clip(RoundedCornerShape(14.dp))
                        .background(
                            Brush.linearGradient(listOf(MiTokens.Accent, MiTokens.AccentLight)),
                        ),
                    contentAlignment = Alignment.Center,
                ) {
                    MiIcon(
                        icon = MiIcons.Touch,
                        contentDescription = null,
                        modifier = Modifier.size(22.dp),
                        tint = Color.White,
                    )
                }
                Spacer(modifier = Modifier.width(12.dp))
                Column {
                    Text(
                        "FennecTools",
                        style = MaterialTheme.typography.titleMedium.copy(
                            fontSize = 16.sp,
                            fontWeight = FontWeight.Bold,
                        ),
                    )
                    Text(
                        if (channelReady) "蓝牙外设 · 已连接" else "蓝牙外设 · 未连接",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                }
            }
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .weight(1f)
                    .padding(horizontal = 12.dp),
                verticalArrangement = Arrangement.spacedBy(2.dp),
            ) {
                for (destination in AppDestination.entries) {
                    AppDrawerItem(
                        destination = destination,
                        selected = selected == destination,
                        enabled = !destination.requiresConnection || channelReady,
                        unread = if (destination == AppDestination.MESSAGES) messageUnread else 0,
                        onSelect = onSelect,
                    )
                }
            }
            Text(
                "FennecTools · v$versionName",
                style = MaterialTheme.typography.labelSmall,
                color = MiExt.textTertiary,
                modifier = Modifier.padding(start = 22.dp, bottom = 16.dp),
            )
        }
    }
}

@Composable
private fun AppDrawerItem(
    destination: AppDestination,
    selected: Boolean,
    enabled: Boolean,
    unread: Int,
    onSelect: (AppDestination) -> Unit,
) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(16.dp))
            .background(
                if (selected) MaterialTheme.colorScheme.primaryContainer else Color.Transparent,
            )
            .clickable { if (enabled) onSelect(destination) }
            .padding(horizontal = 14.dp, vertical = 12.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        MiIcon(
            icon = destination.icon,
            contentDescription = null,
            modifier = Modifier.size(20.dp),
            tint = if (enabled) destination.tint else destination.tint.copy(alpha = 0.38f),
        )
        Spacer(modifier = Modifier.width(14.dp))
        Text(
            text = destination.title,
            modifier = Modifier.weight(1f),
            style = MaterialTheme.typography.bodyMedium.copy(
                fontWeight = if (selected) FontWeight.SemiBold else FontWeight.Medium,
            ),
            color = when {
                selected -> MaterialTheme.colorScheme.primary
                !enabled -> MiExt.textTertiary
                else -> MaterialTheme.colorScheme.onSurface
            },
        )
        if (unread > 0) {
            Box(
                modifier = Modifier
                    .clip(CircleShape)
                    .background(MiTokens.Danger)
                    .padding(horizontal = 6.dp, vertical = 2.dp),
                contentAlignment = Alignment.Center,
            ) {
                Text(
                    text = if (unread > 99) "99+" else unread.toString(),
                    style = MaterialTheme.typography.labelSmall.copy(
                        fontSize = 10.sp,
                        fontWeight = FontWeight.Bold,
                    ),
                    color = Color.White,
                )
            }
        } else if (!enabled) {
            Text(
                text = "连接后可用",
                modifier = Modifier
                    .clip(CircleShape)
                    .background(MaterialTheme.colorScheme.surfaceVariant)
                    .padding(horizontal = 8.dp, vertical = 3.dp),
                style = MaterialTheme.typography.labelSmall.copy(fontSize = 10.sp),
                color = MiExt.textTertiary,
            )
        }
    }
}
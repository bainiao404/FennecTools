package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import android.annotation.SuppressLint
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.PowerManager
import android.provider.Settings
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.fennectools.core.designsystem.MiDimens
import com.fennectools.core.designsystem.MiExt
import com.fennectools.core.designsystem.MiIcon
import com.fennectools.core.designsystem.MiIcons
import com.fennectools.core.designsystem.MiTokens
import com.fennectools.core.designsystem.components.MiButton
import com.fennectools.core.designsystem.components.MiButtonKind
import com.fennectools.core.designsystem.components.MiCard
import com.fennectools.core.designsystem.components.MiRow
import com.fennectools.core.transport.LinkKind
import kotlinx.coroutines.delay
import java.util.Locale

@Composable
internal fun ConnectionHeroCard(
    statusText: String,
    listening: Boolean,
    connected: Boolean,
    connectedAtMs: Long?,
    transport: LinkKind?,
    onStart: () -> Unit,
    onStop: () -> Unit,
) {
    // "已连接: DESKTOP-XXX" → 设备名；时长以会话层 recorded 时刻为准（跨页面往返不重置）
    val deviceName = statusText.removePrefix("已连接: ").takeIf {
        connected && statusText.startsWith("已连接: ")
    }
    // 已连接时长每秒刷新；用 LaunchedEffect + state 替代 produceState（后者被 lint 误判
// "never assigns value"）。断开后不再启动计时循环。
    var now by remember(connectedAtMs) { mutableStateOf(System.currentTimeMillis()) }
    LaunchedEffect(connectedAtMs) {
        if (connectedAtMs == null) return@LaunchedEffect
        while (true) {
            now = System.currentTimeMillis()
            delay(1000)
        }
    }
    val duration = connectedAtMs?.let { formatDuration((now - it).coerceAtLeast(0L)) } ?: "00:00:00"

    MiCard(modifier = Modifier.fillMaxWidth()) {
        Column(modifier = Modifier.fillMaxWidth().padding(MiDimens.CardPadding)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Box(modifier = Modifier.size(44.dp), contentAlignment = Alignment.Center) {
                    MiIcon(
                        icon = MiIcons.Monitor,
                        contentDescription = null,
                        modifier = Modifier.size(34.dp),
                        tint = MiTokens.IconAccent,
                    )
                }
                Spacer(modifier = Modifier.width(14.dp))
                Column(modifier = Modifier.weight(1f)) {
                    Text(
                        text = deviceName ?: "FennecTools",
                        style = MaterialTheme.typography.titleMedium.copy(
                            fontSize = 17.sp,
                            fontWeight = FontWeight.Bold,
                        ),
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                    Text(
                        text = if (connected) {
                            val channel = when (transport) {
                                LinkKind.LAN -> " · 局域网"
                                LinkKind.BLUETOOTH -> " · 蓝牙"
                                null -> ""
                            }
                            "已连接 $duration$channel"
                        } else statusText,
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                        maxLines = 2,
                        overflow = TextOverflow.Ellipsis,
                    )
                }
            }
            Spacer(modifier = Modifier.height(18.dp))
            MiButton(
                text = if (listening) "停止监听" else "启动监听",
                onClick = { if (listening) onStop() else onStart() },
                kind = if (listening) MiButtonKind.Danger else MiButtonKind.Primary,
                iconRes = MiIcons.Power,
                modifier = Modifier.fillMaxWidth(),
            )
        }
    }
}

/**
 * M4 后台保活引导（未加白名单时显示）：电池优化白名单一键申请 + MIUI 手动权限提示。
 * 行为不变：点击即跳系统页并乐观置已处理；用户拒绝则下次冷启动再次提示。
 */
@Composable
internal fun BatteryGuideCard() {
    val context = LocalContext.current
    val powerManager = remember { context.getSystemService(Context.POWER_SERVICE) as PowerManager }
    var whitelisted by remember {
        mutableStateOf(powerManager.isIgnoringBatteryOptimizations(context.packageName))
    }
    if (whitelisted) return

    MiCard(modifier = Modifier.fillMaxWidth()) {
        MiRow(
            title = "加入电池优化白名单",
            subtitle = "为避免息屏/后台断连：① 点右侧按钮加入白名单；" +
                "② MIUI 设备请在「系统设置→应用管理→FennecTools」中开启「自启动」「后台弹出界面」",
            leading = {
                MiIcon(
                    icon = MiIcons.Shield,
                    contentDescription = null,
                    modifier = Modifier.size(24.dp),
                    tint = MiExt.warn,
                )
            },
            trailing = {
                MiButton(
                    text = "去设置",
                    onClick = {
                        @SuppressLint("BatteryLife")
                        val intent = Intent(
                            Settings.ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS,
                            Uri.parse("package:${context.packageName}"),
                        )
                        context.startActivity(intent)
                        whitelisted = true // 乐观置已处理；用户若拒绝，下次冷启动会再次提示
                    },
                    kind = MiButtonKind.Text,
                )
            },
        )
    }
}

/** 秒数 → HH:mm:ss（仅展示用；跨天/异常回拨已用 coerceAtLeast 兜底）。 */
private fun formatDuration(ms: Long): String {
    val totalSeconds = ms / 1000
    return String.format(
        Locale.US,
        "%02d:%02d:%02d",
        totalSeconds / 3600,
        (totalSeconds % 3600) / 60,
        totalSeconds % 60,
    )
}

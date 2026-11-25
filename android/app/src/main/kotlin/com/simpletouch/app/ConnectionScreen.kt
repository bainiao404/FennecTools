package com.simpletouch.app

import android.annotation.SuppressLint
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.PowerManager
import android.provider.Settings
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.simpletouch.designsystem.MiDimens
import com.simpletouch.designsystem.MiExt
import com.simpletouch.designsystem.MiIcon
import com.simpletouch.designsystem.MiIcons
import com.simpletouch.designsystem.MiTokens
import com.simpletouch.designsystem.components.MiButton
import com.simpletouch.designsystem.components.MiButtonKind
import com.simpletouch.designsystem.components.MiCard
import com.simpletouch.designsystem.components.MiRow
import kotlinx.coroutines.delay
import java.util.Locale

/**
 * 连接页（0.32.0 P2 自 MainActivity 抽出并按 MIUI 语言重排）：
 * 状态主卡 → 电池白名单引导卡 → 三宫格快捷入口 → 运行日志卡。
 *
 * 行为与 0.31.0 一致：启停监听、白名单跳转、三入口导航、日志滚动；
 * 仅新增「已连接时长」展示（本地计时，不触协议/会话状态）。
 */
@Composable
internal fun ConnectionScreen(
    session: SessionController,
    onStart: () -> Unit,
    onStop: () -> Unit,
    touchpadEnabled: Boolean,
    textEnabled: Boolean,
    filesEnabled: Boolean,
    onOpenTouchpad: () -> Unit,
    onOpenText: () -> Unit,
    onOpenFiles: () -> Unit,
) {
    val statusText = session.status.value
    val listening = session.listening.value
    val connected = session.channel.value != null
    val connectedAtMs = session.connectedAtMs.value
    val logs = session.logs

    Column(
        modifier = Modifier
            .fillMaxSize()
            .padding(
                start = MiDimens.PageHorizontal,
                end = MiDimens.PageHorizontal,
                top = MiDimens.PageTop,
                bottom = MiDimens.PageBottom,
            ),
        verticalArrangement = Arrangement.spacedBy(MiDimens.CardGap),
    ) {
        ConnectionHeroCard(
            statusText = statusText,
            listening = listening,
            connected = connected,
            connectedAtMs = connectedAtMs,
            onStart = onStart,
            onStop = onStop,
        )
        BatteryGuideCard()
        QuickEntriesCard(
            touchpadEnabled = touchpadEnabled,
            textEnabled = textEnabled,
            filesEnabled = filesEnabled,
            onOpenTouchpad = onOpenTouchpad,
            onOpenText = onOpenText,
            onOpenFiles = onOpenFiles,
        )
        RunLogCard(logs = logs, modifier = Modifier.weight(1f).fillMaxWidth())
    }
}

@Composable
private fun ConnectionHeroCard(
    statusText: String,
    listening: Boolean,
    connected: Boolean,
    connectedAtMs: Long?,
    onStart: () -> Unit,
    onStop: () -> Unit,
) {
    // "已连接: DESKTOP-XXX" → 设备名；时长以会话层 recorded 时刻为准（跨页面往返不重置）
    val deviceName = statusText.removePrefix("已连接: ").takeIf {
        connected && statusText.startsWith("已连接: ")
    }
    val now by produceState(System.currentTimeMillis(), connectedAtMs) {
        if (connectedAtMs == null) return@produceState
        while (true) {
            value = System.currentTimeMillis()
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
                        text = deviceName ?: "SimpleTouch",
                        style = MaterialTheme.typography.titleMedium.copy(
                            fontSize = 17.sp,
                            fontWeight = FontWeight.Bold,
                        ),
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                    Text(
                        text = if (connected) "已连接 $duration" else statusText,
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
private fun BatteryGuideCard() {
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
                "② MIUI 设备请在「系统设置→应用管理→SimpleTouch」中开启「自启动」「后台弹出界面」",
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

/** 三宫格快捷入口：彩色图标直达，无背景容器（§3.4 规则 2）。 */
@Composable
private fun QuickEntriesCard(
    touchpadEnabled: Boolean,
    textEnabled: Boolean,
    filesEnabled: Boolean,
    onOpenTouchpad: () -> Unit,
    onOpenText: () -> Unit,
    onOpenFiles: () -> Unit,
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
                label = "文件互传",
                icon = MiIcons.Folder,
                tint = MiTokens.IconFile,
                enabled = filesEnabled,
                onClick = onOpenFiles,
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

/** 运行日志卡：标题 + 时间/内容双列 + 新日志自动滚底。 */
@Composable
private fun RunLogCard(logs: List<String>, modifier: Modifier = Modifier) {
    val listState = rememberLazyListState()
    val lastLine = logs.lastOrNull()
    LaunchedEffect(logs.size, lastLine) {
        if (lastLine != null) listState.animateScrollToItem(logs.lastIndex)
    }

    MiCard(modifier = modifier) {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .padding(start = 18.dp, end = 18.dp, top = 14.dp, bottom = 10.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Text(
                text = "运行日志",
                modifier = Modifier.weight(1f),
                style = MaterialTheme.typography.titleSmall.copy(fontSize = 15.sp),
            )
            Text(
                text = "共 ${logs.size} 条",
                style = MaterialTheme.typography.bodySmall.copy(fontSize = 12.sp),
                color = MiExt.textTertiary,
            )
        }
        LazyColumn(
            state = listState,
            modifier = Modifier
                .fillMaxWidth()
                .weight(1f),
            contentPadding = PaddingValues(start = 18.dp, end = 18.dp, bottom = 14.dp),
            verticalArrangement = Arrangement.spacedBy(7.dp),
        ) {
            if (logs.isEmpty()) {
                item {
                    Text(
                        text = "暂无日志",
                        style = MaterialTheme.typography.bodySmall,
                        color = MiExt.textTertiary,
                    )
                }
            }
            items(logs) { line -> LogLine(line) }
        }
    }
}

@Composable
private fun LogLine(line: String) {
    val style = MaterialTheme.typography.bodySmall.copy(
        fontFamily = FontFamily.Monospace,
        fontSize = 12.sp,
        lineHeight = 17.sp,
    )
    val hasTime = line.length >= 8 && line[2] == ':' && line[5] == ':'
    Row(
        modifier = Modifier.fillMaxWidth(),
        verticalAlignment = Alignment.Top,
    ) {
        if (hasTime) {
            Text(
                text = line.take(8),
                style = style,
                color = MiExt.textTertiary,
            )
            Spacer(modifier = Modifier.width(8.dp))
            Text(
                text = line.drop(8).trimStart(),
                modifier = Modifier.weight(1f),
                style = style,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        } else {
            Text(
                text = line,
                style = style,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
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
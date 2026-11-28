package com.simpletouch.app

import android.annotation.SuppressLint
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.PowerManager
import android.provider.Settings
import android.widget.Toast
import androidx.compose.foundation.clickable
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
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
import com.simpletouch.net.LanDiscoveredPc
import com.simpletouch.protocol.ProtocolConsts
import com.simpletouch.transport.LinkKind
import kotlinx.coroutines.delay
import java.util.Locale

/**
 * 连接页（0.32.0 P2 自 MainActivity 抽出并按 MIUI 语言重排）：
 * 状态主卡 → 电池白名单引导卡 → 局域网直连卡 → 三宫格快捷入口 → 运行日志卡。
 *
 * 行为与 0.31.0 一致：启停监听、白名单跳转、三入口导航、日志滚动；
 * 仅新增「已连接时长」展示（本地计时，不触协议/会话状态）。
 * 0.37.0 P3：局域网配对卡（LAN_INFO 地址、配对码 → 设备令牌、已配对管理）。
 */
@Composable
internal fun ConnectionScreen(
    session: SessionController,
    settings: SettingsStore,
    lan: LanController,
    onStart: () -> Unit,
    onStop: () -> Unit,
    touchpadEnabled: Boolean,
    textEnabled: Boolean,
    messagesEnabled: Boolean,
    onOpenTouchpad: () -> Unit,
    onOpenText: () -> Unit,
    onOpenMessages: () -> Unit,
) {
    val statusText = session.status.value
    val listening = session.listening.value
    val connected = session.channel.value != null
    val connectedAtMs = session.connectedAtMs.value
    val logs = session.logs

    Column(
        modifier = Modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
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
            transport = session.transport.value,
            onStart = onStart,
            onStop = onStop,
        )
        BatteryGuideCard()
        LanCard(settings = settings, lan = lan, session = session)
        QuickEntriesCard(
            touchpadEnabled = touchpadEnabled,
            textEnabled = textEnabled,
            messagesEnabled = messagesEnabled,
            onOpenTouchpad = onOpenTouchpad,
            onOpenText = onOpenText,
            onOpenMessages = onOpenMessages,
        )
        RunLogCard(
            logs = logs,
            modifier = Modifier
                .fillMaxWidth()
                .height(220.dp),
        )
    }
}

@Composable
private fun ConnectionHeroCard(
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

/**
 * 0.37.0 局域网直连卡（手机 = Client）：展示 PC 地址/监听状态，
 * 配对新 PC（配对码 → 设备令牌）与已配对管理。
 */
@Composable
private fun LanCard(settings: SettingsStore, lan: LanController, session: SessionController) {
    val context = LocalContext.current
    val info = lan.info.value
    val pairs = lan.pairs
    val pairing = lan.pairing.value
    val connecting = lan.connecting.value
    val transport = session.transport.value
    val listening = info != null && info.flags and ProtocolConsts.Lan.FLAG_LISTENING != 0
    var showPair by remember { mutableStateOf(false) }
    var showManage by remember { mutableStateOf(false) }
    var showDiscovery by remember { mutableStateOf(false) }

    val endpoint: String? = info?.let { current ->
        current.addresses.firstOrNull()?.let { "$it:${current.port}" }
    } ?: pairs.firstOrNull()?.let { pair ->
        pair.addresses.firstOrNull()?.let { "$it:${pair.port}" }
    }
    val subtitle = buildString {
        append(lan.status.value)
        if (transport == LinkKind.LAN) append(" · 当前通道局域网")
        if (endpoint != null) append(" · ").append(endpoint)
    }

    MiCard(modifier = Modifier.fillMaxWidth()) {
        Column(modifier = Modifier.fillMaxWidth().padding(MiDimens.CardPadding)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                MiIcon(
                    icon = MiIcons.Link,
                    contentDescription = null,
                    modifier = Modifier.size(26.dp),
                    tint = MiTokens.IconAccent,
                )
                Spacer(modifier = Modifier.width(14.dp))
                Column(modifier = Modifier.weight(1f)) {
                    Text(
                        text = "局域网直连",
                        style = MaterialTheme.typography.titleMedium.copy(
                            fontSize = 16.sp,
                            fontWeight = FontWeight.SemiBold,
                        ),
                    )
                    Text(
                        text = subtitle,
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                        maxLines = 2,
                        overflow = TextOverflow.Ellipsis,
                    )
                }
                Switch(
                    checked = settings.lanClientEnabled,
                    onCheckedChange = { settings.updateLanClientEnabled(it) },
                    enabled = !pairing,
                )
            }
            Spacer(modifier = Modifier.height(10.dp))
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                MiButton(
                    text = "配对新 PC",
                    onClick = {
                        if (info != null && !listening) {
                            Toast.makeText(context, "PC 未启用局域网服务", Toast.LENGTH_SHORT).show()
                        } else {
                            lan.requestInfo()
                            showPair = true
                        }
                    },
                    kind = MiButtonKind.Primary,
                    modifier = Modifier.weight(1f),
                    enabled = !pairing && !connecting,
                )
                MiButton(
                    text = "发现附近 PC",
                    onClick = { showDiscovery = true },
                    kind = MiButtonKind.Outline,
                    enabled = !pairing && !connecting,
                )
                if (pairs.isNotEmpty()) {
                    MiButton(
                        text = "管理 ${pairs.size}",
                        onClick = { showManage = true },
                        kind = MiButtonKind.Text,
                        enabled = !pairing,
                    )
                }
            }
            if (connecting) {
                Spacer(modifier = Modifier.height(8.dp))
                Row(verticalAlignment = Alignment.CenterVertically) {
                    CircularProgressIndicator(
                        modifier = Modifier.size(16.dp),
                        strokeWidth = 2.dp,
                    )
                    Spacer(modifier = Modifier.width(8.dp))
                    Text("正在连接局域网…", style = MaterialTheme.typography.bodySmall)
                }
            } else if (pairs.isNotEmpty()) {
                Spacer(modifier = Modifier.height(4.dp))
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text(
                        text = when (transport) {
                            LinkKind.LAN -> "当前通道：局域网"
                            LinkKind.BLUETOOTH -> "当前通道：蓝牙"
                            null -> "未连接"
                        },
                        modifier = Modifier.weight(1f),
                        style = MaterialTheme.typography.bodySmall,
                        color = if (transport == LinkKind.LAN) {
                            MaterialTheme.colorScheme.primary
                        } else {
                            MiExt.textTertiary
                        },
                    )
                    if (transport != LinkKind.LAN) {
                        MiButton(
                            text = if (transport == LinkKind.BLUETOOTH) "切换到局域网" else "连接已配对 PC",
                            onClick = {
                                lan.connect(manual = true) { ok, message ->
                                    Toast.makeText(
                                        context,
                                        message,
                                        if (ok) Toast.LENGTH_SHORT else Toast.LENGTH_LONG,
                                    ).show()
                                }
                            },
                            kind = MiButtonKind.Outline,
                            compact = true,
                            enabled = !pairing,
                        )
                    }
                }
            }
            if (pairing) {
                Spacer(modifier = Modifier.height(8.dp))
                Row(verticalAlignment = Alignment.CenterVertically) {
                    CircularProgressIndicator(
                        modifier = Modifier.size(16.dp),
                        strokeWidth = 2.dp,
                    )
                    Spacer(modifier = Modifier.width(8.dp))
                    Text("正在配对…", style = MaterialTheme.typography.bodySmall)
                }
            }
            lan.error.value?.let { message ->
                Spacer(modifier = Modifier.height(4.dp))
                Text(
                    text = message,
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.error,
                )
            }
            if (info == null && pairs.isEmpty()) {
                Spacer(modifier = Modifier.height(6.dp))
                Text(
                    text = "首次配对：点「发现附近 PC」自动扫描局域网，或读取 PC 端配对码后手动输入。",
                    style = MaterialTheme.typography.bodySmall,
                    color = MiExt.textTertiary,
                )
            }
        }
    }

    if (showPair) {
        PairLanPcDialog(lan = lan, onDismiss = { showPair = false })
    }
    if (showManage) {
        ManageLanPairsDialog(lan = lan, onDismiss = { showManage = false })
    }
    if (showDiscovery) {
        DiscoverySheet(lan = lan, session = session, onDismiss = { showDiscovery = false })
    }
}

/** 配对弹层：地址/端口 + PC 自定义配对码 → 认证并保存 32B 设备令牌。 */
@Composable
private fun PairLanPcDialog(
    lan: LanController,
    initialAddress: String? = null,
    initialPort: Int? = null,
    onDismiss: () -> Unit,
) {
    val context = LocalContext.current
    val suggested = remember { lan.suggestedEndpoint() }
    var address by remember { mutableStateOf(initialAddress ?: suggested?.first ?: "") }
    var port by remember {
        mutableStateOf((initialPort ?: suggested?.second ?: ProtocolConsts.Lan.TCP_PORT).toString())
    }
    var code by remember { mutableStateOf("") }
    var errorText by remember { mutableStateOf<String?>(null) }
    val pairing = lan.pairing.value

    AlertDialog(
        onDismissRequest = { if (!pairing) onDismiss() },
        title = { Text("配对新 PC") },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
                Text(
                    text = "在 PC 端「局域网直连」卡片启用服务并读取配对码。地址可与端口一起填写（如 192.168.1.20:47821）。",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
                OutlinedTextField(
                    value = address,
                    onValueChange = { address = it },
                    label = { Text("PC 地址") },
                    singleLine = true,
                    enabled = !pairing,
                    modifier = Modifier.fillMaxWidth(),
                )
                OutlinedTextField(
                    value = port,
                    onValueChange = { port = it.filter(Char::isDigit).take(5) },
                    label = { Text("端口") },
                    singleLine = true,
                    enabled = !pairing,
                    modifier = Modifier.fillMaxWidth(),
                )
                OutlinedTextField(
                    value = code,
                    onValueChange = { code = it.take(32) },
                    label = { Text("配对码") },
                    singleLine = true,
                    enabled = !pairing,
                    modifier = Modifier.fillMaxWidth(),
                )
                if (pairing) {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        CircularProgressIndicator(
                            modifier = Modifier.size(16.dp),
                            strokeWidth = 2.dp,
                        )
                        Spacer(modifier = Modifier.width(8.dp))
                        Text("正在验证配对码…", style = MaterialTheme.typography.bodySmall)
                    }
                }
                errorText?.let { message ->
                    Text(
                        text = message,
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.error,
                    )
                }
            }
        },
        confirmButton = {
            TextButton(
                enabled = !pairing,
                onClick = {
                    errorText = null
                    val (host, parsedPort) = parseLanEndpoint(
                        address,
                        port.toIntOrNull() ?: 0,
                    )
                    lan.pair(host, parsedPort, code) { ok, message ->
                        if (ok) {
                            Toast.makeText(context, message, Toast.LENGTH_SHORT).show()
                            onDismiss()
                        } else {
                            errorText = message
                        }
                    }
                },
            ) { Text("连接并保存") }
        },
        dismissButton = {
            TextButton(enabled = !pairing, onClick = onDismiss) { Text("取消") }
        },
    )
}

/**
 * P4 发现弹层：打开即扫描（UDP 47820，约 1.2 s）；已配对项显示状态，
 * 未配对项可直接进入配对弹层（地址/端口预填）。
 */
@Composable
private fun DiscoverySheet(lan: LanController, session: SessionController, onDismiss: () -> Unit) {
    val context = LocalContext.current
    val results = lan.discovered.value
    val scanning = lan.discovering.value
    val connecting = lan.connecting.value
    val error = lan.discoveryError.value
    val pairs = lan.pairs
    val repair = lan.needsRepair.value
    val transport = session.transport.value
    var pairTarget by remember { mutableStateOf<LanDiscoveredPc?>(null) }

    LaunchedEffect(Unit) { lan.scan() }

    AlertDialog(
        onDismissRequest = {
            lan.cancelScan()
            onDismiss()
        },
        title = { Text("发现附近 PC") },
        text = {
            Column(
                modifier = Modifier
                    .heightIn(max = 380.dp)
                    .verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(6.dp),
            ) {
                if (scanning) {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        CircularProgressIndicator(
                            modifier = Modifier.size(16.dp),
                            strokeWidth = 2.dp,
                        )
                        Spacer(modifier = Modifier.width(8.dp))
                        Text("正在扫描局域网…", style = MaterialTheme.typography.bodySmall)
                    }
                }
                if (connecting) {
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        CircularProgressIndicator(
                            modifier = Modifier.size(16.dp),
                            strokeWidth = 2.dp,
                        )
                        Spacer(modifier = Modifier.width(8.dp))
                        Text("正在连接局域网…", style = MaterialTheme.typography.bodySmall)
                    }
                }
                error?.let { message ->
                    Text(
                        text = message,
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.error,
                    )
                }
                if (!scanning && results.isEmpty() && error == null) {
                    Text(
                        text = "未发现 PC",
                        style = MaterialTheme.typography.bodyMedium,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                }
                results.forEach { result ->
                    val pair = pairs.firstOrNull { it.pcId == result.pcId }
                    val needRepair = pair != null && repair.contains(result.pcId)
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        Column(modifier = Modifier.weight(1f)) {
                            Text(
                                text = result.name,
                                style = MaterialTheme.typography.bodyMedium,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis,
                            )
                            Text(
                                text = "${result.address}:${result.port}",
                                style = MaterialTheme.typography.bodySmall,
                                color = MaterialTheme.colorScheme.onSurfaceVariant,
                            )
                            val state = buildList {
                                if (pair == null) add("未配对")
                                if (needRepair) add("PC 已无此配对")
                                if (!result.listening) add("PC 未监听")
                                if (!result.pairingEnabled) add("配对未开启")
                            }
                            if (state.isNotEmpty()) {
                                Text(
                                    text = state.joinToString(" · "),
                                    style = MaterialTheme.typography.labelSmall,
                                    color = if (needRepair || !result.listening) {
                                        MaterialTheme.colorScheme.error
                                    } else {
                                        MiExt.textTertiary
                                    },
                                )
                            }
                        }
                        when {
                            pair != null && !needRepair && transport == LinkKind.LAN -> Text(
                                text = "已连接",
                                style = MaterialTheme.typography.bodySmall,
                                color = MaterialTheme.colorScheme.primary,
                            )
                            pair != null && !needRepair -> TextButton(
                                enabled = !scanning && !connecting,
                                onClick = {
                                    lan.connect(manual = true, pair = pair) { ok, message ->
                                        Toast.makeText(
                                            context,
                                            message,
                                            if (ok) Toast.LENGTH_SHORT else Toast.LENGTH_LONG,
                                        ).show()
                                    }
                                },
                            ) {
                                Text("连接")
                            }
                            else -> TextButton(
                                enabled = result.listening && result.pairingEnabled && !scanning,
                                onClick = { pairTarget = result },
                            ) {
                                Text(if (needRepair) "重新配对" else "配对")
                            }
                        }
                    }
                }
                Text(
                    text = "后台每 60 秒自动刷新（可在设置关闭）。发现仅更新地址，不会切换当前连接方式。",
                    style = MaterialTheme.typography.labelSmall,
                    color = MiExt.textTertiary,
                )
            }
        },
        confirmButton = {
            TextButton(enabled = !scanning, onClick = { lan.scan() }) { Text("重新扫描") }
        },
        dismissButton = {
            TextButton(
                onClick = {
                    lan.cancelScan()
                    onDismiss()
                },
            ) { Text("关闭") }
        },
    )

    pairTarget?.let { target ->
        PairLanPcDialog(
            lan = lan,
            initialAddress = target.address,
            initialPort = target.port,
            onDismiss = { pairTarget = null },
        )
    }
}

/** 已配对 PC 管理：忘记即删除本地令牌（PC 侧需另行重置）。 */
@Composable
private fun ManageLanPairsDialog(lan: LanController, onDismiss: () -> Unit) {
    val context = LocalContext.current
    val repair = lan.needsRepair.value
    val connecting = lan.connecting.value
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("已配对 PC") },
        text = {
            val pairs = lan.pairs
            if (pairs.isEmpty()) {
                Text("尚未配对任何 PC", style = MaterialTheme.typography.bodyMedium)
            } else {
                Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
                    pairs.forEach { pair ->
                        Row(verticalAlignment = Alignment.CenterVertically) {
                            Column(modifier = Modifier.weight(1f)) {
                                Text(
                                    text = pair.name,
                                    style = MaterialTheme.typography.bodyMedium,
                                    maxLines = 1,
                                    overflow = TextOverflow.Ellipsis,
                                )
                                Text(
                                    text = pair.addresses.firstOrNull()
                                        ?.let { "$it:${pair.port}" }
                                        ?: "地址未记录",
                                    style = MaterialTheme.typography.bodySmall,
                                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                                )
                                val status = buildList {
                                    add(if (pair.lastTransport == "lan") "上次：局域网" else "上次：蓝牙")
                                    if (repair.contains(pair.pcId)) add("需重新配对")
                                }.joinToString(" · ")
                                Text(
                                    text = status,
                                    style = MaterialTheme.typography.labelSmall,
                                    color = if (repair.contains(pair.pcId)) {
                                        MaterialTheme.colorScheme.error
                                    } else {
                                        MiExt.textTertiary
                                    },
                                )
                            }
                            TextButton(
                                enabled = !connecting,
                                onClick = {
                                    lan.connect(manual = true, pair = pair) { ok, message ->
                                        Toast.makeText(
                                            context,
                                            message,
                                            if (ok) Toast.LENGTH_SHORT else Toast.LENGTH_LONG,
                                        ).show()
                                    }
                                },
                            ) { Text("连接") }
                            TextButton(onClick = { lan.forget(pair.pcId) }) {
                                Text("忘记", color = MaterialTheme.colorScheme.error)
                            }
                        }
                    }
                }
            }
        },
        confirmButton = {
            TextButton(onClick = onDismiss) { Text("关闭") }
        },
    )
}

/** 地址栏允许 "ip:port"；端口独立字段为回退（局域网仅 IPv4，单冒号）。 */
private fun parseLanEndpoint(value: String, fallbackPort: Int): Pair<String, Int> {
    val trimmed = value.trim()
    if (trimmed.count { it == ':' } == 1) {
        val host = trimmed.substringBefore(':')
        val parsed = trimmed.substringAfter(':').toIntOrNull()
        if (host.isNotEmpty() && parsed != null && parsed in 1..65535) {
            return host to parsed
        }
    }
    return trimmed to fallbackPort
}

/** 三宫格快捷入口：彩色图标直达，无背景容器（§3.4 规则 2）。 */
@Composable
private fun QuickEntriesCard(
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
package com.simpletouch.app

import android.Manifest
import android.annotation.SuppressLint
import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.PowerManager
import android.provider.Settings
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Slider
import androidx.compose.material3.Switch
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
import androidx.compose.ui.unit.dp
import androidx.core.app.ActivityCompat
import com.simpletouch.feature.hotkeys.CustomHotkey
import com.simpletouch.feature.hotkeys.HotkeyButtonGrid
import com.simpletouch.feature.hotkeys.HotkeyEditorDialog
import com.simpletouch.feature.files.FileTransferScreen
import com.simpletouch.feature.keyboard.TextInjectScreen
import com.simpletouch.feature.touchpad.TouchpadScreen

class MainActivity : ComponentActivity() {

    private lateinit var session: SessionController
    private lateinit var settingsStore: SettingsStore

    private val permissionLauncher =
        registerForActivityResult(ActivityResultContracts.RequestPermission()) { granted ->
            if (granted) startListening() else session.onPermissionDenied()
        }

    // API 33+ 通知运行时权限：仅影响通知可见性，拒绝不阻塞监听流程（Pad 5 Pro = API 30 不需要）
    private val notificationPermissionLauncher =
        registerForActivityResult(ActivityResultContracts.RequestPermission()) { }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        // session/settings 由进程级 SimpleTouchApp 托管（IME 服务同进程共享）
        session = (application as SimpleTouchApp).session
        settingsStore = (application as SimpleTouchApp).settingsStore
        // 调试/自动化入口：-e auto_touchpad true → 连接建立后自动进入触摸板页；
        // -e auto_send <uri> → 连接+caps 就绪后自动发送该文件（绕过 SAF picker：
        // MIUI documentsui 不响应 adb 注入点按，实测 0.8.0 踩坑，同 auto_touchpad 先例）
        val autoTouchpad = intent?.getBooleanExtra("auto_touchpad", false) == true
        val autoSend = intent?.getStringExtra("auto_send")
        setContent {
            MaterialTheme {
                // 必须 remember：否则每次重组都会重置页面状态，点击导航永远失效
                var page by remember { mutableStateOf(if (autoTouchpad) "touchpad" else "connection") }
                // 自定义快捷键编辑弹窗状态（0.7.0）：target=null 表示新建
                var editorVisible by remember { mutableStateOf(false) }
                var editorTarget by remember { mutableStateOf<CustomHotkey?>(null) }
                val channel = session.channel.value
                when {
                    // 触摸板工作台：四区布局——状态角标 + 功能竖条(返回/文本/设置) + 触摸区 + 快捷键网格
                    page == "touchpad" && channel != null -> {
                        TouchpadScreen(
                            channel = channel,
                            config = settingsStore.config,
                            onExit = { page = "connection" },
                            statusText = session.status.value,
                            connected = true,
                            listening = session.listening.value,
                            rail = {
                                RailButton("返回", onClick = { page = "connection" })
                                RailButton("文本", onClick = { page = "text" })
                                RailButton("文件", onClick = { page = "files" })
                                RailButton("设置", onClick = { page = "settings" })
                            },
                            quickPanel = {
                                Column(
                                    modifier = Modifier
                                        .fillMaxSize()
                                        .verticalScroll(rememberScrollState()),
                                    verticalArrangement = Arrangement.spacedBy(10.dp),
                                ) {
                                    Text("快捷键", style = MaterialTheme.typography.titleMedium)
                                    HotkeyButtonGrid(
                                        channel = channel,
                                        caps = session.peerCaps.value,
                                        customHotkeys = settingsStore.customHotkeys,
                                        onAddCustom = {
                                            editorTarget = null
                                            editorVisible = true
                                        },
                                        onEditCustom = {
                                            editorTarget = it
                                            editorVisible = true
                                        },
                                    )
                                }
                            },
                        )
                        if (editorVisible) {
                            HotkeyEditorDialog(
                                initial = editorTarget,
                                onDismiss = { editorVisible = false },
                                onSave = { label, steps ->
                                    settingsStore.upsertCustomHotkey(
                                        CustomHotkey(
                                            id = editorTarget?.id ?: System.currentTimeMillis(),
                                            label = label,
                                            steps = steps,
                                        )
                                    )
                                    editorVisible = false
                                },
                                onDelete = editorTarget?.let { target ->
                                    {
                                        settingsStore.deleteCustomHotkey(target.id)
                                        editorVisible = false
                                    }
                                },
                            )
                        }
                    }
                    page == "text" && channel != null ->
                        TextInjectScreen(
                            channel = channel,
                            caps = session.peerCaps.value,
                            pcClipboard = session.latestPcClipboard.value,
                            onCopyPcToPhone = { copyToPhoneClipboard(it) },
                            onBack = { page = "connection" },
                        )
                    page == "files" && channel != null ->
                        FileTransferScreen(
                            caps = session.peerCaps.value,
                            transfer = session.fileTransfers.transfer.value,
                            history = session.fileTransfers.history,
                            onSendFile = { session.fileTransfers.sendFile(it) },
                            onCancelTransfer = { session.fileTransfers.cancelTransfer() },
                            onBack = { page = "connection" },
                        )
                    page == "settings" ->
                        SettingsScreen(
                            store = settingsStore,
                            onBack = { page = "connection" },
                        )
                    else -> ConnectionScreen(
                        session = session,
                        onStart = { maybeStart() },
                        onStop = {
                            session.stop()
                            ConnectionService.stop(this@MainActivity)
                        },
                        touchpadEnabled = channel != null,
                        textEnabled = channel != null,
                        filesEnabled = channel != null,
                        onOpenTouchpad = { page = "touchpad" },
                        onOpenText = { page = "text" },
                        onOpenFiles = { page = "files" },
                        onOpenSettings = { page = "settings" },
                    )
                }
                if (autoSend != null) {
                    val autoSent = remember { mutableStateOf(false) }
                    LaunchedEffect(channel, session.peerCaps.value.file) {
                        if (!autoSent.value && channel != null && session.peerCaps.value.file) {
                            autoSent.value = true
                            session.fileTransfers.sendFile(Uri.parse(autoSend))
                        }
                    }
                }
            }
        }
        maybeStart()
    }

    private fun copyToPhoneClipboard(text: String) {
        val cm = getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager
        cm.setPrimaryClip(ClipData.newPlainText("SimpleTouch", text))
    }

    private fun startListening() {
        session.start()
        // M4：前台服务保活——监听转入后台/息屏后仍持续（配合电池优化白名单）
        ConnectionService.start(this)
    }

    private fun maybeStart() {
        if (Build.VERSION.SDK_INT >= 33 &&
            ActivityCompat.checkSelfPermission(this, Manifest.permission.POST_NOTIFICATIONS) != PackageManager.PERMISSION_GRANTED
        ) {
            notificationPermissionLauncher.launch(Manifest.permission.POST_NOTIFICATIONS)
        }
        if (Build.VERSION.SDK_INT >= 31 &&
            ActivityCompat.checkSelfPermission(this, Manifest.permission.BLUETOOTH_CONNECT) != PackageManager.PERMISSION_GRANTED
        ) {
            permissionLauncher.launch(Manifest.permission.BLUETOOTH_CONNECT)
        } else {
            startListening()
        }
    }

    override fun onDestroy() {
        // session 托管在 Application，Activity 销毁不停止会话（IME/后台仍可用）
        super.onDestroy()
    }
}

@Composable
private fun ConnectionScreen(
    session: SessionController,
    onStart: () -> Unit,
    onStop: () -> Unit,
    touchpadEnabled: Boolean,
    textEnabled: Boolean,
    filesEnabled: Boolean,
    onOpenTouchpad: () -> Unit,
    onOpenText: () -> Unit,
    onOpenFiles: () -> Unit,
    onOpenSettings: () -> Unit,
) {
    val status = session.status
    val listening = session.listening
    val logs = session.logs

    Column(
        modifier = Modifier
            .fillMaxSize()
            .padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        Text("SimpleTouch", style = MaterialTheme.typography.headlineMedium)
        Text(status.value, style = MaterialTheme.typography.bodyMedium)

        // M4：启动/停止切换——监听常驻（断线自动等重连），用户可主动停止
        Button(
            onClick = { if (listening.value) onStop() else onStart() },
            modifier = Modifier.fillMaxWidth(),
        ) {
            Text(if (listening.value) "停止监听" else "启动监听")
        }

        BatteryOptimizationHint()

        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            Button(
                onClick = onOpenTouchpad,
                enabled = touchpadEnabled,
                modifier = Modifier.weight(1f),
            ) {
                Text(if (touchpadEnabled) "触摸板" else "触摸板（连接后可用）")
            }
            Button(
                onClick = onOpenText,
                enabled = textEnabled,
                modifier = Modifier.weight(1f),
            ) {
                Text(if (textEnabled) "文本" else "文本（连接后可用）")
            }
        }

        // 快捷键网格已并入触摸板工作台右半区（0.6.0），连接页不再单设入口
        Button(
            onClick = onOpenFiles,
            enabled = filesEnabled,
            modifier = Modifier.fillMaxWidth(),
        ) {
            Text(if (filesEnabled) "文件互传" else "文件互传（连接后可用）")
        }

        Button(
            onClick = onOpenSettings,
            modifier = Modifier.fillMaxWidth(),
        ) {
            Text("设置")
        }

        Text("日志", style = MaterialTheme.typography.titleSmall)
        LazyColumn(modifier = Modifier.weight(1f)) {
            items(logs.toList()) { line ->
                Text(line, style = MaterialTheme.typography.bodySmall)
            }
        }
    }
}

/**
 * 工作台左侧功能竖条按钮：44dp 小方块，汉字单字纵向堆叠（无 icons-extended 依赖）。
 */
@Composable
private fun RailButton(label: String, onClick: () -> Unit) {
    Button(
        onClick = onClick,
        modifier = Modifier.size(44.dp),
        contentPadding = PaddingValues(4.dp),
    ) {
        VerticalText(label)
    }
}

@Composable
private fun VerticalText(text: String) {
    Column(verticalArrangement = Arrangement.spacedBy(0.dp)) {
        text.forEach { ch ->
            Text(ch.toString(), style = MaterialTheme.typography.labelMedium)
        }
    }
}

/**
 * M4 后台保活引导：未加白名单时显示——电池优化白名单一键申请 + MIUI 手动权限提示。
 * 息屏/后台被杀是 M0 已知断连主因（执行文档 §10 风险表「后台被杀」行）。
 */
@Composable
private fun BatteryOptimizationHint() {
    val context = LocalContext.current
    val powerManager = remember { context.getSystemService(Context.POWER_SERVICE) as PowerManager }
    var whitelisted = remember { powerManager.isIgnoringBatteryOptimizations(context.packageName) }
    if (whitelisted) return
    Column(modifier = Modifier.fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(4.dp)) {
        Text("后台保活提示", style = MaterialTheme.typography.titleSmall)
        Text(
            "为避免息屏/后台断连：① 点下方按钮加入电池优化白名单；" +
                "② MIUI 设备请在「系统设置→应用管理→SimpleTouch」中开启「自启动」「后台弹出界面」",
            style = MaterialTheme.typography.bodySmall,
        )
        Button(onClick = {
            @SuppressLint("BatteryLife")
            val intent = Intent(
                Settings.ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS,
                Uri.parse("package:${context.packageName}"),
            )
            context.startActivity(intent)
            whitelisted = true // 乐观置已处理；用户若拒绝，下次冷启动会再次提示
        }) {
            Text("加入电池优化白名单")
        }
    }
}

/** M2 设置页：灵敏度 / 滚动方向 / 滚动阈值，改动即时生效并由 SettingsStore 落盘 JSON。 */
@Composable
private fun SettingsScreen(store: SettingsStore, onBack: () -> Unit) {    val config = store.config

    Column(
        modifier = Modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(16.dp),
        verticalArrangement = Arrangement.spacedBy(16.dp),
    ) {
        Text("设置", style = MaterialTheme.typography.titleMedium)

        Text("指针灵敏度  %.1f×".format(config.sensitivity), style = MaterialTheme.typography.bodyMedium)
        Slider(
            value = config.sensitivity,
            onValueChange = { store.update(sensitivity = (it * 10).toInt() / 10f) },
            valueRange = 0.5f..3f,
            steps = 24, // 0.1 步进
        )
        Text("提示：Windows 指针加速会再叠加（综合 ≈2.2×），感觉过快就把滑杆调低", style = MaterialTheme.typography.bodySmall)

        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Column {
                Text("自然滚动", style = MaterialTheme.typography.bodyMedium)
                Text(
                    if (config.naturalScroll) "开：内容随手指示方向" else "关：传统滚轮方向",
                    style = MaterialTheme.typography.bodySmall,
                )
            }
            Switch(
                checked = config.naturalScroll,
                onCheckedChange = { store.update(naturalScroll = it) },
            )
        }

        Text("滚动阈值  %.0f px/格".format(config.scrollThreshold), style = MaterialTheme.typography.bodyMedium)
        Slider(
            value = config.scrollThreshold,
            onValueChange = { store.update(scrollThreshold = ((it / 4).toInt() * 4f)) },
            valueRange = 8f..64f,
            steps = 13, // 4 px 步进
        )

        Button(onClick = onBack, modifier = Modifier.fillMaxWidth()) {
            Text("返回")
        }
    }
}

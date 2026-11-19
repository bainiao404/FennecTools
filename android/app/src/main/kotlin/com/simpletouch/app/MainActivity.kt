package com.simpletouch.app

import android.Manifest
import android.annotation.SuppressLint
import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.content.Intent
import android.content.pm.ActivityInfo
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.PowerManager
import android.provider.Settings
import androidx.activity.ComponentActivity
import androidx.activity.compose.BackHandler
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.DrawerValue
import androidx.compose.material3.FilterChip
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalDrawerSheet
import androidx.compose.material3.ModalNavigationDrawer
import androidx.compose.material3.NavigationDrawerItem
import androidx.compose.material3.LocalContentColor
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Slider
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.rememberDrawerState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import androidx.core.app.ActivityCompat
import com.simpletouch.feature.hotkeys.HotkeyEditorDialog
import com.simpletouch.feature.files.FileTransferScreen
import com.simpletouch.feature.keyboard.TextInjectScreen
import com.simpletouch.feature.touchpad.TouchpadGestureArea
import com.simpletouch.feature.workspace.CONFIG_DIALOG_MAX_HEIGHT
import com.simpletouch.feature.workspace.DefaultSchemes
import com.simpletouch.feature.workspace.LayoutScheme
import com.simpletouch.feature.workspace.SchemeOrientation
import com.simpletouch.feature.workspace.WorkspaceScreen
import com.simpletouch.protocol.CustomHotkey
import kotlin.math.roundToInt
import kotlinx.coroutines.launch

class MainActivity : ComponentActivity() {

    private lateinit var session: SessionController
    private lateinit var settingsStore: SettingsStore
    private lateinit var soundPlayer: SoundEffectPlayer
    private lateinit var iconStore: IconStore
    private lateinit var vibrationPlayer: VibrationPlayer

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
        soundPlayer = (application as SimpleTouchApp).soundPlayer
        iconStore = (application as SimpleTouchApp).iconStore
        vibrationPlayer = (application as SimpleTouchApp).vibrationPlayer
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
                // 0.10.0 方案管理弹层 + 编辑态返回确认
                var schemeSheetVisible by remember { mutableStateOf(false) }
                var showExitEditConfirm by remember { mutableStateOf(false) }
                val channel = session.channel.value

                // 音效音量同步（0.15.3）：设置页改 store → player 播放路径生效（触发与试听同源）
                LaunchedEffect(settingsStore.soundVolume) {
                    soundPlayer.updateVolume(settingsStore.soundVolume)
                }

                // 震动强度同步（0.17.0）：设置页改 store → player 播放路径生效（触发与试震同源）
                LaunchedEffect(settingsStore.vibrationIntensity) {
                    vibrationPlayer.updateIntensity(settingsStore.vibrationIntensity)
                }

                // 0.9.0 全局抽屉导航：需连接的子页在通道断开时，抽屉选中态回落到连接页
                val effectivePage =
                    if ((page == "touchpad" || page == "text" || page == "files") && channel == null) "connection" else page
                // 0.10.0 方案绑定朝向：触摸板页锁定到激活方案朝向，离页恢复自由旋转
                // （依赖 manifest configChanges，旋转不重建 Activity、组合状态存活）
                LaunchedEffect(effectivePage, settingsStore.activeScheme.orientation) {
                    requestedOrientation = when {
                        effectivePage != "touchpad" -> ActivityInfo.SCREEN_ORIENTATION_FULL_SENSOR
                        settingsStore.activeScheme.orientation == SchemeOrientation.LANDSCAPE ->
                            ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE
                        else -> ActivityInfo.SCREEN_ORIENTATION_SENSOR_PORTRAIT
                    }
                }
                // 子页系统返回 → 回连接页；抽屉打开时 M3 抽屉自带的返回处理优先（先关抽屉再导航）；
                // 编辑态返回 → 先确认保存/放弃草稿（0.10.0）
                BackHandler(enabled = page != "connection") {
                    if (settingsStore.draftScheme != null) showExitEditConfirm = true else page = "connection"
                }
                val drawerState = rememberDrawerState(DrawerValue.Closed)
                val scope = rememberCoroutineScope()

                ModalNavigationDrawer(
                    drawerState = drawerState,
                    // ★触摸板工作台页禁用左缘滑出：抽屉手势会劫持触摸板左边缘的单指移动（0.9.0 关键决策）
                    gesturesEnabled = !(page == "touchpad" && channel != null),
                    drawerContent = {
                        AppDrawerContent(
                            selectedPage = effectivePage,
                            channelReady = channel != null,
                            onSelect = { target ->
                                page = target
                                scope.launch { drawerState.close() }
                            },
                        )
                    },
                ) {
                    Column(modifier = Modifier.fillMaxSize()) {
                        // 0.10.2 触摸板页顶栏右侧（原方案行退役上移）：方案切换 chip + 编辑布局入口；编辑态=提示文本
                        val scheme = settingsStore.activeScheme
                        val editing = settingsStore.draftScheme != null
                        AppTopBar(
                            title = pageTitle(effectivePage),
                            onOpenDrawer = { scope.launch { drawerState.open() } },
                            statusText = session.status.value,
                            connected = channel != null,
                            listening = session.listening.value,
                            actions = {
                                if (effectivePage == "touchpad" && channel != null) {
                                    if (editing) {
                                        Text(
                                            "正在编辑「${scheme.name}」",
                                            style = MaterialTheme.typography.bodyMedium,
                                            modifier = Modifier.padding(end = 4.dp),
                                        )
                                    } else {
                                        TextButton(onClick = { schemeSheetVisible = true }) {
                                            Text(
                                                "${scheme.name} · ${
                                                    if (scheme.orientation == SchemeOrientation.LANDSCAPE) "横屏" else "竖屏"
                                                } ▾"
                                            )
                                        }
                                        TextButton(onClick = { settingsStore.startEdit() }) { Text("编辑布局") }
                                    }
                                }
                            },
                        )
                        Box(modifier = Modifier.weight(1f)) {
                            when {
                                // 自定义工作台（0.10.0）：画布满高（0.10.2 方案行退役，入口上移顶栏）
                                page == "touchpad" && channel != null -> {
                                    WorkspaceScreen(
                                        channel = channel,
                                        caps = session.peerCaps.value,
                                        scheme = scheme,
                                        editing = editing,
                                        customHotkeys = settingsStore.customHotkeys,
                                        touchpad = { mod ->
                                            TouchpadGestureArea(
                                                channel = channel,
                                                config = settingsStore.config,
                                                enabled = !editing,
                                                modifier = mod,
                                            )
                                        },
                                        onDraftChange = { settingsStore.updateDraft(it) },
                                        onSave = { settingsStore.saveDraft() },
                                        onCancel = { settingsStore.discardDraft() },
                                        onSaveAsNew = { settingsStore.saveDraftAsNew(it) },
                                        onEditCustom = {
                                            editorTarget = it
                                            editorVisible = true
                                        },
                                        onCreateCustom = {
                                            editorTarget = null
                                            editorVisible = true
                                        },
                                        // 触发反馈（0.18.0 统一回调）：音效/震动两通道独立分发——
                                        // 总开关只管触发路径（soundEnabled/vibrationEnabled），
                                        // 弹层试听/试震不受限；播放器静默兜底（标识无效/无硬件）
                                        onTriggerFeedback = { feedback ->
                                            feedback.sound?.takeIf { settingsStore.soundEnabled }?.let {
                                                soundPlayer.play(it, feedback.soundGain)
                                            }
                                            feedback.vibration?.takeIf { settingsStore.vibrationEnabled }?.let {
                                                vibrationPlayer.play(it, feedback.vibeGain)
                                            }
                                        },
                                        // 音效弹层（0.15.0）：播放/试听/导入/删除全走 app 层 SoundEffectPlayer
                                        sounds = soundPlayer.sounds,
                                        globalSoundVolume = settingsStore.soundVolume,
                                        onPreviewSound = { sound, volume -> soundPlayer.play(sound, volume) },
                                        onDeleteSound = { soundId -> soundPlayer.deleteSound(soundId) },
                                        onImportSound = { uri -> soundPlayer.importSound(uri) },
                                        // 自定义图标（0.16.0）：列表/位图解析/导入/删除全走 app 层 IconStore
                                        //（内置目录在 workspace BuiltinIcons，IconStore 拼全量列表）
                                        icons = iconStore.icons,
                                        resolveCustomIcon = { iconId -> iconStore.resolveIcon(iconId) },
                                        onDeleteIcon = { iconId -> iconStore.deleteIcon(iconId) },
                                        onImportIcon = { uri -> iconStore.importIcon(uri) },
                                        // 震动弹层（0.17.0）：播放/试震/编辑器保存/删除全走 app 层 VibrationPlayer
                                        patterns = vibrationPlayer.patterns,
                                        globalVibeIntensity = settingsStore.vibrationIntensity,
                                        onPreviewVibration = { vibe, intensity -> vibrationPlayer.play(vibe, intensity) },
                                        onPreviewVibeDraft = { segs, intensity -> vibrationPlayer.playSegments(segs, intensity) },
                                        onDeleteVibe = { vibeId -> vibrationPlayer.deleteCustomPattern(vibeId) },
                                        // 同步 IO（写 vibes/*.json），VibePickSheet 内部切 IO 线程调用
                                        onSaveVibe = { name, segs -> vibrationPlayer.saveCustomPattern(name, segs) },
                                        supportsAmplitudeControl = vibrationPlayer.supportsAmplitudeControl,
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
                                    if (schemeSheetVisible) {
                                        SchemeManagementSheet(
                                            schemes = settingsStore.schemes,
                                            activeId = settingsStore.activeSchemeId,
                                            editing = editing,
                                            onSelect = {
                                                settingsStore.selectScheme(it)
                                                schemeSheetVisible = false
                                            },
                                            onRename = { id, name -> settingsStore.renameScheme(id, name) },
                                            onDelete = { settingsStore.deleteScheme(it) },
                                            onAdd = { name, orientation, copyCurrent ->
                                                val base = if (copyCurrent) {
                                                    settingsStore.activeScheme.copy(name = name, orientation = orientation)
                                                } else {
                                                    DefaultSchemes.blankTemplate(id = 0L, name = name, orientation = orientation)
                                                }
                                                settingsStore.addScheme(base)
                                            },
                                            onDismiss = { schemeSheetVisible = false },
                                        )
                                    }
                                }
                                page == "text" && channel != null ->
                                    TextInjectScreen(
                                        channel = channel,
                                        caps = session.peerCaps.value,
                                        pcClipboard = session.latestPcClipboard.value,
                                        onCopyPcToPhone = { copyToPhoneClipboard(it) },
                                    )
                                page == "files" && channel != null ->
                                    FileTransferScreen(
                                        caps = session.peerCaps.value,
                                        transfer = session.fileTransfers.transfer.value,
                                        history = session.fileTransfers.history,
                                        onSendFile = { session.fileTransfers.sendFile(it) },
                                        onCancelTransfer = { session.fileTransfers.cancelTransfer() },
                                    )
                                page == "settings" ->
                                    SettingsScreen(store = settingsStore)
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
                            // 0.10.0 编辑态系统返回：保存/放弃草稿确认（点弹窗外=继续编辑）
                            if (showExitEditConfirm) {
                                AlertDialog(
                                    onDismissRequest = { showExitEditConfirm = false },
                                    title = { Text("退出编辑") },
                                    text = { Text("布局草稿尚未保存") },
                                    confirmButton = {
                                        TextButton(onClick = {
                                            settingsStore.saveDraft()
                                            showExitEditConfirm = false
                                        }) { Text("保存") }
                                    },
                                    dismissButton = {
                                        TextButton(onClick = {
                                            settingsStore.discardDraft()
                                            showExitEditConfirm = false
                                        }) { Text("放弃更改") }
                                    },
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
 * 0.9.0 全局顶栏：≡ 呼出抽屉 + 页面标题 + 连接状态角标（自触摸板工作台上移，状态显示单一来源）。
 * 0.10.2 重排：状态角标紧随页面标题（不再独占行尾）；新增 [actions] 槽位承载页面级行尾操作
 * （触摸板页=方案切换 chip + 编辑布局入口，编辑态=提示文本）。
 * 全工程无 Scaffold 惯例下手写 Row；≡ 用 Unicode 字符避免引入 icons 依赖。
 */
@Composable
private fun AppTopBar(
    title: String,
    onOpenDrawer: () -> Unit,
    statusText: String,
    connected: Boolean,
    listening: Boolean,
    actions: @Composable RowScope.() -> Unit = {},
) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .padding(horizontal = 8.dp, vertical = 4.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(4.dp),
    ) {
        Box(
            modifier = Modifier
                .size(48.dp)
                .clip(CircleShape)
                .clickable(onClick = onOpenDrawer),
            contentAlignment = Alignment.Center,
        ) {
            Text("≡", style = MaterialTheme.typography.titleLarge)
        }
        Text(title, style = MaterialTheme.typography.titleMedium)
        StatusBadge(statusText, connected, listening)
        Spacer(modifier = Modifier.weight(1f))
        actions()
    }
}

/**
 * 0.9.0 全局抽屉菜单：纯文字 NavigationDrawerItem（零图标依赖，沿用项目惯例）。
 * [channelReady] 门控触摸板/文本/文件互传三项（未连接灰显）；点击回调导航并关闭抽屉。
 */
@Composable
private fun AppDrawerContent(selectedPage: String, channelReady: Boolean, onSelect: (String) -> Unit) {
    val context = LocalContext.current
    val versionName = remember {
        runCatching { context.packageManager.getPackageInfo(context.packageName, 0).versionName }.getOrNull() ?: ""
    }
    ModalDrawerSheet {
        Column(
            modifier = Modifier
                .fillMaxSize()
                .padding(horizontal = 12.dp),
            verticalArrangement = Arrangement.spacedBy(4.dp),
        ) {
            Text(
                "SimpleTouch",
                style = MaterialTheme.typography.headlineSmall,
                modifier = Modifier.padding(start = 12.dp, top = 16.dp, bottom = 8.dp),
            )
            AppDrawerItem("连接", "connection", selectedPage, onSelect, enabled = true)
            AppDrawerItem("触摸板", "touchpad", selectedPage, onSelect, enabled = channelReady)
            AppDrawerItem("文本", "text", selectedPage, onSelect, enabled = channelReady)
            AppDrawerItem("文件互传", "files", selectedPage, onSelect, enabled = channelReady)
            AppDrawerItem("设置", "settings", selectedPage, onSelect, enabled = true)
            Spacer(modifier = Modifier.weight(1f))
            Text(
                "v$versionName",
                style = MaterialTheme.typography.labelSmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
                modifier = Modifier.padding(start = 12.dp, bottom = 12.dp),
            )
        }
    }
}

@Composable
private fun AppDrawerItem(
    label: String,
    target: String,
    selectedPage: String,
    onSelect: (String) -> Unit,
    enabled: Boolean = true,
) {
    // material3 1.3.1 无 enabled 参数：未连接项手动降饱和 + 点击无操作 + 尾部提示角标
    val dimColor = MaterialTheme.colorScheme.onSurfaceVariant.copy(alpha = 0.38f)
    NavigationDrawerItem(
        label = { Text(label, color = if (enabled) LocalContentColor.current else dimColor) },
        selected = selectedPage == target,
        onClick = { if (enabled) onSelect(target) },
        badge = if (!enabled) {
            { Text("连接后可用", style = MaterialTheme.typography.labelSmall, color = dimColor) }
        } else null,
    )
}

/** 页面路由 → 顶栏标题（与抽屉菜单文案一致）。 */
private fun pageTitle(page: String): String = when (page) {
    "touchpad" -> "触摸板"
    "text" -> "文本"
    "files" -> "文件互传"
    "settings" -> "设置"
    else -> "连接"
}

/** 连接状态角标：pill 形 Surface + 语义色圆点 + 状态文本；statusText 为空时不渲染。（0.9.0 自触摸板工作台上移） */
@Composable
private fun StatusBadge(statusText: String, connected: Boolean, listening: Boolean) {
    if (statusText.isEmpty()) return
    Surface(
        shape = RoundedCornerShape(50),
        color = MaterialTheme.colorScheme.surfaceVariant,
        tonalElevation = 2.dp,
    ) {
        Row(
            modifier = Modifier.padding(horizontal = 10.dp, vertical = 5.dp),
            horizontalArrangement = Arrangement.spacedBy(6.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Box(
                modifier = Modifier
                    .size(8.dp)
                    .clip(CircleShape)
                    .background(
                        when {
                            connected -> Color(0xFF4CAF50)   // 绿=已连接
                            listening -> Color(0xFFFFB300)   // 琥珀=监听中/断线待重连
                            else -> Color(0xFF9E9E9E)        // 灰=未启动/已停止
                        }
                    ),
            )
            Text(statusText, style = MaterialTheme.typography.bodySmall)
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

/**
 * 0.10.0 方案管理弹层（居中 Dialog 呈现）：切换（点行）/重命名/删除/新建。
 * 「默认」(id=1) 不可删（SettingsStore.deleteScheme 兜底），编辑态禁止切换（守卫同 store）。
 */
@Composable
private fun SchemeManagementSheet(
    schemes: List<LayoutScheme>,
    activeId: Long,
    editing: Boolean,
    onSelect: (Long) -> Unit,
    onRename: (Long, String) -> Unit,
    onDelete: (Long) -> Unit,
    onAdd: (name: String, orientation: SchemeOrientation, copyCurrent: Boolean) -> Boolean,
    onDismiss: () -> Unit,
) {
    var showNewDialog by remember { mutableStateOf(false) }
    var renameTarget by remember { mutableStateOf<LayoutScheme?>(null) }
    Dialog(onDismissRequest = onDismiss) {
        Surface(shape = RoundedCornerShape(16.dp), color = MaterialTheme.colorScheme.surface) {
            Column(
                modifier = Modifier.fillMaxWidth()
                    .heightIn(max = CONFIG_DIALOG_MAX_HEIGHT)
                    .verticalScroll(rememberScrollState())
                    .padding(horizontal = 16.dp, vertical = 8.dp),
                verticalArrangement = Arrangement.spacedBy(2.dp),
            ) {
                Text("布局方案", style = MaterialTheme.typography.titleMedium)
                Text(
                    "每个方案绑定横屏/竖屏场景，切换时自动旋转",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
                schemes.forEach { s ->
                    val active = s.id == activeId
                    Row(
                        modifier = Modifier.fillMaxWidth(),
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        Row(
                            modifier = Modifier
                                .weight(1f)
                                .clip(RoundedCornerShape(8.dp))
                                .clickable(enabled = !editing) { onSelect(s.id) }
                                .padding(horizontal = 8.dp, vertical = 6.dp),
                            verticalAlignment = Alignment.CenterVertically,
                        ) {
                            Text(
                                s.name,
                                style = MaterialTheme.typography.bodyLarge,
                                color = if (active) MaterialTheme.colorScheme.primary else LocalContentColor.current,
                            )
                            Spacer(modifier = Modifier.size(8.dp))
                            Text(
                                if (s.orientation == SchemeOrientation.LANDSCAPE) "横屏" else "竖屏",
                                style = MaterialTheme.typography.labelSmall,
                                color = MaterialTheme.colorScheme.onSurfaceVariant,
                            )
                            if (active) {
                                Spacer(modifier = Modifier.size(8.dp))
                                Text(
                                    "当前",
                                    style = MaterialTheme.typography.labelSmall,
                                    color = MaterialTheme.colorScheme.primary,
                                )
                            }
                        }
                        TextButton(enabled = !editing, onClick = { renameTarget = s }) { Text("重命名") }
                        TextButton(
                            enabled = !editing && s.id != DefaultSchemes.DEFAULT_SCHEME_ID && schemes.size > 1,
                            onClick = { onDelete(s.id) },
                        ) { Text("删除") }
                    }
                }
                if (editing) {
                    Text(
                        "编辑态不可切换方案——保存或取消后可切换",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                }
                Button(onClick = { showNewDialog = true }, modifier = Modifier.fillMaxWidth().padding(top = 8.dp)) {
                    Text("＋ 新建方案")
                }
            }
        }
    }
    if (showNewDialog) {
        NewSchemeDialog(
            currentOrientation = schemes.firstOrNull { it.id == activeId }?.orientation,
            onConfirm = { name, orientation, copyCurrent ->
                if (onAdd(name, orientation, copyCurrent)) showNewDialog = false
            },
            onDismiss = { showNewDialog = false },
        )
    }
    renameTarget?.let { target ->
        RenameSchemeDialog(
            initial = target.name,
            onConfirm = { name ->
                onRename(target.id, name)
                renameTarget = null
            },
            onDismiss = { renameTarget = null },
        )
    }
}

/** 新建方案：命名 + 朝向选择 + 起始内容（空白模板 / 复制当前方案——朝向不同时禁用复制）。 */
@Composable
private fun NewSchemeDialog(
    currentOrientation: SchemeOrientation?,
    onConfirm: (name: String, orientation: SchemeOrientation, copyCurrent: Boolean) -> Unit,
    onDismiss: () -> Unit,
) {
    var name by remember { mutableStateOf("") }
    var orientation by remember { mutableStateOf(currentOrientation ?: SchemeOrientation.LANDSCAPE) }
    var copyCurrent by remember { mutableStateOf(false) }
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("新建方案") },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                OutlinedTextField(
                    value = name,
                    onValueChange = { name = it.take(20) },
                    label = { Text("方案名") },
                    singleLine = true,
                )
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    FilterChip(
                        selected = orientation == SchemeOrientation.LANDSCAPE,
                        onClick = {
                            orientation = SchemeOrientation.LANDSCAPE
                            if (currentOrientation != SchemeOrientation.LANDSCAPE) copyCurrent = false
                        },
                        label = { Text("横屏") },
                    )
                    FilterChip(
                        selected = orientation == SchemeOrientation.PORTRAIT,
                        onClick = {
                            orientation = SchemeOrientation.PORTRAIT
                            if (currentOrientation != SchemeOrientation.PORTRAIT) copyCurrent = false
                        },
                        label = { Text("竖屏") },
                    )
                }
                FilterChip(
                    selected = copyCurrent,
                    enabled = currentOrientation != null && orientation == currentOrientation,
                    onClick = { copyCurrent = !copyCurrent },
                    label = { Text("复制当前方案布局") },
                )
                Text(
                    "空白模板：触摸板底部全宽、无按键",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
            }
        },
        confirmButton = {
            Button(enabled = name.isNotBlank(), onClick = { onConfirm(name.trim(), orientation, copyCurrent) }) {
                Text("创建")
            }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("取消") } },
    )
}

@Composable
private fun RenameSchemeDialog(initial: String, onConfirm: (String) -> Unit, onDismiss: () -> Unit) {
    var name by remember { mutableStateOf(initial) }
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("重命名方案") },
        text = {
            OutlinedTextField(
                value = name,
                onValueChange = { name = it.take(20) },
                label = { Text("方案名") },
                singleLine = true,
            )
        },
        confirmButton = {
            Button(enabled = name.isNotBlank(), onClick = { onConfirm(name.trim()) }) { Text("确定") }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("取消") } },
    )
}

/** M2 设置页：灵敏度 / 滚动方向 / 滚动阈值，改动即时生效并由 SettingsStore 落盘 JSON。 */
@Composable
private fun SettingsScreen(store: SettingsStore) {
    val config = store.config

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

        // 触发音效总开关（0.15.0）：只管快捷键触发路径，编辑器里试听/导入不受限
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Column {
                Text("触发音效", style = MaterialTheme.typography.bodyMedium)
                Text(
                    if (store.soundEnabled) "开：快捷键触发时播放所配音效" else "关：触发静默（弹层试听不受影响）",
                    style = MaterialTheme.typography.bodySmall,
                )
            }
            Switch(
                checked = store.soundEnabled,
                onCheckedChange = { store.updateSoundEnabled(it) },
            )
        }

        // 音效音量（0.15.3）：触发与试听统一增益，5% 步进（roundToInt 防浮点向下取整偏差）
        Text("音效音量  ${(store.soundVolume * 100).roundToInt()}%", style = MaterialTheme.typography.bodyMedium)
        Slider(
            value = store.soundVolume,
            onValueChange = { store.updateSoundVolume(((it * 20).roundToInt() / 20f)) },
            valueRange = 0f..1f,
            steps = 19, // 5% 步进
        )

        // 触发震动总开关（0.17.0）：只管快捷键触发路径，弹层试震/编辑器不受限
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Column {
                Text("触发震动", style = MaterialTheme.typography.bodyMedium)
                Text(
                    if (store.vibrationEnabled) "开：快捷键触发时本地震动" else "关：触发不震（弹层试震不受影响）",
                    style = MaterialTheme.typography.bodySmall,
                )
            }
            Switch(
                checked = store.vibrationEnabled,
                onCheckedChange = { store.updateVibrationEnabled(it) },
            )
        }

        // 震动强度（0.17.0）：振幅缩放增益，5% 步进；无振幅控制硬件被系统忽略
        Text("震动强度  ${(store.vibrationIntensity * 100).roundToInt()}%", style = MaterialTheme.typography.bodyMedium)
        Slider(
            value = store.vibrationIntensity,
            onValueChange = { store.updateVibrationIntensity(((it * 20).roundToInt() / 20f)) },
            valueRange = 0f..1f,
            steps = 19, // 5% 步进
        )
    }
}

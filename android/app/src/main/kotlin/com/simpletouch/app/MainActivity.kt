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
import android.widget.Toast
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
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import androidx.core.app.ActivityCompat
import com.simpletouch.feature.workspace.CustomKeyPort
import com.simpletouch.feature.workspace.HotkeyEditorDialog
import com.simpletouch.feature.workspace.IconPort
import com.simpletouch.feature.workspace.SchemeEditorPort
import com.simpletouch.feature.workspace.SoundPort
import com.simpletouch.feature.workspace.TaskbarItem
import com.simpletouch.feature.workspace.TaskbarPort
import com.simpletouch.feature.workspace.VibePort
import com.simpletouch.feature.workspace.VibeSegment
import com.simpletouch.feature.workspace.SchemeManagementSheet
import com.simpletouch.feature.files.FileTransferScreen
import com.simpletouch.feature.audio.AudioStreamScreen
import com.simpletouch.feature.clipboard.ClipboardScreen
import com.simpletouch.feature.keyboard.TextInjectScreen
import com.simpletouch.feature.touchpad.TouchpadGestureArea
import com.simpletouch.feature.workspace.DefaultSchemes
import com.simpletouch.feature.workspace.LayoutScheme
import com.simpletouch.feature.workspace.SchemeOrientation
import com.simpletouch.feature.workspace.WorkspaceScreen
import com.simpletouch.protocol.CustomHotkey
import com.simpletouch.protocol.InputEvent
import kotlin.math.roundToInt
import kotlinx.coroutines.launch

class MainActivity : ComponentActivity() {

    private lateinit var session: SessionController
    private lateinit var settingsStore: SettingsStore
    private lateinit var soundPlayer: SoundEffectPlayer
    private lateinit var iconStore: IconStore
    private lateinit var vibrationPlayer: VibrationPlayer
    private lateinit var taskbarIcons: TaskbarIconStore

    private val permissionLauncher =
        registerForActivityResult(ActivityResultContracts.RequestPermission()) { granted ->
            if (granted) startListening() else session.onPermissionDenied()
        }

    // API 33+ 通知运行时权限：仅影响通知可见性，拒绝不阻塞监听流程（Pad 5 Pro = API 30 不需要）
    private val notificationPermissionLauncher =
        registerForActivityResult(ActivityResultContracts.RequestPermission()) { }

    /**
     * 0.30.0 存图权限（仅 API 28 需要 WRITE_EXTERNAL_STORAGE；API 29+ 走 MediaStore 免权限）。
     * 授予后重放待保存条目；拒绝则提示。
     */
    private var pendingClipboardImage: com.simpletouch.feature.clipboard.ClipboardItem? = null
    private val storagePermissionLauncher =
        registerForActivityResult(ActivityResultContracts.RequestPermission()) { granted ->
            val item = pendingClipboardImage
            pendingClipboardImage = null
            if (item == null) return@registerForActivityResult
            if (granted) {
                session.clipboard.saveImageToGallery(item) { ok, detail -> toastOnMain(ok, detail) }
            } else {
                toastOnMain(false, "未授予存储权限，无法保存到相册")
            }
        }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        // session/settings 由进程级 SimpleTouchApp 托管（IME 服务同进程共享）
        session = (application as SimpleTouchApp).session
        settingsStore = (application as SimpleTouchApp).settingsStore
        soundPlayer = (application as SimpleTouchApp).soundPlayer
        iconStore = (application as SimpleTouchApp).iconStore
        vibrationPlayer = (application as SimpleTouchApp).vibrationPlayer
        taskbarIcons = (application as SimpleTouchApp).taskbarIcons
        // 调试/自动化入口：-e auto_touchpad true → 连接建立后自动进入触摸板页；
        // -e auto_send <uri> → 连接+caps 就绪后自动发送该文件（绕过 SAF picker：
        // MIUI documentsui 不响应 adb 注入点按，实测 0.8.0 踩坑，同 auto_touchpad 先例）
        val autoTouchpad = intent?.getBooleanExtra("auto_touchpad", false) == true
        val autoSend = intent?.getStringExtra("auto_send")
        // 0.26.0 音频自动化入口：-e auto_audio on|off → 连接建立后自动开/关音频镜像（同 auto_send 先例）
        val autoAudio = intent?.getStringExtra("auto_audio")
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
                // 0.30.0 说明：剪贴板页**不在**回落列表——历史是本地持久化数据，断线后仍应可查看/复制/存相册
                val effectivePage =
                    if ((page == "touchpad" || page == "text" || page == "files" || page == "audio") && channel == null) "connection" else page

                // 0.26.0 音频自动化入口执行体：轮询等链路建立（≤30s）后自动开/关
                if (autoAudio != null) {
                    LaunchedEffect(Unit) {
                        val on = autoAudio == "on"
                        var waited = 0
                        while (session.channel.value == null && waited < 30_000) {
                            kotlinx.coroutines.delay(500)
                            waited += 500
                        }
                        session.audio.request(on)
                    }
                }
                // 0.10.0 方案绑定朝向：触摸板页锁定到激活方案朝向，离页恢复自由旋转
                // （依赖 manifest configChanges，旋转不重建 Activity、组合状态存活）
                LaunchedEffect(effectivePage, settingsStore.schemeLibrary.activeScheme.orientation) {
                    requestedOrientation = when {
                        effectivePage != "touchpad" -> ActivityInfo.SCREEN_ORIENTATION_FULL_SENSOR
                        settingsStore.schemeLibrary.activeScheme.orientation == SchemeOrientation.LANDSCAPE ->
                            ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE
                        else -> ActivityInfo.SCREEN_ORIENTATION_SENSOR_PORTRAIT
                    }
                }
                // 子页系统返回 → 回连接页；抽屉打开时 M3 抽屉自带的返回处理优先（先关抽屉再导航）；
                // 编辑态返回 → 先确认保存/放弃草稿（0.10.0）
                BackHandler(enabled = page != "connection") {
                    if (settingsStore.schemeLibrary.draftScheme != null) showExitEditConfirm = true else page = "connection"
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
                        val scheme = settingsStore.schemeLibrary.activeScheme
                        val editing = settingsStore.schemeLibrary.draftScheme != null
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
                                        TextButton(onClick = { settingsStore.schemeLibrary.startEdit() }) { Text("编辑布局") }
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
                                        // 装配端口（0.18.0）：五域收拢为端口对象——草稿/自定义键/音效/图标/震动
                                        editor = object : SchemeEditorPort {
                                            override fun onDraftChange(scheme: LayoutScheme) = settingsStore.schemeLibrary.updateDraft(scheme)
                                            override fun save() = settingsStore.schemeLibrary.saveDraft()
                                            override fun cancel() = settingsStore.schemeLibrary.discardDraft()
                                            override fun saveAsNew(name: String) = settingsStore.schemeLibrary.saveDraftAsNew(name)
                                        },
                                        customKeys = object : CustomKeyPort {
                                            override fun edit(key: CustomHotkey) {
                                                editorTarget = key
                                                editorVisible = true
                                            }

                                            override fun create() {
                                                editorTarget = null
                                                editorVisible = true
                                            }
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
                                        // 音效端口（0.15.0 语义）：播放/试听/导入/删除全走 app 层 SoundEffectPlayer
                                        sound = object : SoundPort {
                                            override val items get() = soundPlayer.sounds
                                            override val globalGain get() = settingsStore.soundVolume
                                            override fun preview(id: String, gain: Float?) {
                                                soundPlayer.play(id, gain)
                                            }
                                            override fun delete(id: String) {
                                                soundPlayer.deleteSound(id)
                                            }

                                            override fun import(uri: Uri) = soundPlayer.importSound(uri)
                                        },
                                        // 图标端口（0.16.0）：列表/位图解析/导入/删除全走 app 层 IconStore
                                        //（内置目录在 workspace BuiltinIcons，IconStore 拼全量列表）
                                        icon = object : IconPort {
                                            override val items get() = iconStore.icons
                                            override fun resolve(id: String) = iconStore.resolveIcon(id)
                                            override fun delete(id: String) {
                                                iconStore.deleteIcon(id)
                                            }

                                            override fun import(uri: Uri) = iconStore.importIcon(uri)
                                        },
                                        // 震动端口（0.17.0）：播放/试震/编辑器保存/删除全走 app 层 VibrationPlayer
                                        vibe = object : VibePort {
                                            override val items get() = vibrationPlayer.patterns
                                            override val globalGain get() = settingsStore.vibrationIntensity
                                            override val supportsAmplitudeControl
                                                get() = vibrationPlayer.supportsAmplitudeControl
                                            override fun preview(id: String, gain: Float?) {
                                                vibrationPlayer.play(id, gain)
                                            }
                                            override fun previewDraft(segments: List<VibeSegment>, gain: Float) {
                                                vibrationPlayer.playSegments(segments, gain)
                                            }

                                            override fun delete(id: String) {
                                                vibrationPlayer.deleteCustomPattern(id)
                                            }

                                            // 同步 IO（写 vibes/*.json），VibePickSheet 内部切 IO 线程调用
                                            override fun saveCustom(name: String, segments: List<VibeSegment>) =
                                                vibrationPlayer.saveCustomPattern(name, segments)
                                        },
                                        // 任务栏端口（0.24.0）：快照转接 SessionController、动作走事件通道、
                                        // 图标走 TaskbarIconStore（miss 内部自动发 REQ 拉取）；revision 驱动重组
                                        taskbar = object : TaskbarPort {
                                            override val items
                                                get() = session.taskbarItems.value.map {
                                                    TaskbarItem(it.id, it.state, it.iconId, it.title)
                                                }
                                            override val supported
                                                get() = channel != null && session.peerCaps.value.taskbar

                                            override fun resolveIcon(iconId: String): ImageBitmap? {
                                                // 读 revision 订阅图标到货（resolveIcon 本身纯缓存查询）
                                                taskbarIcons.revision
                                                return taskbarIcons.resolveIcon(iconId)
                                            }

                                            override fun sendAction(id: Long, action: Int) {
                                                channel?.send(InputEvent.TaskbarAction(id, action))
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
                                    if (schemeSheetVisible) {
                                        SchemeManagementSheet(
                                            schemes = settingsStore.schemeLibrary.schemes,
                                            activeId = settingsStore.schemeLibrary.activeSchemeId,
                                            editing = editing,
                                            onSelect = {
                                                settingsStore.schemeLibrary.selectScheme(it)
                                                schemeSheetVisible = false
                                            },
                                            onRename = { id, name -> settingsStore.schemeLibrary.renameScheme(id, name) },
                                            onDelete = { settingsStore.schemeLibrary.deleteScheme(it) },
                                            onAdd = { name, orientation, copyCurrent ->
                                                val base = if (copyCurrent) {
                                                    settingsStore.schemeLibrary.activeScheme.copy(name = name, orientation = orientation)
                                                } else {
                                                    DefaultSchemes.blankTemplate(id = 0L, name = name, orientation = orientation)
                                                }
                                                settingsStore.schemeLibrary.addScheme(base)
                                            },
                                            onDismiss = { schemeSheetVisible = false },
                                        )
                                    }
                                }
                                page == "text" && channel != null ->
                                    TextInjectScreen(
                                        channel = channel,
                                        caps = session.peerCaps.value,
                                        pcClipboard = session.latestPcClipboard,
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
                                page == "audio" && channel != null ->
                                    AudioStreamScreen(
                                        caps = session.peerCaps.value,
                                        connected = true,
                                        ui = session.audio.ui.value,
                                        onToggle = { session.audio.request(it) },
                                    )
                                page == "clipboard" -> {
                                    // 0.30.0 剪贴板页：**不要求连接**——历史本地持久化，断线仍可查看/复制/存相册。
                                    // 对端能力取自 peerCaps（未连接时全 false → 页面显示降级说明）。
                                    val caps = session.peerCaps.value
                                    val controller = session.clipboard
                                    ClipboardScreen(
                                        ui = controller.uiState().copy(
                                            peerTextSupported = caps.clipboard,
                                            peerImageSupported = caps.clipboardImage,
                                        ),
                                        onCopyText = { controller.copyTextToClipboard(it) },
                                        onSaveImage = { item -> requestSaveClipboardImage(controller, item) },
                                        onDelete = { controller.delete(it.id) },
                                        onClearAll = { controller.clearAll() },
                                    )
                                }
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
                                            settingsStore.schemeLibrary.saveDraft()
                                            showExitEditConfirm = false
                                        }) { Text("保存") }
                                    },
                                    dismissButton = {
                                        TextButton(onClick = {
                                            settingsStore.schemeLibrary.discardDraft()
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

    /**
     * 0.30.0：点图片条目 → 保存到相册。
     * API 29+ 走 MediaStore（免权限直接存）；API 28 需 WRITE_EXTERNAL_STORAGE（运行时申请后重放）。
     */
    private fun requestSaveClipboardImage(
        controller: ClipboardController,
        item: com.simpletouch.feature.clipboard.ClipboardItem,
    ) {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q ||
            ActivityCompat.checkSelfPermission(this, Manifest.permission.WRITE_EXTERNAL_STORAGE) ==
            PackageManager.PERMISSION_GRANTED
        ) {
            controller.saveImageToGallery(item) { ok, detail -> toastOnMain(ok, detail) }
        } else {
            pendingClipboardImage = item
            storagePermissionLauncher.launch(Manifest.permission.WRITE_EXTERNAL_STORAGE)
        }
    }

    /** 主线程 Toast（保存图片结果反馈；异常吞掉不影响流程）。 */
    private fun toastOnMain(ok: Boolean, detail: String) {
        runOnUiThread {
            Toast.makeText(this, if (ok) detail else detail, Toast.LENGTH_SHORT).show()
        }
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
            AppDrawerItem("音频输出", "audio", selectedPage, onSelect, enabled = channelReady)
            // 0.30.0 剪贴板：历史本地持久化，断线也可查看 → 不受 channelReady 限制
            AppDrawerItem("剪贴板", "clipboard", selectedPage, onSelect, enabled = true)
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
    "audio" -> "音频输出"
    "clipboard" -> "剪贴板"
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

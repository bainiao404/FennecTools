package com.simpletouch.app

import android.Manifest
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.content.pm.ActivityInfo
import android.content.Intent
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Build
import android.util.LruCache
import android.widget.Toast
import android.os.Bundle
import android.graphics.drawable.ColorDrawable
import androidx.activity.ComponentActivity
import androidx.activity.compose.BackHandler
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.isSystemInDarkTheme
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
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.DrawerValue
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalDrawerSheet
import androidx.compose.material3.ModalNavigationDrawer
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.rememberDrawerState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.toArgb
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.core.app.ActivityCompat
import androidx.core.app.NotificationCompat
import androidx.core.app.NotificationManagerCompat
import androidx.core.content.FileProvider
import androidx.core.view.WindowCompat
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleEventObserver
import androidx.lifecycle.lifecycleScope
import com.simpletouch.designsystem.LocalCanvasColors
import com.simpletouch.designsystem.MiExt
import com.simpletouch.designsystem.MiIcon
import com.simpletouch.designsystem.MiIcons
import com.simpletouch.designsystem.MiTheme
import com.simpletouch.designsystem.MiTokens
import com.simpletouch.designsystem.isSystemDarkMode
import com.simpletouch.designsystem.resolveDark
import com.simpletouch.designsystem.components.MiBadge
import com.simpletouch.designsystem.components.MiBadgeTone
import com.simpletouch.designsystem.components.MiButton
import com.simpletouch.designsystem.components.MiButtonKind
import com.simpletouch.designsystem.components.MiChip
import com.simpletouch.designsystem.components.MiChipTone
import com.simpletouch.designsystem.components.MiTopBar
import com.simpletouch.feature.workspace.CustomKeyPort
import com.simpletouch.feature.workspace.ClipboardEntry
import com.simpletouch.feature.workspace.ClipboardEntryKind
import com.simpletouch.feature.workspace.ClipboardPasteInfo
import com.simpletouch.feature.workspace.ClipboardPort
import com.simpletouch.feature.workspace.FolderDownloadInfo
import com.simpletouch.feature.workspace.FolderListing
import com.simpletouch.feature.workspace.FolderPort
import com.simpletouch.feature.workspace.HotkeyEditorDialog
import com.simpletouch.feature.workspace.IconPort
import com.simpletouch.feature.workspace.SchemeEditorPort
import com.simpletouch.feature.workspace.SoundPort
import com.simpletouch.feature.workspace.TaskbarItem
import com.simpletouch.feature.workspace.TaskbarPort
import com.simpletouch.feature.workspace.TileBoardPort
import com.simpletouch.feature.workspace.TileLiveStateView
import com.simpletouch.feature.workspace.VibePort
import com.simpletouch.feature.workspace.VibeSegment
import com.simpletouch.feature.workspace.SchemeManagementSheet
import com.simpletouch.feature.files.FileTransferUi
import com.simpletouch.feature.audio.AudioStreamScreen
import com.simpletouch.feature.audio.MicPhase
import com.simpletouch.feature.clipboard.ClipboardItem
import com.simpletouch.feature.clipboard.ClipboardScreen
import com.simpletouch.feature.clipboard.ThumbnailLoader
import com.simpletouch.feature.keyboard.TextInjectScreen
import com.simpletouch.feature.messages.ConversationItem
import com.simpletouch.feature.messages.MessagesScreen
import com.simpletouch.feature.sync.SyncProfileItem
import com.simpletouch.feature.sync.SyncRootOption
import com.simpletouch.feature.sync.SyncScreen
import com.simpletouch.feature.sync.SyncUiState
import com.simpletouch.feature.messages.MessagesUiState
import com.simpletouch.feature.touchpad.TouchpadGestureArea
import com.simpletouch.feature.workspace.DefaultSchemes
import com.simpletouch.feature.workspace.LayoutScheme
import com.simpletouch.feature.workspace.SchemeOrientation
import com.simpletouch.feature.workspace.WorkspaceScreen
import com.simpletouch.protocol.CustomHotkey
import com.simpletouch.message.ChatMessage
import com.simpletouch.message.MessageKind
import com.simpletouch.protocol.InputEvent
import java.io.File
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

class MainActivity : ComponentActivity() {
    private companion object {
        const val CHAT_CHANNEL_ID = "chat_messages"
    }

    private lateinit var session: SessionController
    private lateinit var settingsStore: SettingsStore
    private lateinit var lan: LanController
    private lateinit var soundPlayer: SoundEffectPlayer
    private lateinit var iconStore: IconStore
    private lateinit var vibrationPlayer: VibrationPlayer
    private lateinit var taskbarIcons: TaskbarIconStore
    private lateinit var folderThumbs: FolderThumbStore
    private lateinit var tileIcons: TileIconStore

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

    // 0.33.0 麦克风权限（运行时 RECORD_AUDIO；拒绝不影响其余功能；永久拒绝引导去系统设置）
    private val micPermissionGranted = mutableStateOf(false)
    private val micPermissionBlocked = mutableStateOf(false)
    private var pendingMicStart = false
    private val micPermissionLauncher =
        registerForActivityResult(ActivityResultContracts.RequestPermission()) { granted ->
            val want = pendingMicStart
            pendingMicStart = false
            if (granted) {
                micPermissionGranted.value = true
                micPermissionBlocked.value = false
                if (want) startMic()
            } else {
                micPermissionGranted.value = false
                micPermissionBlocked.value =
                    !shouldShowRequestPermissionRationale(Manifest.permission.RECORD_AUDIO)
                toastOnMain(false, "未授予麦克风权限，无法使用手机麦克风")
            }
        }

    override fun onResume() {
        super.onResume()
        // 0.33.0：从系统设置授予麦克风权限后返回 App，立即刷新权限门控（否则权限卡/禁用按钮残留）
        val granted = ActivityCompat.checkSelfPermission(this, Manifest.permission.RECORD_AUDIO) ==
            PackageManager.PERMISSION_GRANTED
        micPermissionGranted.value = granted
        if (granted) micPermissionBlocked.value = false
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        // session/settings 由进程级 SimpleTouchApp 托管（IME 服务同进程共享）
        session = (application as SimpleTouchApp).session
        settingsStore = (application as SimpleTouchApp).settingsStore
        lan = (application as SimpleTouchApp).lan
        soundPlayer = (application as SimpleTouchApp).soundPlayer
        iconStore = (application as SimpleTouchApp).iconStore
        vibrationPlayer = (application as SimpleTouchApp).vibrationPlayer
        taskbarIcons = (application as SimpleTouchApp).taskbarIcons
        folderThumbs = (application as SimpleTouchApp).folderThumbs
        tileIcons = (application as SimpleTouchApp).tileIcons
        ensureChatNotificationChannel()
        // 调试/自动化入口：-e auto_touchpad true → 连接建立后自动进入触摸板页；
        // -e auto_send <uri> → 连接+caps 就绪后自动发送该文件（绕过 SAF picker：
        // MIUI documentsui 不响应 adb 注入点按，实测 0.8.0 踩坑，同 auto_touchpad 先例）
        val autoTouchpad = intent?.getBooleanExtra("auto_touchpad", false) == true
        val autoSend = intent?.getStringExtra("auto_send")
        // 0.26.0 音频自动化入口：-e auto_audio on|off → 连接建立后自动开/关音频镜像（同 auto_send 先例）
        val autoAudio = intent?.getStringExtra("auto_audio")
        // 0.33.0 麦克风自动化入口：-e auto_mic on + 可选 -e auto_mic_tone true →
        // 连接建立后自动开麦（需 adb 预先 pm grant RECORD_AUDIO），tone 用于 PC 侧录音闭环断言。
        // ⚠️ adb -e 传字符串（--ez 才是布尔）：两种形态都接受
        val autoMic = intent?.getStringExtra("auto_mic")
        val autoMicTone = intent?.getBooleanExtra("auto_mic_tone", false) == true ||
            intent?.getStringExtra("auto_mic_tone") == "true"
        micPermissionGranted.value =
            ActivityCompat.checkSelfPermission(this, Manifest.permission.RECORD_AUDIO) ==
                PackageManager.PERMISSION_GRANTED
        // 0.32.0 P6：首帧前预置系统栏与窗口底色，避免手动深色模式下闪浅色
        applyThemeSystemBars(
            dark = settingsStore.themeMode.resolveDark(resources.configuration.isSystemDarkMode()),
            workspace = false,
            drawerOpen = false,
        )
        setContent {
            // 0.32.0 P6：外观模式解析——手动 Light/Dark 优先，System 跟随系统深色
            val darkTheme = settingsStore.themeMode.resolveDark(isSystemInDarkTheme())
            // 0.32.0 UI 改版 P0/P6：MIUI 令牌主题（浅色 + 深色两套色板）
            // 0.34.0：MiTheme 内部同时提供画布色板（浅色外观=浅色画布），顶栏/根背景/组件同源
            MiTheme(darkTheme = darkTheme) {
                // 必须 remember：否则每次重组都会重置页面状态，点击导航永远失效
                var page by remember { mutableStateOf(if (autoTouchpad) "touchpad" else "connection") }
                // 自定义快捷键编辑弹窗状态（0.7.0）：target=null 表示新建
                var editorVisible by remember { mutableStateOf(false) }
                var editorTarget by remember { mutableStateOf<CustomHotkey?>(null) }
                // 0.10.0 方案管理弹层 + 编辑态返回确认
                var schemeSheetVisible by remember { mutableStateOf(false) }
                var showExitEditConfirm by remember { mutableStateOf(false) }
                val channel = session.channel.value

                // 0.40.0 消息中心：会话/消息快照（Room 查询走 IO；chatRevision 由 ChatController 主线程回调驱动）
                var chatRevision by remember { mutableIntStateOf(0) }
                var chatSelectedPeer by remember { mutableStateOf<String?>(null) }
                var chatSelectedName by remember { mutableStateOf("") }
                var chatConversations by remember { mutableStateOf<List<ConversationItem>>(emptyList()) }
                var chatMessages by remember { mutableStateOf<List<ChatMessage>>(emptyList()) }
                val chatViewState = rememberUpdatedState(page to chatSelectedPeer)
                // 0.40.0 未读：会话打开且前台可见时新消息即时标记已读；回前台也补一次。
                var chatResumeTick by remember { mutableIntStateOf(0) }
                DisposableEffect(lifecycle) {
                    val observer = LifecycleEventObserver { _, event ->
                        if (event == Lifecycle.Event.ON_RESUME) chatResumeTick++
                    }
                    lifecycle.addObserver(observer)
                    onDispose { lifecycle.removeObserver(observer) }
                }
                DisposableEffect(Unit) {
                    session.chat.onChanged = { chatRevision++ }
                    session.chat.onMessageReceived = { peer, name, _ ->
                        val (currentPage, selected) = chatViewState.value
                        val viewing = lifecycle.currentState.isAtLeast(Lifecycle.State.RESUMED) &&
                            currentPage == "messages" && selected == peer
                        if (!viewing) postChatNotification(name.ifBlank { "手机" })
                    }
                    onDispose {
                        session.chat.onChanged = null
                        session.chat.onMessageReceived = null
                    }
                }
                LaunchedEffect(page, chatRevision, chatSelectedPeer, chatResumeTick) {
                    if (page != "messages") return@LaunchedEffect
                    val loaded = withContext(Dispatchers.IO) {
                        val conversations = session.chat.conversations().map { conversation ->
                            val latest = session.chat.messages(conversation.peerKey, 0, 1).firstOrNull()
                            ConversationItem(
                                peerKey = conversation.peerKey,
                                peerName = conversation.peerName,
                                preview = when {
                                    latest == null -> "尚无消息"
                                    latest.kind == MessageKind.TEXT -> latest.text.replace(Regex("\\s+"), " ").trim().take(48)
                                    else -> "附件：" + (latest.attachment?.name ?: "")
                                },
                                lastMessageAtMs = conversation.lastMessageAtMs,
                                unreadCount = conversation.unreadCount,
                            )
                        }
                        val messages = chatSelectedPeer?.let { peer ->
                            session.chat.messages(peer, 0, 200).reversed()
                        } ?: emptyList()
                        conversations to messages
                    }
                    chatConversations = loaded.first
                    chatMessages = loaded.second
                    if (chatSelectedPeer != null &&
                        chatConversations.none { it.peerKey == chatSelectedPeer }
                    ) {
                        chatSelectedPeer = null
                        chatSelectedName = ""
                    } else {
                        val peer = chatSelectedPeer
                        val selectedConversation =
                            chatConversations.firstOrNull { it.peerKey == peer }
                        val unread = selectedConversation?.unreadCount ?: 0
                        if (page == "messages" && peer != null && unread > 0 &&
                            lifecycle.currentState.isAtLeast(Lifecycle.State.RESUMED)
                        ) {
                            if (selectedConversation != null) {
                                cancelChatNotification(selectedConversation.peerName)
                            }
                            withContext(Dispatchers.IO) { session.chat.markSeen(peer) }
                        }
                    }
                }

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
                    if ((page == "touchpad" || page == "text" || page == "audio") && channel == null) "connection" else page
                // 0.32.0 P5.5 深色沉浸画布（docs/workspace-canvas-visual-plan.md §5.1）：
                // 仅「触摸板页且已连接」时整屏切换 CanvasBg；断线时 effectivePage 已回落
                // connection → 自动恢复浅色主题
                val workspaceActive = effectivePage == "touchpad" && channel != null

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
                // 0.33.0 麦克风自动化入口执行体：等链路建立后自动开麦（权限需 adb 预先授予）
                if (autoMic != null) {
                    LaunchedEffect(Unit) {
                        var waited = 0
                        while (session.channel.value == null && waited < 30_000) {
                            kotlinx.coroutines.delay(500)
                            waited += 500
                        }
                        if (autoMic == "on") {
                            // 等对端 HELLO/caps 与 PC 事件循环就绪（MIC_REQ 落在握手中会被丢弃——E2E 实测）
                            var capWait = 0
                            while (!session.peerCaps.value.mic && capWait < 5_000) {
                                kotlinx.coroutines.delay(100)
                                capWait += 100
                            }
                            if (capWait >= 5_000) {
                                toastOnMain(false, "auto_mic：PC 未声明 caps.mic")
                            } else if (!micPermissionGranted.value) {
                                toastOnMain(false, "auto_mic：未授予 RECORD_AUDIO（adb pm grant 后重试）")
                            } else {
                                kotlinx.coroutines.delay(500) // PC 握手后事件循环启动余量
                                android.util.Log.i("SimpleTouchMic", "auto_mic request(true)")
                                session.mic.request(true)
                                ConnectionService.setMicActive(this@MainActivity, true)
                            }
                        } else {
                            session.mic.request(false)
                            ConnectionService.setMicActive(this@MainActivity, false)
                        }
                    }
                }
                // E2E 自动化：auto_mic_tone=true 时在麦克风真正 ACTIVE 后播放 3s 1kHz（仅测试路径）
                var autoMicTonePlayed by remember { mutableStateOf(false) }
                LaunchedEffect(autoMicTone, session.mic.ui.value.phase) {
                    if (autoMicTone && !autoMicTonePlayed && session.mic.ui.value.phase == MicPhase.ACTIVE) {
                        autoMicTonePlayed = true
                        MicTonePlayer.playAsync()
                    }
                }
                // 断线时移除前台服务的 microphone 类型（会话断开 = 采集已停；服务仍在监听）
                LaunchedEffect(channel) {
                    if (channel == null && session.listening.value) {
                        ConnectionService.setMicActive(this@MainActivity, false)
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
                // 0.32.0 P5.5/P6：系统栏由「主题 + 工作台沉浸 + 抽屉」三态统一驱动：
                // 浅色=白底深图标 / 深色=深底浅图标 / 画布沉浸=CanvasBg 浅图标 /
                // 画布上开抽屉=抽屉面板色（浅色白底深图标，深色深底浅图标）
                val drawerOpen = drawerState.isOpen
                LaunchedEffect(workspaceActive, drawerOpen, darkTheme) {
                    applyThemeSystemBars(darkTheme, workspaceActive, drawerOpen)
                }

                Box(
                    modifier = Modifier
                        .fillMaxSize()
                        .background(
                            if (workspaceActive) LocalCanvasColors.current.bg
                            else MaterialTheme.colorScheme.background
                        ),
                ) {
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
                        // 0.32.0 P1：手写顶栏退役，换设计系统 MiTopBar（40dp 圆形 ≡ + 角标紧随标题 + actions 槽）
                        MiTopBar(
                            title = pageTitle(effectivePage),
                            onOpenDrawer = { scope.launch { drawerState.open() } },
                            // 0.32.0 P5.5：工作台沉浸态=无底/无分隔线的透明顶栏（白 86% 前景）
                            transparent = workspaceActive,
                            badge = {
                                val statusText = session.status.value
                                if (statusText.isNotEmpty()) {
                                    MiBadge(
                                        text = statusText,
                                        tone = when {
                                            channel != null -> MiBadgeTone.Ok
                                            session.listening.value -> MiBadgeTone.Warn
                                            else -> MiBadgeTone.Off
                                        },
                                    )
                                }
                            },
                            actions = {
                                if (effectivePage == "touchpad" && channel != null) {
                                    if (editing) {
                                        Text(
                                            "正在编辑「${scheme.name}」",
                                            style = MaterialTheme.typography.bodyMedium.copy(
                                                fontSize = 13.sp,
                                                fontWeight = FontWeight.SemiBold,
                                            ),
                                            // 参考稿 .editing-hint：画布上用强调色
                                            color = MiTokens.Accent,
                                            modifier = Modifier.padding(end = 4.dp),
                                        )
                                    } else {
                                        MiChip(
                                            text = "${scheme.name} · ${
                                                if (scheme.orientation == SchemeOrientation.LANDSCAPE) "横屏" else "竖屏"
                                            }",
                                            selected = false,
                                            onClick = { schemeSheetVisible = true },
                                            // 0.32.0 P5.5：画布上的玻璃 chip（0.34.0 浅色画布改用 Light tone）
                                            tone = if (LocalCanvasColors.current.dark) MiChipTone.Dark else MiChipTone.Light,
                                            trailing = {
                                                MiIcon(
                                                    icon = MiIcons.ChevronDown,
                                                    contentDescription = null,
                                                    modifier = Modifier.size(14.dp),
                                                    tint = LocalCanvasColors.current.textDim,
                                                )
                                            },
                                        )
                                        MiButton(
                                            text = "编辑布局",
                                            onClick = { settingsStore.schemeLibrary.startEdit() },
                                            // D2 已确认：参考稿 .edit-btn 实心蓝（画布上更醒目）；
                                            // P5.6 对齐参考稿：edit 图标 + 紧凑规格（13sp）
                                            iconRes = MiIcons.Edit,
                                            kind = MiButtonKind.Primary,
                                            compact = true,
                                        )
                                    }
                                }
                            },
                        )
                        // 0.32.0 P1：页面底统一 MIUI 背景（顶层着色，各页只负责自身内容排布）
                        Box(
                            modifier = Modifier
                                .weight(1f)
                                .fillMaxWidth()
                                // 工作台沉浸态：内容区透明，露出根 Box 的 CanvasBg；
                                // 其他页面保持 MIUI 浅色底（0.32.0 P5.5）
                                .background(
                                    if (workspaceActive) Color.Transparent
                                    else MaterialTheme.colorScheme.background
                                ),
                        ) {
                            when {
                                // 自定义工作台（0.10.0）：画布满高（0.10.2 方案行退役，入口上移顶栏）
                                page == "touchpad" && channel != null -> {
                                    // 0.35.0：剪贴板组件缩略图 LRU（key=id:receivedAt:byteSize，防 id 复用旧图）
                                    val clipboardThumbCache = remember { LruCache<String, ImageBitmap>(64) }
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
                                        // 装配端口（0.18.0）：七域收拢为端口对象——草稿/自定义键/音效/图标/震动/任务栏/剪贴板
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
                                        // 剪贴板端口（0.35.0）：历史只读投影 + 快捷粘贴/复制/存相册/删除；
                                        // 状态读 ClipboardController 的 SnapshotStateList/Compose 状态即驱动重组
                                        clipboard = object : ClipboardPort {
                                            override val items: List<ClipboardEntry>
                                                get() = session.clipboard.items.map { item ->
                                                    val image = item.kind == ClipboardItem.Kind.IMAGE
                                                    ClipboardEntry(
                                                        id = item.id,
                                                        kind = if (image) ClipboardEntryKind.IMAGE else ClipboardEntryKind.TEXT,
                                                        preview = if (image) {
                                                            "图片 ${item.width}×${item.height}"
                                                        } else {
                                                            item.preview(160)
                                                        },
                                                        charCount = item.text?.length ?: 0,
                                                        width = item.width,
                                                        height = item.height,
                                                        byteSize = item.byteSize,
                                                        receivedAtMs = item.receivedAtMs,
                                                    )
                                                }

                                            override val pasting: ClipboardPasteInfo?
                                                get() = session.clipboard.pasting.value?.let {
                                                    ClipboardPasteInfo(waitingAck = it.waitingAck, fraction = it.fraction)
                                                }

                                            override fun thumbnail(entry: ClipboardEntry): ImageBitmap? {
                                                val key = "${entry.id}:${entry.receivedAtMs}:${entry.byteSize}"
                                                clipboardThumbCache.get(key)?.let { return it }
                                                val item = session.clipboard.items.firstOrNull { it.id == entry.id }
                                                    ?: return null
                                                val bitmap = ThumbnailLoader.load(item.imagePath, 96) ?: return null
                                                return bitmap.asImageBitmap().also { clipboardThumbCache.put(key, it) }
                                            }

                                            override fun paste(id: Long) {
                                                val item = session.clipboard.items.firstOrNull { it.id == id }
                                                if (item == null) {
                                                    // 并发淘汰兜底（弹层打开期间历史被裁剪）
                                                    session.clipboard.onPasteResult?.invoke(false, "该条目已被删除")
                                                } else {
                                                    session.clipboard.pasteToPc(item)
                                                }
                                            }

                                            override fun cancelPaste() = session.clipboard.cancelPaste()

                                            override fun copyTextToPhone(id: Long) {
                                                val item = session.clipboard.items.firstOrNull { it.id == id } ?: return
                                                session.clipboard.copyTextToClipboard(item)
                                                Toast.makeText(
                                                    this@MainActivity,
                                                    "已复制到手机剪贴板",
                                                    Toast.LENGTH_SHORT,
                                                ).show()
                                            }

                                            override fun saveImageToGallery(id: Long) {
                                                val item = session.clipboard.items.firstOrNull { it.id == id } ?: return
                                                requestSaveClipboardImage(session.clipboard, item)
                                            }

                                            override fun delete(id: Long) = session.clipboard.delete(id)
                                        },
                                        // 文件夹端口（0.36.0）：PC 根快照/列表状态/缩略图/动作/预览；
                                        // 缩略图读 FolderThumbStore revision 订阅到货，下载进度读互传 RECEIVE 状态
                                        folder = object : FolderPort {
                                            override val roots
                                                get() = session.folder.roots.value
                                            override val supported
                                                get() = channel != null && session.peerCaps.value.folder

                                            override fun listing(rootId: String, path: String): FolderListing? =
                                                session.folder.listing(rootId, path)

                                            override fun ensureListing(
                                                rootId: String,
                                                path: String,
                                                startIndex: Int,
                                                refresh: Boolean,
                                            ) = session.folder.ensureListing(rootId, path, startIndex, refresh)

                                            override fun resolveThumb(thumbId: String): ImageBitmap? {
                                                folderThumbs.revision
                                                return folderThumbs.resolveThumb(thumbId)
                                            }

                                            override fun openOnPc(rootId: String, path: String) =
                                                session.folder.openOnPc(rootId, path)

                                            override fun revealOnPc(rootId: String, path: String) =
                                                session.folder.revealOnPc(rootId, path)

                                            override fun openFolderOnPc(rootId: String, path: String) =
                                                session.folder.openFolderOnPc(rootId, path)

                                            override fun download(rootId: String, path: String) =
                                                session.folder.download(rootId, path)

                                            override fun cancelDownload() = session.fileTransfers.cancelTransfer()

                                            override val download: FolderDownloadInfo?
                                                get() {
                                                    val ui = session.fileTransfers.transfer.value ?: return null
                                                    if (ui.direction != FileTransferUi.Direction.RECEIVE || !ui.busy) {
                                                        return null
                                                    }
                                                    return FolderDownloadInfo(
                                                        name = ui.fileName,
                                                        done = ui.bytesDone,
                                                        total = ui.totalBytes,
                                                        state = ui.state.name,
                                                    )
                                                }

                                            override fun requestPreview(rootId: String, path: String, kind: Int) =
                                                session.folder.requestPreview(rootId, path, kind)

                                            override fun cancelPreview() = session.folder.cancelPreview()

                                            override val preview get() = session.folder.preview.value
                                        },
                                        // 磁贴板端口（0.42.0）：板快照/图标缓存/动作回发；
                                        // 图标读 TileIconStore revision 订阅到货（miss 由 app 层发 REQ）
                                        tile = object : TileBoardPort {
                                            override val boards get() = session.tile.boards
                                            override val defaultBoardId get() = session.tile.defaultBoardId
                                            override val syncing get() = session.tile.syncing
                                            override val supported
                                                get() = channel != null && session.peerCaps.value.tiles

                                            override fun state(boardId: String, tileId: Int): TileLiveStateView? =
                                                null // 0.43 动态状态接入点（v1 静态板）

                                            override fun resolveIcon(iconId: String): ImageBitmap? {
                                                tileIcons.revision
                                                return tileIcons.resolveIcon(iconId)
                                            }

                                            override fun sendAction(boardId: String, tileId: Int) {
                                                channel?.send(InputEvent.TileAction(boardId, tileId))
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
                                page == "messages" -> {
                                    val selected = chatSelectedPeer
                                    val activePeer = session.chat.activePeerKey()
                                    MessagesScreen(
                                        state = MessagesUiState(
                                            conversations = chatConversations,
                                            selectedPeerKey = selected,
                                            selectedPeerName = chatSelectedName,
                                            messages = chatMessages,
                                            connected = channel != null,
                                            canSend = channel != null && selected != null &&
                                                activePeer == selected,
                                        ),
                                        onSelectPeer = { item ->
                                            chatSelectedPeer = item.peerKey
                                            chatSelectedName = item.peerName
                                            lifecycleScope.launch(Dispatchers.IO) {
                                                session.chat.markSeen(item.peerKey)
                                            }
                                        },
                                        onBack = {
                                            chatSelectedPeer = null
                                            chatSelectedName = ""
                                        },
                                        onSendText = { text ->
                                            val peer = chatSelectedPeer
                                            if (peer != null) {
                                                lifecycleScope.launch(Dispatchers.IO) {
                                                    if (session.chat.sendText(peer, text) == null) {
                                                        toastOnMain(false, "发送失败：会话未连接")
                                                    }
                                                }
                                            }
                                        },
                                        onSendAttachment = { uri ->
                                            val peer = chatSelectedPeer
                                            if (peer != null) {
                                                lifecycleScope.launch(Dispatchers.IO) {
                                                    if (session.chat.sendAttachment(peer, uri) == null) {
                                                        toastOnMain(false, "发送失败：未连接或附件队列已满")
                                                    }
                                                }
                                            }
                                        },
                                        onOpenAttachment = { path -> openChatAttachment(path) },
                                    )
                                }
                                page == "sync" -> {
                                    val profileUiList = session.sync.profiles.value.map { profile ->
                                        SyncProfileItem(
                                            id = profile.id,
                                            rootId = profile.rootId,
                                            rootName = profile.rootName,
                                            treeUri = profile.treeUri,
                                            lanAuto = profile.lanAuto,
                                            btSync = profile.btSync,
                                            deleteGuard = profile.deleteGuard,
                                            deleteThreshold = profile.deleteThreshold,
                                            keepConflictCopy = profile.keepConflictCopy,
                                            lastSyncAt = profile.lastSyncAt,
                                            lastResult = profile.lastResult,
                                            lastError = profile.lastError,
                                        )
                                    }
                                    val statusUi = session.sync.status.value?.let {
                                        com.simpletouch.feature.sync.SyncStatusItem(
                                            profileId = it.profileId,
                                            phase = it.phase,
                                            message = it.message,
                                            done = it.done,
                                            total = it.total,
                                            deleteCount = it.deleteCount,
                                            waitingConfirm = it.waitingConfirm,
                                        )
                                    }
                                    val rootOptions = session.folder.roots.value
                                        .filter { it.writable && it.syncReady }
                                        .map { SyncRootOption(it.id, it.name, it.path, it.itemCount) }
                                    SyncScreen(
                                        state = SyncUiState(
                                            profiles = profileUiList,
                                            status = statusUi,
                                            rootOptions = rootOptions,
                                            connected = channel != null,
                                            linkKind = session.transport.value?.name,
                                            peerSupportsSync = session.peerCaps.value.folderSync,
                                        ),
                                        onSyncNow = { session.sync.syncNow(it) },
                                        onCancel = { session.sync.cancel() },
                                        onUpdateProfile = { session.sync.updateProfile(it.toController()) },
                                        onRemoveProfile = { session.sync.removeProfile(it) },
                                        onAddProfile = { rootId, rootName, uri, lanAuto, btSync, deleteGuard, threshold, copy ->
                                            runCatching {
                                                contentResolver.takePersistableUriPermission(
                                                    uri,
                                                    android.content.Intent.FLAG_GRANT_READ_URI_PERMISSION or
                                                        android.content.Intent.FLAG_GRANT_WRITE_URI_PERMISSION,
                                                )
                                            }
                                            session.sync.addProfile(
                                                rootId, rootName, uri, lanAuto, btSync,
                                                deleteGuard, threshold, copy,
                                            )
                                        },
                                        onConfirmDeletes = { session.sync.confirmDeletes() },
                                        onSkipDeletes = { session.sync.skipDeletes() },
                                        onShowConflicts = { session.sync.refreshConflicts(it) },
                                    )
                                }
                                page == "audio" && channel != null ->
                                    AudioStreamScreen(
                                        caps = session.peerCaps.value,
                                        connected = true,
                                        ui = session.audio.ui.value,
                                        onToggle = { session.audio.request(it) },
                                        micUi = session.mic.ui.value,
                                        hasMicPermission = micPermissionGranted.value,
                                        micPermissionBlocked = micPermissionBlocked.value,
                                        onMicToggle = { on ->
                                            if (on) {
                                                if (micPermissionGranted.value) startMic()
                                                else {
                                                    pendingMicStart = true
                                                    micPermissionLauncher.launch(Manifest.permission.RECORD_AUDIO)
                                                }
                                            } else {
                                                stopMic()
                                            }
                                        },
                                        onRequestMicPermission = {
                                            pendingMicStart = true
                                            micPermissionLauncher.launch(Manifest.permission.RECORD_AUDIO)
                                        },
                                        onOpenMicSettings = {
                                            startActivity(
                                                android.content.Intent(
                                                    android.provider.Settings.ACTION_APPLICATION_DETAILS_SETTINGS,
                                                    Uri.parse("package:$packageName"),
                                                ),
                                            )
                                        },
                                    )
                                page == "clipboard" -> {
                                    // 0.30.0 剪贴板页：**不要求连接**——历史本地持久化，断线仍可查看/复制/存相册。
                                    // 0.31.0：点按=快捷粘贴到 PC（需已连接且 caps.clipboardPaste），复制/存相册移到长按菜单。
                                    val caps = session.peerCaps.value
                                    val controller = session.clipboard
                                    ClipboardScreen(
                                        ui = controller.uiState().copy(
                                            peerTextSupported = caps.clipboard,
                                            peerImageSupported = caps.clipboardImage,
                                            connected = channel != null,
                                            peerPasteSupported = caps.clipboardPaste,
                                        ),
                                        onCopyText = { controller.copyTextToClipboard(it) },
                                        onSaveImage = { item -> requestSaveClipboardImage(controller, item) },
                                        onDelete = { controller.delete(it.id) },
                                        onClearAll = { controller.clearAll() },
                                        onPasteToPc = { controller.pasteToPc(it) },
                                        onCancelPaste = { controller.cancelPaste() },
                                    )
                                }
                                page == "settings" ->
                                    SettingsScreen(store = settingsStore)
                                else -> ConnectionScreen(
                                    session = session,
                                    settings = settingsStore,
                                    lan = lan,
                                    onStart = { maybeStart() },
                                    onStop = {
                                        lan.stopAutoConnect()
                                        session.stop()
                                        ConnectionService.stop(this@MainActivity)
                                    },
                                    touchpadEnabled = channel != null,
                                    textEnabled = channel != null,
                                    messagesEnabled = true,
                                    onOpenTouchpad = { page = "touchpad" },
                                    onOpenText = { page = "text" },
                                    onOpenMessages = { page = "messages" },
                                )
                            }
                            // 0.10.0 编辑态系统返回：保存/放弃草稿确认（点弹窗外=继续编辑）
                            if (showExitEditConfirm) {
                                AlertDialog(
                                    onDismissRequest = { showExitEditConfirm = false },
                                    shape = MaterialTheme.shapes.large,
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
                                LaunchedEffect(channel, session.peerCaps.value.attachment) {
                                    if (!autoSent.value && channel != null && session.peerCaps.value.attachment) {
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
        }
        maybeStart()
    }

    /**
     * 系统栏统一驱动（0.32.0 P5.5/P6；0.34.0 画布随外观切浅色）：浅/深主题 + 工作台沉浸 + 抽屉三态。
     *
     * - 普通页面：状态栏 = 顶栏 surface（白 / [MiTokens.DarkCard]），导航栏 = 页面 background
     * - 画布沉浸：状态栏/导航栏 = 当前画布底色（深色外观 [MiTokens.CanvasBg] / 浅色外观
     *   [MiTokens.CanvasBgLight]），图标随外观反色（浅色画布=深图标）
     * - 画布上开抽屉：抽屉面板盖住状态栏 → 状态栏跟随抽屉 surface（浅色白底深图标 /
     *   深色深底浅图标），否则白图标会在浅色抽屉上「消失」（P1 截图已证）
     * - 同时把窗口底色设为页面背景：首帧/圆角外露区域不闪另一种主题色
     */
    @Suppress("DEPRECATION")
    private fun applyThemeSystemBars(dark: Boolean, workspace: Boolean, drawerOpen: Boolean) {
        val surface = if (dark) MiTokens.DarkCard else MiTokens.Card
        val background = if (dark) MiTokens.DarkBg else MiTokens.Bg
        val canvasBg = if (dark) MiTokens.CanvasBg else MiTokens.CanvasBgLight
        val immersive = workspace && !drawerOpen
        val statusBar = if (immersive) canvasBg else surface
        val navigationBar = when {
            immersive -> canvasBg
            drawerOpen -> surface
            else -> background
        }
        // 浅色外观=深图标；深色外观=白图标（画布与 App 外观同源，抽屉分支同规则）
        val lightIcons = !dark
        applySystemBars(statusBar.toArgb(), navigationBar.toArgb(), lightIcons, lightIcons)
        // 工作台整屏画布底色；其他页面保持页面背景（首帧/圆角外露不闪色）
        window.setBackgroundDrawable(
            ColorDrawable((if (workspace) canvasBg else background).toArgb())
        )
    }

    @Suppress("DEPRECATION")
    private fun applySystemBars(statusBar: Int, navigationBar: Int, lightStatus: Boolean, lightNavigation: Boolean) {
        val w = window
        val controller = WindowCompat.getInsetsController(w, w.decorView)
        w.statusBarColor = statusBar
        w.navigationBarColor = navigationBar
        controller.isAppearanceLightStatusBars = lightStatus
        controller.isAppearanceLightNavigationBars = lightNavigation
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

    // ---- 0.40.0 消息中心：通知与附件打开 ----

    private fun ensureChatNotificationChannel() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.O) return
        val manager = getSystemService(NotificationManager::class.java)
        manager.createNotificationChannel(
            NotificationChannel(
                CHAT_CHANNEL_ID,
                "新消息",
                NotificationManager.IMPORTANCE_DEFAULT,
            ).apply { description = "收到手机消息或附件时提醒（不含正文）" },
        )
    }

    /** 隐私约束：通知正文不含消息内容，仅提示有新消息。 */
    private fun postChatNotification(peerName: String) {
        if (Build.VERSION.SDK_INT >= 33 &&
            checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) !=
            PackageManager.PERMISSION_GRANTED
        ) {
            return
        }
        ensureChatNotificationChannel()
        val intent = Intent(this, MainActivity::class.java).apply {
            flags = Intent.FLAG_ACTIVITY_SINGLE_TOP or Intent.FLAG_ACTIVITY_CLEAR_TOP
        }
        val pending = PendingIntent.getActivity(
            this,
            peerName.hashCode(),
            intent,
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT,
        )
        val notification = NotificationCompat.Builder(this, CHAT_CHANNEL_ID)
            .setSmallIcon(R.drawable.ic_launcher)
            .setContentTitle("SimpleTouch · $peerName")
            .setContentText("收到一条新消息")
            .setPriority(NotificationCompat.PRIORITY_DEFAULT)
            .setAutoCancel(true)
            .setContentIntent(pending)
            .build()
        NotificationManagerCompat.from(this).notify(peerName.hashCode(), notification)
    }

    /** 打开会话并标记已读时清掉该会话的未读通知（同一 peerName 生成同一 id）。 */
    private fun cancelChatNotification(peerName: String) {
        NotificationManagerCompat.from(this).cancel(peerName.hashCode())
    }

    /** 打开聊天附件：content:// 直接授权读取；API 28 普通文件经 FileProvider。 */
    private fun openChatAttachment(path: String) {
        if (path.isBlank()) return
        try {
            val parsed = Uri.parse(path)
            val uri = if (parsed.scheme == "content") {
                parsed
            } else {
                FileProvider.getUriForFile(
                    this,
                    "$packageName.fileprovider",
                    File(path),
                )
            }
            val mime = contentResolver.getType(uri)
                ?: android.webkit.MimeTypeMap.getSingleton().getMimeTypeFromExtension(
                    path.substringAfterLast('.', "").lowercase(),
                )
                ?: "*/*"
            startActivity(
                Intent.createChooser(
                    Intent(Intent.ACTION_VIEW).apply {
                        setDataAndType(uri, mime)
                        addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
                    },
                    "打开附件",
                ),
            )
        } catch (e: Exception) {
            toastOnMain(false, "无法打开附件: ${e.message}")
        }
    }

    /** 0.33.0：已获权限时启动麦克风（采集线程 + 前台服务动态追加 microphone 类型）。 */
    private fun startMic() {
        if (!session.listening.value) return
        session.mic.request(true)
        ConnectionService.setMicActive(this, true)
    }

    /** 0.33.0：停止麦克风并移除前台服务 microphone 类型（服务仍在监听时）。 */
    private fun stopMic() {
        session.mic.request(false)
        if (session.listening.value) ConnectionService.setMicActive(this, false)
    }

    private fun startListening() {
        session.start()
        // 0.37.0 P5：重新开始监听时再走一次局域网优先
        lan.startAutoConnect()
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

/**
 * 0.32.0 P1 全局抽屉（MIUI 风格）：品牌头 + 7 项彩色图标 + 280dp 面板 + 右侧 26dp 圆角。
 * [channelReady] 门控触摸板/文本/文件互传/音频四项（未连接降透明 + 「连接后可用」角标）；
 * 连接/剪贴板/设置恒可用。导航语义与 0.9.0 一致：点击回调切页并关抽屉。
 */
@Composable
private fun AppDrawerContent(selectedPage: String, channelReady: Boolean, onSelect: (String) -> Unit) {
    val context = LocalContext.current
    val versionName = remember {
        runCatching { context.packageManager.getPackageInfo(context.packageName, 0).versionName }.getOrNull() ?: ""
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
                        .background(Brush.linearGradient(listOf(MiTokens.Accent, MiTokens.AccentLight))),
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
                        "SimpleTouch",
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
                AppDrawerItem("连接", "connection", MiIcons.Link, MiTokens.IconAccent, selectedPage, true, onSelect)
                AppDrawerItem("触摸板", "touchpad", MiIcons.Touch, MiTokens.IconAccent, selectedPage, channelReady, onSelect)
                AppDrawerItem("文本", "text", MiIcons.Text, MiTokens.IconText, selectedPage, channelReady, onSelect)
                AppDrawerItem("消息", "messages", MiIcons.Chat, MiTokens.IconAccent, selectedPage, true, onSelect)
                AppDrawerItem("同步", "sync", MiIcons.Rotate, MiTokens.IconAccent, selectedPage, true, onSelect)
                AppDrawerItem("音频", "audio", MiIcons.Audio, MiTokens.IconAudio, selectedPage, channelReady, onSelect)
                AppDrawerItem("剪贴板", "clipboard", MiIcons.Clipboard, MiTokens.IconClip, selectedPage, true, onSelect)
                AppDrawerItem("设置", "settings", MiIcons.Settings, MiExt.textTertiary, selectedPage, true, onSelect)
            }
            Text(
                "SimpleTouch · v$versionName",
                style = MaterialTheme.typography.labelSmall,
                color = MiExt.textTertiary,
                modifier = Modifier.padding(start = 22.dp, bottom = 16.dp),
            )
        }
    }
}

@Composable
private fun AppDrawerItem(
    label: String,
    target: String,
    icon: Int,
    iconTint: Color,
    selectedPage: String,
    enabled: Boolean = true,
    onSelect: (String) -> Unit,
) {
    val selected = selectedPage == target
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(16.dp))
            .background(if (selected) MaterialTheme.colorScheme.primaryContainer else Color.Transparent)
            .clickable { if (enabled) onSelect(target) }
            .padding(horizontal = 14.dp, vertical = 12.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        MiIcon(
            icon = icon,
            contentDescription = null,
            modifier = Modifier.size(20.dp),
            tint = if (enabled) iconTint else iconTint.copy(alpha = 0.38f),
        )
        Spacer(modifier = Modifier.width(14.dp))
        Text(
            text = label,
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
        if (!enabled) {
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

private fun SyncProfileItem.toController(): SyncController.SyncProfileUi =
    SyncController.SyncProfileUi(
        id = id,
        rootId = rootId,
        rootName = rootName,
        treeUri = treeUri,
        lanAuto = lanAuto,
        btSync = btSync,
        deleteGuard = deleteGuard,
        deleteThreshold = deleteThreshold,
        keepConflictCopy = keepConflictCopy,
        lastSyncAt = lastSyncAt,
        lastResult = lastResult,
        lastError = lastError,
    )

/** 页面路由 → 顶栏标题（与抽屉菜单文案一致）。 */
private fun pageTitle(page: String): String = when (page) {
    "touchpad" -> "触摸板"
    "text" -> "文本"
    "messages" -> "消息"
    "sync" -> "同步"
    "audio" -> "音频"
    "clipboard" -> "剪贴板"
    "settings" -> "设置"
    else -> "连接"
}

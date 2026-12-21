package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import android.content.pm.ActivityInfo
import android.net.Uri
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.DrawerValue
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalNavigationDrawer
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.rememberDrawerState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.State
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.Lifecycle
import com.fennectools.core.designsystem.LocalCanvasColors
import com.fennectools.core.designsystem.MiIcon
import com.fennectools.core.designsystem.MiIcons
import com.fennectools.core.designsystem.MiTheme
import com.fennectools.core.designsystem.MiTokens
import com.fennectools.core.designsystem.components.MiBadge
import com.fennectools.core.designsystem.components.MiBadgeTone
import com.fennectools.core.designsystem.components.MiButton
import com.fennectools.core.designsystem.components.MiButtonKind
import com.fennectools.core.designsystem.components.MiChip
import com.fennectools.core.designsystem.components.MiChipTone
import com.fennectools.core.designsystem.components.MiTopBar
import com.fennectools.core.designsystem.resolveDark
import com.fennectools.core.audio.MicPhase
import com.fennectools.feature.keyboard.TextInjectScreen
import com.fennectools.core.workspace.LayoutScheme
import com.fennectools.core.workspace.SchemeOrientation
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

/**
 * S4：应用壳层（自 MainActivity 抽出）。
 *
 * 负责主题/导航/抽屉/顶栏/系统栏/页面切换，以及调试自动化入口（audio/mic/tone/send）。
 * 平台能力经 [AppHost] 回调、进程级服务经 [AppGraph] 获取，不再直接持有 Activity。
 */
@Composable
fun AppShell(
    graph: AppGraph,
    host: AppHost,
    lifecycle: Lifecycle,
    startTouchpad: Boolean,
    autoSend: String?,
    autoAudio: String?,
    autoMic: String?,
    autoMicTone: Boolean,
    micPermissionGranted: State<Boolean>,
    micPermissionBlocked: State<Boolean>,
    chatIntentPeer: String? = null,
    chatIntentName: String? = null,
    chatIntentNonce: Int = 0,
) {
    val session = graph.session
    val settings = graph.settings
    // 0.32.0 P6：外观模式解析——手动 Light/Dark 优先，System 跟随系统深色
    val darkTheme = settings.themeMode.resolveDark(isSystemInDarkTheme())
    // 0.32.0 UI 改版 P0/P6：MIUI 令牌主题（浅色 + 深色两套色板）；
    // 0.34.0：MiTheme 内部同时提供画布色板，顶栏/根背景/组件同源
    MiTheme(darkTheme = darkTheme) {
        // 必须 rememberSaveable：否则重组/进程重建都会重置页面状态
        var page by rememberSaveable {
            mutableStateOf(if (startTouchpad) AppDestination.TOUCHPAD else AppDestination.CONNECTION)
        }
        // 0.10.0 方案管理弹层 + 编辑态返回确认
        var schemeSheetVisible by remember { mutableStateOf(false) }
        var showExitEditConfirm by remember { mutableStateOf(false) }
        val channel = session.channel.value

        // 0.40.0 消息中心：Room 快照由 MessagesPage 维护，壳层只订阅 revision/选中态
        val chatModel = remember { ChatUiModel() }

        DisposableEffect(Unit) {
            session.chat.onChanged = { chatModel.revision++ }
            session.chat.onTransferProgress = { messageId, percent ->
                chatModel.transferProgress = chatModel.transferProgress + (messageId to percent)
            }
            session.chat.onMessageReceived = { peer, name, _ ->
                val viewing = lifecycle.currentState.isAtLeast(Lifecycle.State.RESUMED) &&
                    page == AppDestination.MESSAGES && chatModel.selectedPeer == peer
                if (!viewing) {
                    host.onPostChatNotification(peer, name.ifBlank { "手机" })
                }
            }
            onDispose {
                session.chat.onChanged = null
                session.chat.onTransferProgress = null
                session.chat.onMessageReceived = null
            }
        }

        // 0.46.0 通知直达：MainActivity 解析 Intent extra 后递增 nonce；
        // 冷启动/onNewIntent 都走这里进入消息页并选中会话。
        LaunchedEffect(chatIntentNonce) {
            val peer = chatIntentPeer
            if (!peer.isNullOrBlank()) {
                // 先取未读快照再切页/选中，避免 MessagesPage 抢先 markSeen 后快照变 0
                val unread = withContext(Dispatchers.IO) {
                    session.chat.conversations()
                        .firstOrNull { it.peerKey == peer }
                        ?.unreadCount
                        ?: 0
                }
                chatModel.unreadCountOnOpen = unread
                chatModel.selectedPeer = peer
                chatModel.selectedName = chatIntentName.orEmpty().ifBlank { peer }
                page = AppDestination.MESSAGES
                chatModel.resumeTick++
            }
        }

        // 0.46.0 抽屉未读角标：消息页未组合时也要随 Room 变更刷新总数。
        LaunchedEffect(chatModel.revision, channel) {
            val total = withContext(Dispatchers.IO) {
                session.chat.conversations().sumOf { it.unreadCount }
            }
            chatModel.unreadTotal = total
        }

        // 音效音量同步（0.15.3）：设置页改 store → player 播放路径生效
        LaunchedEffect(settings.soundVolume) {
            graph.soundPlayer.updateVolume(settings.soundVolume)
        }
        // 震动强度同步（0.17.0）：设置页改 store → player 播放路径生效
        LaunchedEffect(settings.vibrationIntensity) {
            graph.vibrationPlayer.updateIntensity(settings.vibrationIntensity)
        }

        // 0.9.0 全局抽屉导航：需连接的子页在通道断开时回落到连接页；
        // 0.30.0：剪贴板页不在回落列表——历史本地持久化，断线仍可查看
        val effectivePage =
            if (page.requiresConnection && channel == null) AppDestination.CONNECTION else page
        // 0.32.0 P5.5 深色沉浸画布：仅触摸板页且已连接时整屏切换 CanvasBg
        val workspaceActive = effectivePage == AppDestination.TOUCHPAD && channel != null

        // 0.26.0 音频自动化入口：轮询等链路建立（≤30s）后自动开/关
        if (autoAudio != null) {
            LaunchedEffect(Unit) {
                val on = autoAudio == "on"
                var waited = 0
                while (session.channel.value == null && waited < 30_000) {
                    delay(500)
                    waited += 500
                }
                session.audio.request(on)
            }
        }
        // 0.33.0 麦克风自动化入口：等链路建立后自动开麦（权限需 adb 预先授予）
        if (autoMic != null) {
            LaunchedEffect(Unit) {
                var waited = 0
                while (session.channel.value == null && waited < 30_000) {
                    delay(500)
                    waited += 500
                }
                if (autoMic == "on") {
                    // 等对端 HELLO/caps 与 PC 事件循环就绪（MIC_REQ 落在握手中会被丢弃）
                    var capWait = 0
                    while (!session.peerCaps.value.mic && capWait < 5_000) {
                        delay(100)
                        capWait += 100
                    }
                    if (capWait >= 5_000) {
                        host.onToast(false, "auto_mic：PC 未声明 caps.mic")
                    } else if (!micPermissionGranted.value) {
                        host.onToast(false, "auto_mic：未授予 RECORD_AUDIO（adb pm grant 后重试）")
                    } else {
                        delay(500) // PC 握手后事件循环启动余量
                        android.util.Log.i("FennecToolsMic", "auto_mic request(true)")
                        session.mic.request(true)
                        host.onSetMicServiceActive(true)
                    }
                } else {
                    session.mic.request(false)
                    host.onSetMicServiceActive(false)
                }
            }
        }
        // E2E 自动化：auto_mic_tone=true 时在麦克风真正 ACTIVE 后播放 3s 1kHz
        var autoMicTonePlayed by remember { mutableStateOf(false) }
        LaunchedEffect(autoMicTone, session.mic.ui.value.phase) {
            if (autoMicTone && !autoMicTonePlayed && session.mic.ui.value.phase == MicPhase.ACTIVE) {
                autoMicTonePlayed = true
                MicTonePlayer.playAsync()
            }
        }
        // 断线时移除前台服务的 microphone 类型（采集已停；服务仍在监听）
        LaunchedEffect(channel) {
            if (channel == null && session.listening.value) {
                host.onSetMicServiceActive(false)
            }
        }
        // 0.10.0 方案绑定朝向：触摸板页锁定到激活方案朝向，离页恢复自由旋转
        LaunchedEffect(effectivePage, settings.schemeLibrary.activeScheme.orientation) {
            host.onLockOrientation(
                when {
                    effectivePage != AppDestination.TOUCHPAD ->
                        ActivityInfo.SCREEN_ORIENTATION_FULL_SENSOR
                    settings.schemeLibrary.activeScheme.orientation == SchemeOrientation.LANDSCAPE ->
                        ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE
                    else -> ActivityInfo.SCREEN_ORIENTATION_SENSOR_PORTRAIT
                },
            )
        }
        // 子页系统返回 → 回连接页；编辑态返回 → 先确认保存/放弃草稿
        BackHandler(enabled = page != AppDestination.CONNECTION) {
            if (settings.schemeLibrary.draftScheme != null) {
                showExitEditConfirm = true
            } else {
                page = AppDestination.CONNECTION
            }
        }
        val drawerState = rememberDrawerState(DrawerValue.Closed)
        val scope = rememberCoroutineScope()
        // 0.32.0 P5.5/P6：系统栏由「主题 + 工作台沉浸 + 抽屉」三态统一驱动
        val drawerOpen = drawerState.isOpen
        LaunchedEffect(workspaceActive, drawerOpen, darkTheme) {
            host.onApplySystemBars(darkTheme, workspaceActive, drawerOpen)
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
                // ★触摸板工作台页禁用左缘滑出：抽屉手势会劫持触摸板左边缘的单指移动
                gesturesEnabled = !(page == AppDestination.TOUCHPAD && channel != null),
                drawerContent = {
                    AppDrawerContent(
                        selected = effectivePage,
                        channelReady = channel != null,
                        messageUnread = chatModel.unreadTotal,
                        onSelect = { target ->
                            page = target
                            scope.launch { drawerState.close() }
                        },
                    )
                },
            ) {
                Column(modifier = Modifier.fillMaxSize()) {
                    // 0.10.2 触摸板页顶栏右侧：方案切换 chip + 编辑布局入口；编辑态=提示文本
                    val scheme = settings.schemeLibrary.activeScheme
                    val editing = settings.schemeLibrary.draftScheme != null
                    // 0.46.0 消息会话内：全局顶栏让位给消息页自绘头部（返回/身份/文件入口）
                    val messagesThreadActive =
                        effectivePage == AppDestination.MESSAGES && chatModel.selectedPeer != null
                    if (!messagesThreadActive) {
                        MiTopBar(
                            title = effectivePage.title,
                            onOpenDrawer = { scope.launch { drawerState.open() } },
                            // 0.32.0 P5.5：工作台沉浸态=无底/无分隔线的透明顶栏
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
                                if (effectivePage == AppDestination.TOUCHPAD && channel != null) {
                                    WorkspaceTopBarActions(
                                        scheme = scheme,
                                        editing = editing,
                                        onOpenSchemeSheet = { schemeSheetVisible = true },
                                        onStartEdit = { settings.schemeLibrary.startEdit() },
                                    )
                                }
                            },
                        )
                    }
                    // 0.32.0 P1：页面底统一 MIUI 背景；工作台沉浸态内容区透明
                    Box(
                        modifier = Modifier
                            .weight(1f)
                            .fillMaxWidth()
                            .background(
                                if (workspaceActive) Color.Transparent
                                else MaterialTheme.colorScheme.background
                            ),
                    ) {
                        when {
                            // 自定义工作台（0.10.0）：画布满高（入口上移顶栏）
                            page == AppDestination.TOUCHPAD && channel != null ->
                                WorkspacePage(
                                    graph = graph,
                                    channel = channel,
                                    scheme = scheme,
                                    editing = editing,
                                    schemeSheetVisible = schemeSheetVisible,
                                    onDismissSchemeSheet = { schemeSheetVisible = false },
                                    onCopyText = { controller, item ->
                                        controller.copyTextToClipboard(item)
                                        host.onToast(true, "已复制到手机剪贴板")
                                    },
                                    onSaveImage = { _, item -> host.onSaveImage(item) },
                                    onToast = host::onToast,
                                )
                            page == AppDestination.TEXT && channel != null ->
                                TextInjectScreen(
                                    channel = channel,
                                    caps = session.peerCaps.value,
                                    pcClipboard = session.latestPcClipboard,
                                    onCopyPcToPhone = { host.onCopyToPhoneClipboard(it) },
                                )
                            page == AppDestination.MESSAGES ->
                                MessagesPage(
                                    chat = session.chat,
                                    model = chatModel,
                                    lifecycle = lifecycle,
                                    connected = channel != null,
                                    transport = session.transport.value,
                                    onOpenAttachment = host::onOpenAttachment,
                                    onCancelNotification = host::onCancelChatNotification,
                                    onOpenConnection = { page = AppDestination.CONNECTION },
                                    onToast = host::onToast,
                                )
                            page == AppDestination.SYNC ->
                                SyncPage(
                                    sync = session.sync,
                                    folder = session.folder,
                                    connected = channel != null,
                                    linkKind = session.transport.value?.name,
                                    caps = session.peerCaps.value,
                                    onTakePersistablePermission =
                                        host::onTakePersistableUriPermission,
                                )
                            page == AppDestination.AUDIO && channel != null ->
                                AudioPage(
                                    caps = session.peerCaps.value,
                                    ui = session.audio.ui.value,
                                    onToggle = { session.audio.request(it) },
                                    micUi = session.mic.ui.value,
                                    hasMicPermission = micPermissionGranted.value,
                                    micPermissionBlocked = micPermissionBlocked.value,
                                    onMicToggle = host::onMicToggle,
                                    onRequestMicPermission = host::onRequestMicPermission,
                                    onOpenMicSettings = host::onOpenMicSettings,
                                )
                            page == AppDestination.CLIPBOARD ->
                                ClipboardPage(
                                    controller = session.clipboard,
                                    caps = session.peerCaps.value,
                                    connected = channel != null,
                                    onSaveImage = { _, item -> host.onSaveImage(item) },
                                )
                            page == AppDestination.SETTINGS ->
                                SettingsScreen(store = settings)
                            else -> ConnectionPage(
                                session = session,
                                settings = settings,
                                lan = graph.lan,
                                start = host::onStartListening,
                                stop = host::onStopConnection,
                                touchpadEnabled = channel != null,
                                textEnabled = channel != null,
                                messagesEnabled = true,
                                openTouchpad = { page = AppDestination.TOUCHPAD },
                                openText = { page = AppDestination.TEXT },
                                openMessages = { page = AppDestination.MESSAGES },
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
                                        settings.schemeLibrary.saveDraft()
                                        showExitEditConfirm = false
                                    }) { Text("保存") }
                                },
                                dismissButton = {
                                    TextButton(onClick = {
                                        settings.schemeLibrary.discardDraft()
                                        showExitEditConfirm = false
                                    }) { Text("放弃更改") }
                                },
                            )
                        }
                        // 0.8.0 自动化入口：连接+caps 就绪后自动发送指定文件
                        if (autoSend != null) {
                            val autoSent = remember { mutableStateOf(false) }
                            LaunchedEffect(channel, session.peerCaps.value.attachment) {
                                if (!autoSent.value && channel != null &&
                                    session.peerCaps.value.attachment
                                ) {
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

/** 触摸板顶栏右侧：方案 chip + 编辑布局（编辑态显示提示文本）。 */
@Composable
private fun WorkspaceTopBarActions(
    scheme: LayoutScheme,
    editing: Boolean,
    onOpenSchemeSheet: () -> Unit,
    onStartEdit: () -> Unit,
) {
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
            onClick = onOpenSchemeSheet,
            // 画布上的玻璃 chip（0.34.0 浅色画布改用 Light tone）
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
            onClick = onStartEdit,
            // D2 已确认：参考稿 .edit-btn 实心蓝；P5.6 紧凑规格（13sp）
            iconRes = MiIcons.Edit,
            kind = MiButtonKind.Primary,
            compact = true,
        )
    }
}
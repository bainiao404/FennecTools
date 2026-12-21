package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.widget.Toast
import android.os.Bundle
import android.graphics.drawable.ColorDrawable
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.graphics.toArgb
import androidx.core.content.FileProvider
import androidx.core.view.WindowCompat
import com.fennectools.core.designsystem.MiTokens
import com.fennectools.core.designsystem.isSystemDarkMode
import com.fennectools.core.designsystem.resolveDark
import com.fennectools.core.clipboard.ClipboardItem
import java.io.File

class MainActivity : ComponentActivity(), AppHost, PermissionHost {
    // S4：进程级服务图（AppGraph.from）；Activity 只保留平台能力与权限状态
    private lateinit var graph: AppGraph
    private val session get() = graph.session
    private val settingsStore get() = graph.settings
    private val lan get() = graph.lan

    // S4：权限申请链与消息通知独立协调（Activity 只保留平台动作）
    private lateinit var permissions: PermissionCoordinator
    private lateinit var chatNotifier: ChatNotifier

    // 0.46.0 通知直达：Intent extra → AppShell 选中会话；nonce 保证同 peer 多次通知也触发
    private var chatIntentPeer by mutableStateOf<String?>(null)
    private var chatIntentName by mutableStateOf<String?>(null)
    private var chatIntentNonce by mutableIntStateOf(0)

    override fun onResume() {
        super.onResume()
        // 0.33.0：从系统设置授予麦克风权限后返回 App，立即刷新权限门控
        permissions.refreshMicState()
        // 协议 v3：Android 10+ 仅前台可读剪贴板；进入前台补读一次并挂监听
        session.clipboard.setForeground(true)
        session.clipboard.refreshSyncEnabled()
    }

    override fun onPause() {
        session.clipboard.setForeground(false)
        super.onPause()
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        setIntent(intent)
        consumeChatIntent(intent)
    }

    /** 0.46.0：读取通知点击的会话目标；none 时不动。 */
    private fun consumeChatIntent(intent: Intent?) {
        val peer = intent?.getStringExtra("chat_peer_key") ?: return
        if (peer.isBlank()) return
        chatIntentPeer = peer
        chatIntentName = intent.getStringExtra("chat_peer_name")
        chatIntentNonce++
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        // session/settings 由进程级 FennecToolsApp 托管（IME 服务同进程共享）
        graph = AppGraph.from(application as FennecToolsApp)
        permissions = PermissionCoordinator(this, this)
        chatNotifier = ChatNotifier(this, MainActivity::class.java)
        chatNotifier.ensureChannel()
        // 调试/自动化入口：-e auto_touchpad true → 连接建立后自动进入触摸板页；
        // -e auto_send <uri> → 连接+caps 就绪后自动发送该文件（绕过 SAF picker：
        // MIUI documentsui 不响应 adb 注入点按，实测 0.8.0 踩坑，同 auto_touchpad 先例）
        // P0-6：自动化入口仅 debug 生效（release 包不接受外部拉起触发录音/发文件/开音频）
        val autoTouchpad = BuildConfig.DEBUG && intent?.getBooleanExtra("auto_touchpad", false) == true
        val autoSend = if (BuildConfig.DEBUG) intent?.getStringExtra("auto_send") else null
        // 0.26.0 音频自动化入口：-e auto_audio on|off → 连接建立后自动开/关音频镜像（同 auto_send 先例）
        val autoAudio = if (BuildConfig.DEBUG) intent?.getStringExtra("auto_audio") else null
        // 0.33.0 麦克风自动化入口：-e auto_mic on + 可选 -e auto_mic_tone true →
        // 连接建立后自动开麦（需 adb 预先 pm grant RECORD_AUDIO），tone 用于 PC 侧录音闭环断言。
        // ⚠️ adb -e 传字符串（--ez 才是布尔）：两种形态都接受
        val autoMic = if (BuildConfig.DEBUG) intent?.getStringExtra("auto_mic") else null
        val autoMicTone = BuildConfig.DEBUG &&
            (intent?.getBooleanExtra("auto_mic_tone", false) == true ||
                intent?.getStringExtra("auto_mic_tone") == "true")
        permissions.refreshMicState()
        consumeChatIntent(intent)
        // 0.32.0 P6：首帧前预置系统栏与窗口底色，避免手动深色模式下闪浅色
        applyThemeSystemBars(
            dark = settingsStore.themeMode.resolveDark(resources.configuration.isSystemDarkMode()),
            workspace = false,
            drawerOpen = false,
        )
        setContent {
            AppShell(
                graph = graph,
                host = this,
                lifecycle = lifecycle,
                startTouchpad = autoTouchpad,
                autoSend = autoSend,
                autoAudio = autoAudio,
                autoMic = autoMic,
                autoMicTone = autoMicTone,
                micPermissionGranted = permissions.micGranted,
                micPermissionBlocked = permissions.micBlocked,
                chatIntentPeer = chatIntentPeer,
                chatIntentName = chatIntentName,
                chatIntentNonce = chatIntentNonce,
            )
        }

        maybeStart()
    }

    // ---- S4 PermissionHost：权限授予后的业务动作 ----

    override fun onBluetoothGranted() = startListening()

    override fun onBluetoothDenied() = session.onPermissionDenied()

    override fun onMicGranted(startNow: Boolean) {
        if (startNow) startMic()
    }

    override fun onMicDenied(permanent: Boolean) {
        toastOnMain(false, "未授予麦克风权限，无法使用手机麦克风")
    }

    override fun onStorageGranted(item: ClipboardItem) {
        session.clipboard.saveImageToGallery(item) { ok, detail -> toastOnMain(ok, detail) }
    }

    override fun onStorageDenied() {
        toastOnMain(false, "未授予存储权限，无法保存到相册")
    }

    // ---- S4 AppHost：Activity 平台能力实现（壳层经端口回调） ----

    override fun onStartListening() = startListening()

    override fun onStopConnection() {
        lan.stopAutoConnect()
        session.stop()
        ConnectionService.stop(this)
    }

    override fun onMicToggle(on: Boolean) {
        if (on) permissions.requestMic(startNow = true) else stopMic()
    }

    override fun onRequestMicPermission() = permissions.requestMic(startNow = true)

    override fun onOpenMicSettings() {
        startActivity(
            Intent(
                android.provider.Settings.ACTION_APPLICATION_DETAILS_SETTINGS,
                Uri.parse("package:$packageName"),
            ),
        )
    }

    override fun onSetMicServiceActive(active: Boolean) {
        ConnectionService.setMicActive(this, active)
    }

    override fun onCopyToPhoneClipboard(text: String) = copyToPhoneClipboard(text)

    override fun onSaveImage(item: ClipboardItem) = permissions.saveImage(item)

    override fun onOpenAttachment(path: String) = openChatAttachment(path)

    override fun onPostChatNotification(peerKey: String, peerName: String) =
        chatNotifier.post(peerKey, peerName)

    override fun onCancelChatNotification(peerName: String) = chatNotifier.cancel(peerName)

    override fun onApplySystemBars(dark: Boolean, workspace: Boolean, drawerOpen: Boolean) =
        applyThemeSystemBars(dark, workspace, drawerOpen)

    override fun onLockOrientation(orientation: Int) {
        requestedOrientation = orientation
    }

    override fun onTakePersistableUriPermission(uri: Uri) {
        runCatching {
            contentResolver.takePersistableUriPermission(
                uri,
                Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_WRITE_URI_PERMISSION,
            )
        }
    }

    override fun onToast(ok: Boolean, detail: String) = toastOnMain(ok, detail)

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
        cm.setPrimaryClip(ClipData.newPlainText("FennecTools", text))
    }

    /** 主线程 Toast（保存图片结果反馈；异常吞掉不影响流程）。 */
    private fun toastOnMain(ok: Boolean, detail: String) {
        runOnUiThread {
            Toast.makeText(this, if (ok) detail else detail, Toast.LENGTH_SHORT).show()
        }
    }

    // ---- 0.40.0 消息中心：附件打开 ----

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
        permissions.ensureNotificationPermission()
        permissions.ensureBluetoothPermission()
    }

    override fun onDestroy() {
        // session 托管在 Application，Activity 销毁不停止会话（IME/后台仍可用）
        super.onDestroy()
    }
}

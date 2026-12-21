package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import android.app.Application
import android.widget.Toast
import com.fennectools.core.designsystem.MiThemeMode
import com.fennectools.core.designsystem.MiThemeModeProvider
import com.fennectools.core.workspace.FolderThumbStore
import com.fennectools.core.workspace.TaskbarIconStore
import com.fennectools.core.workspace.TileBoardController
import com.fennectools.core.workspace.TileIconStore
import com.fennectools.core.protocol.InputEvent
import com.fennectools.core.protocol.ProtocolConsts

/**
 * 进程级托管：MainActivity 与 FennecToolsIme（IME 服务）同进程，共用一个 SessionController。
 */
class FennecToolsApp : Application(), MiThemeModeProvider {

    /** 外观模式转发（0.32.0 P6）：自研输入法经 [MiThemeModeProvider] 读取同一份偏好。 */
    override val themeMode: MiThemeMode
        get() = settingsStore.themeMode

    lateinit var session: SessionController
        private set
    lateinit var settingsStore: SettingsStore
        private set

    /** 0.37.0 局域网直连控制器（配对簿/LAN_INFO；P5 接自动连接）。 */
    lateinit var lan: LanController
        private set

    /** 触发音效播放器（0.15.0）：进程级单例，启动即预加载内置+自定义音效。 */
    lateinit var soundPlayer: SoundEffectPlayer
        private set

    /** 自定义图标仓库（0.16.0）：进程级单例，启动即后台预解码内置+自定义图标。 */
    lateinit var iconStore: IconStore
        private set

    /** 触发震动播放器（0.17.0）：进程级单例，启动即扫描内置+自定义震动模式。 */
    lateinit var vibrationPlayer: VibrationPlayer
        private set

    /** 任务栏图标仓库（0.24.0）：进程级单例，PC 图标 PNG 磁盘缓存（跨会话稳定）。 */
    lateinit var taskbarIcons: TaskbarIconStore
        private set

    /** 文件夹缩略图仓库（0.36.0）：进程级单例，thumbId PNG 磁盘缓存（文件变化即新键）。 */
    lateinit var folderThumbs: FolderThumbStore
        private set

    /** 磁贴图标/动态图片仓库（0.42.0）：iconId PNG 磁盘缓存（跨会话稳定）。 */
    lateinit var tileIcons: TileIconStore
        private set

    override fun onCreate() {
        super.onCreate()
        session = SessionController(this)
        settingsStore = SettingsStore(this)
        // 0.37.0：局域网直连（PC 在蓝牙会话内下发 LAN_INFO；配对码 → 设备令牌）
        lan = LanController(
            settingsStore,
            android.os.Handler(android.os.Looper.getMainLooper()),
            activeProvider = { session.listening.value || session.channel.value != null },
            context = this,
            linkListener = session.linkListener,
            isSessionActive = { session.hasActiveLink() },
            setBluetoothDefer = { until -> session.lanDeferUntil = until },
            log = { message -> session.addLog(message) },
            sendControl = { message -> session.sendControl(message) },
        )
        session.onLanInfo = { message -> lan.onLanInfo(message) }
        session.onTransportChanged = { kind -> lan.onTransportChanged(kind) }
        session.onActiveLinkLost = { kind -> lan.onActiveLinkLost(kind) }
        // P4：UDP 周期发现（首次 5 s，之后 60 s；仅在应用监听/已连接时执行）
        lan.startPeriodicDiscovery()
        // P5：启动局域网优先（已配对 + 自动连接开；蓝牙 defer 6 s）
        lan.startAutoConnect()
        // 0.30.0：剪贴板总开关由设置注入（关=丢弃 PC 推送，图片回 ACK 4）
        session.clipboard.enabledProvider = { settingsStore.clipboardEnabled }
        session.clipboard.localCaptureEnabledProvider = {
            settingsStore.clipboardLocalCaptureEnabled
        }
        settingsStore.clipboardSettingsChanged = {
            session.clipboard.refreshSyncEnabled()
        }
        // 0.31.0：快捷粘贴结果 Toast（控制器保证回调在主线程；Application context 可在页面外提示）
        session.clipboard.onPasteResult = { ok, message ->
            Toast.makeText(
                this,
                message,
                if (ok) Toast.LENGTH_SHORT else Toast.LENGTH_LONG,
            ).show()
        }
        soundPlayer = SoundEffectPlayer(this)
        iconStore = IconStore(this)
        vibrationPlayer = VibrationPlayer(this)
        taskbarIcons = TaskbarIconStore(this) { iconId ->
            // miss → 拉取（caps 门控防旧 PC 收未知帧；REQ 走通道队列非阻塞）
            if (session.peerCaps.value.taskbar) {
                session.channel.value?.send(InputEvent.TaskbarIconRequest(iconId))
            }
        }
        // 图标到货接线：SessionController 分帧累积到 FIN 后交付仓库落盘解码
        session.onTaskbarIcon = { iconId, png -> taskbarIcons.onIconReceived(iconId, png) }

        folderThumbs = FolderThumbStore(this) { thumbId ->
            if (session.peerCaps.value.folder) session.folder.requestThumb(thumbId)
        }
        session.onFolderThumb = { thumbId, png -> folderThumbs.onThumbReceived(thumbId, png) }
        session.folder.onActionResult = { action, result -> showFolderActionResult(action, result) }

        // 0.42.0 磁贴板：图标拉取 + 动作结果 Toast + 断线清失败集合
        tileIcons = TileIconStore(this) { iconId ->
            if (session.peerCaps.value.tiles) {
                session.channel.value?.send(InputEvent.TileIconRequest(iconId))
            }
        }
        session.onTileIcon = { iconId, png -> tileIcons.onIconReceived(iconId, png) }
        session.onTileIconError = { iconId -> tileIcons.onIconError(iconId) }
        session.onTileSessionReset = { tileIcons.clearFailures() }
        session.tile.onResult = { _, _, result ->
            TileBoardController.resultText(result)?.let { text ->
                Toast.makeText(this, text, Toast.LENGTH_LONG).show()
            }
        }
    }

    /** 文件夹动作结果 Toast（0.36.0；控制器回调保证主线程）。 */
    private fun showFolderActionResult(action: Int, result: Int) {
        val text = when (result) {
            ProtocolConsts.Folder.Result.OK -> when (action) {
                ProtocolConsts.Folder.Action.DOWNLOAD -> "开始下载到手机（进度见文件页/文件夹弹层）"
                ProtocolConsts.Folder.Action.REVEAL -> "已在 PC 资源管理器中定位"
                ProtocolConsts.Folder.Action.OPEN_FOLDER -> "已在 PC 上打开文件夹"
                else -> "已在 PC 上打开"
            }
            ProtocolConsts.Folder.Result.NOT_FOUND -> "文件已不存在"
            ProtocolConsts.Folder.Result.DENIED -> "PC 拒绝访问（路径越界或可执行文件被禁）"
            ProtocolConsts.Folder.Result.FAILED -> "操作失败"
            ProtocolConsts.Folder.Result.BUSY -> "PC 正在传输其他文件，请稍后重试"
            ProtocolConsts.Folder.Result.UNSUPPORTED -> "不支持此操作"
            ProtocolConsts.Folder.Result.TOO_LARGE -> "文件过大"
            else -> "PC 未响应"
        }
        val ok = result == ProtocolConsts.Folder.Result.OK
        Toast.makeText(this, text, if (ok) Toast.LENGTH_SHORT else Toast.LENGTH_LONG).show()
    }
}

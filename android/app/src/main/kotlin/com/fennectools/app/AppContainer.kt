package com.fennectools.app

import android.content.Context
import android.os.Handler
import android.os.Looper
import android.widget.Toast
import com.fennectools.core.protocol.InputEvent
import com.fennectools.core.protocol.ProtocolConsts
import com.fennectools.core.workspace.FolderThumbStore
import com.fennectools.core.workspace.TaskbarIconStore
import com.fennectools.core.workspace.TileBoardController
import com.fennectools.core.workspace.TileIconStore

/**
 * Process-level composition root. Owns the session, settings, LAN controller and
 * the resource stores that live for the whole process; [FennecToolsApp] only
 * delegates to it so the wiring no longer lives in Application.onCreate.
 */
class AppContainer(context: Context) {
    private val appContext = context.applicationContext

    val session = SessionController(appContext)
    val settingsStore = SettingsStore(appContext)

    /** 0.37.0 局域网直连控制器（配对簿/LAN_INFO；P5 接自动连接）。 */
    val lan: LanController

    /** 触发音效播放器（0.15.0）：进程级单例，启动即预加载内置+自定义音效。 */
    val soundPlayer = SoundEffectPlayer(appContext)

    /** 自定义图标仓库（0.16.0）：进程级单例，启动即后台预解码内置+自定义图标。 */
    val iconStore = IconStore(appContext)

    /** 触发震动播放器（0.17.0）：进程级单例，启动即扫描内置+自定义震动模式。 */
    val vibrationPlayer = VibrationPlayer(appContext)

    /** 任务栏图标仓库（0.24.0）：进程级单例，PC 图标 PNG 磁盘缓存（跨会话稳定）。 */
    val taskbarIcons: TaskbarIconStore

    /** 文件夹缩略图仓库（0.36.0）：进程级单例，thumbId PNG 磁盘缓存（文件变化即新键）。 */
    val folderThumbs: FolderThumbStore

    /** 磁贴图标/动态图片仓库（0.42.0）：iconId PNG 磁盘缓存（跨会话稳定）。 */
    val tileIcons: TileIconStore

    init {
        lan = LanController(
            settingsStore,
            Handler(Looper.getMainLooper()),
            activeProvider = { session.listening.value || session.channel.value != null },
            context = appContext,
            linkListener = session.linkListener,
            isSessionActive = { session.hasActiveLink() },
            setBluetoothDefer = { until -> session.lanDeferUntil = until },
            log = { message -> session.addLog(message) },
            sendControl = { message -> session.sendControl(message) },
        )
        session.onLanInfo = { message -> lan.onLanInfo(message) }
        session.onTransportChanged = { kind -> lan.onTransportChanged(kind) }
        session.onActiveLinkLost = { kind -> lan.onActiveLinkLost(kind) }
        lan.startPeriodicDiscovery()
        lan.startAutoConnect()

        session.clipboard.enabledProvider = { settingsStore.clipboardEnabled }
        session.clipboard.localCaptureEnabledProvider = {
            settingsStore.clipboardLocalCaptureEnabled
        }
        settingsStore.clipboardSettingsChanged = {
            session.clipboard.refreshSyncEnabled()
        }
        session.clipboard.onPasteResult = { ok, message ->
            Toast.makeText(
                appContext,
                message,
                if (ok) Toast.LENGTH_SHORT else Toast.LENGTH_LONG,
            ).show()
        }

        taskbarIcons = TaskbarIconStore(appContext) { iconId ->
            if (session.peerCaps.value.taskbar) {
                session.channel.value?.send(InputEvent.TaskbarIconRequest(iconId))
            }
        }
        session.onTaskbarIcon = { iconId, png -> taskbarIcons.onIconReceived(iconId, png) }

        folderThumbs = FolderThumbStore(appContext) { thumbId ->
            if (session.peerCaps.value.folder) session.folder.requestThumb(thumbId)
        }
        session.onFolderThumb = { thumbId, png -> folderThumbs.onThumbReceived(thumbId, png) }
        session.folder.onActionResult = { action, result -> showFolderActionResult(action, result) }

        tileIcons = TileIconStore(appContext) { iconId ->
            if (session.peerCaps.value.tiles) {
                session.channel.value?.send(InputEvent.TileIconRequest(iconId))
            }
        }
        session.onTileIcon = { iconId, png -> tileIcons.onIconReceived(iconId, png) }
        session.onTileIconError = { iconId -> tileIcons.onIconError(iconId) }
        session.onTileSessionReset = { tileIcons.clearFailures() }
        session.tile.onResult = { _, _, result ->
            TileBoardController.resultText(result)?.let { text ->
                Toast.makeText(appContext, text, Toast.LENGTH_LONG).show()
            }
        }
    }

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
        Toast.makeText(appContext, text, if (ok) Toast.LENGTH_SHORT else Toast.LENGTH_LONG).show()
    }
}
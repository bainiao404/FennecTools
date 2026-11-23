package com.simpletouch.app

import android.app.Application
import com.simpletouch.protocol.InputEvent

/**
 * 进程级托管：MainActivity 与 SimpleTouchIme（IME 服务）同进程，共用一个 SessionController。
 */
class SimpleTouchApp : Application() {

    lateinit var session: SessionController
        private set
    lateinit var settingsStore: SettingsStore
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

    override fun onCreate() {
        super.onCreate()
        session = SessionController(this)
        settingsStore = SettingsStore(this)
        // 0.30.0：剪贴板总开关由设置注入（关=丢弃 PC 推送，图片回 ACK 4）
        session.clipboard.enabledProvider = { settingsStore.clipboardEnabled }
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
    }
}

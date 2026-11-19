package com.simpletouch.app

import android.app.Application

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

    override fun onCreate() {
        super.onCreate()
        session = SessionController(this)
        settingsStore = SettingsStore(this)
        soundPlayer = SoundEffectPlayer(this)
        iconStore = IconStore(this)
        vibrationPlayer = VibrationPlayer(this)
    }
}

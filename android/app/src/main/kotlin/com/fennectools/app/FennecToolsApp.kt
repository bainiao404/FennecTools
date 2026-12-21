package com.fennectools.app

import android.app.Application
import com.fennectools.core.designsystem.MiThemeMode
import com.fennectools.core.designsystem.MiThemeModeProvider
import com.fennectools.core.transport.KeyboardLinkPort
import com.fennectools.core.transport.KeyboardLinkProvider
import com.fennectools.core.workspace.FolderThumbStore
import com.fennectools.core.workspace.TaskbarIconStore
import com.fennectools.core.workspace.TileIconStore

/**
 * 进程级托管：MainActivity 与 FennecToolsIme（IME 服务）同进程，共用一个
 * [SessionController]。实际装配在 [AppContainer]，这里只保留稳定访问器。
 */
class FennecToolsApp : Application(), MiThemeModeProvider, KeyboardLinkProvider {

    lateinit var container: AppContainer
        private set

    override val themeMode: MiThemeMode
        get() = container.settingsStore.themeMode

    override val keyboardLink: KeyboardLinkPort
        get() = container.session.keyboardLink

    val session: SessionController get() = container.session
    val settingsStore: SettingsStore get() = container.settingsStore
    val lan: LanController get() = container.lan
    val soundPlayer: SoundEffectPlayer get() = container.soundPlayer
    val iconStore: IconStore get() = container.iconStore
    val vibrationPlayer: VibrationPlayer get() = container.vibrationPlayer
    val taskbarIcons: TaskbarIconStore get() = container.taskbarIcons
    val folderThumbs: FolderThumbStore get() = container.folderThumbs
    val tileIcons: TileIconStore get() = container.tileIcons

    override fun onCreate() {
        super.onCreate()
        container = AppContainer(this)
    }
}
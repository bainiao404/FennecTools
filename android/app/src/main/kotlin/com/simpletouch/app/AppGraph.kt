package com.simpletouch.app

import com.simpletouch.feature.workspace.FolderThumbStore
import com.simpletouch.feature.workspace.TaskbarIconStore
import com.simpletouch.feature.workspace.TileIconStore

/**
 * S4：应用服务图（进程级依赖的只读视图）。
 *
 * 页面 composable 只依赖本图，不再直接触碰 [SimpleTouchApp]；Activity 侧能力
 * （权限/通知/系统栏/媒体打开）经 [AppHost] 回调，二者共同替代 MainActivity 的
 * 隐式捕获。
 */
class AppGraph(
    val session: SessionController,
    val settings: SettingsStore,
    val lan: LanController,
    val soundPlayer: SoundEffectPlayer,
    val iconStore: IconStore,
    val vibrationPlayer: VibrationPlayer,
    val taskbarIcons: TaskbarIconStore,
    val folderThumbs: FolderThumbStore,
    val tileIcons: TileIconStore,
) {
    companion object {
        fun from(app: SimpleTouchApp): AppGraph = AppGraph(
            session = app.session,
            settings = app.settingsStore,
            lan = app.lan,
            soundPlayer = app.soundPlayer,
            iconStore = app.iconStore,
            vibrationPlayer = app.vibrationPlayer,
            taskbarIcons = app.taskbarIcons,
            folderThumbs = app.folderThumbs,
            tileIcons = app.tileIcons,
        )
    }
}
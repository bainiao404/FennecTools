package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import com.fennectools.core.workspace.FolderThumbStore
import com.fennectools.core.workspace.TaskbarIconStore
import com.fennectools.core.workspace.TileIconStore

/**
 * S4：应用服务图（进程级依赖的只读视图）。
 *
 * 页面 composable 只依赖本图，不再直接触碰 [FennecToolsApp]；Activity 侧能力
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
        fun from(app: FennecToolsApp): AppGraph = AppGraph(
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
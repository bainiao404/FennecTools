package com.fennectools.core.designsystem

import android.content.res.Configuration

/**
 * 应用外观模式（0.32.0 P6）。持久化键值 = [key]（`system` / `light` / `dark`）。
 *
 * 应用与自研输入法同进程：IME 不能依赖 app 模块的 SettingsStore，
 * 因此通过 [MiThemeModeProvider]（由 `FennecToolsApp` 实现）读取同一份偏好。
 */
enum class MiThemeMode {
    System,
    Light,
    Dark;

    /** settings.json 存储值（小写；缺失/未知一律回落 [System]）。 */
    val key: String
        get() = when (this) {
            System -> "system"
            Light -> "light"
            Dark -> "dark"
        }

    companion object {
        fun fromKey(key: String?): MiThemeMode = when (key?.trim()?.lowercase()) {
            "light" -> Light
            "dark" -> Dark
            else -> System
        }
    }
}

/**
 * 进程级主题模式提供者：`FennecToolsApp` 实现并转发 SettingsStore 的当前值，
 * 供 `FennecToolsIme` 等同进程非 Compose 消费方读取。
 */
interface MiThemeModeProvider {
    val themeMode: MiThemeMode
}

/** 解析最终是否深色：手动模式优先，[System] 才跟随系统。 */
fun MiThemeMode.resolveDark(systemDark: Boolean): Boolean = when (this) {
    MiThemeMode.System -> systemDark
    MiThemeMode.Light -> false
    MiThemeMode.Dark -> true
}

/** 当前资源配置是否系统深色（IME 等非 Compose 场景使用；Compose 用 isSystemInDarkTheme）。 */
fun Configuration.isSystemDarkMode(): Boolean =
    (uiMode and Configuration.UI_MODE_NIGHT_MASK) == Configuration.UI_MODE_NIGHT_YES
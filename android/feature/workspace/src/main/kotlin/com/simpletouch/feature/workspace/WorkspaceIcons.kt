package com.simpletouch.feature.workspace

import androidx.annotation.DrawableRes

/**
 * 图标标识前缀（0.16.0）：与 [ButtonWidget.icon] 标识协议对应（声明见 ButtonWidget 注释），
 * 同 SoundEffectPlayer 的 sound 标识协议同构——`builtin:<名>` 内置矢量、`file:<文件名>`
 * app 层 IconStore 导入图片。
 */
const val BUILTIN_ICON_PREFIX = "builtin:"
const val FILE_ICON_PREFIX = "file:"

/** 内置图标定义条目：[name]=标识名（`builtin:<name>`）、[label]=中文显示名、[res]=矢量资源。 */
data class BuiltinIconDef(val name: String, val label: String, @DrawableRes val res: Int)

/**
 * 内置图标目录（0.16.0）：14 款 Material 矢量图标（res/drawable，白色填充、渲染侧着色），
 * 覆盖全部 11 个预置快捷键语义（音量三键/播放暂停/上一曲下一曲/刷新 F5/关闭 Esc/桌面 Win+D）
 * + 通用款（键盘[翻页]/电源/星标/截屏）。自定义图片由 app 层 IconStore 提供（`file:` 域），
 * 本目录只管 `builtin:` 域；app 模块引用 [ALL] 拼接图标列表。
 */
object BuiltinIcons {

    val ALL = listOf(
        BuiltinIconDef("volume_up", "音量+", R.drawable.ic_wk_volume_up),
        BuiltinIconDef("volume_down", "音量−", R.drawable.ic_wk_volume_down),
        BuiltinIconDef("volume_off", "静音", R.drawable.ic_wk_volume_off),
        BuiltinIconDef("play", "播放", R.drawable.ic_wk_play),
        BuiltinIconDef("pause", "暂停", R.drawable.ic_wk_pause),
        BuiltinIconDef("prev", "上一曲", R.drawable.ic_wk_prev),
        BuiltinIconDef("next", "下一曲", R.drawable.ic_wk_next),
        BuiltinIconDef("refresh", "刷新", R.drawable.ic_wk_refresh),
        BuiltinIconDef("close", "关闭", R.drawable.ic_wk_close),
        BuiltinIconDef("desktop", "桌面", R.drawable.ic_wk_desktop),
        BuiltinIconDef("keyboard", "键盘", R.drawable.ic_wk_keyboard),
        BuiltinIconDef("power", "电源", R.drawable.ic_wk_power),
        BuiltinIconDef("star", "星标", R.drawable.ic_wk_star),
        BuiltinIconDef("camera", "截屏", R.drawable.ic_wk_camera),
    )

    private val byName = ALL.associateBy { it.name }

    /** 图标标识（`builtin:<名>`）→ 定义；非 builtin 域/未知名返回 null（渲染侧回退文字标签）。 */
    fun byId(id: String): BuiltinIconDef? =
        if (id.startsWith(BUILTIN_ICON_PREFIX)) byName[id.removePrefix(BUILTIN_ICON_PREFIX)] else null

    /** 全量内置条目标识（app 层 IconStore 拼图标列表用，顺序与 [ALL] 一致）。 */
    val IDS: List<String> = ALL.map { BUILTIN_ICON_PREFIX + it.name }
}

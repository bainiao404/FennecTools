package com.fennectools.core.designsystem

import androidx.annotation.DrawableRes
import androidx.compose.material3.Icon
import androidx.compose.material3.LocalContentColor
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.res.painterResource

/**
 * 设计系统图标资源目录（`res/drawable/ic_mi_*.xml`，24dp，Material 官方 path data）。
 * 与既有 14 款 `ic_wk_*` 同源做法；不引入 material-icons-extended（0.16.0 决策）。
 */
object MiIcons {
    @DrawableRes val Menu: Int = R.drawable.ic_mi_menu
    @DrawableRes val Link: Int = R.drawable.ic_mi_link
    @DrawableRes val Touch: Int = R.drawable.ic_mi_touch
    @DrawableRes val Text: Int = R.drawable.ic_mi_text
    @DrawableRes val Folder: Int = R.drawable.ic_mi_folder
    @DrawableRes val Audio: Int = R.drawable.ic_mi_audio
    @DrawableRes val Clipboard: Int = R.drawable.ic_mi_clipboard
    @DrawableRes val Settings: Int = R.drawable.ic_mi_settings
    @DrawableRes val ChevronDown: Int = R.drawable.ic_mi_chevron_down
    @DrawableRes val ChevronRight: Int = R.drawable.ic_mi_chevron_right
    @DrawableRes val Plus: Int = R.drawable.ic_mi_plus
    @DrawableRes val Close: Int = R.drawable.ic_mi_close
    // P5.6 画布对齐参考稿：编辑按钮 / 工具栏保存勾
    @DrawableRes val Edit: Int = R.drawable.ic_mi_edit
    @DrawableRes val Check: Int = R.drawable.ic_mi_check

    // P2 屏内补图（连接页/设置页）
    @DrawableRes val Monitor: Int = R.drawable.ic_mi_monitor
    @DrawableRes val Shield: Int = R.drawable.ic_mi_shield
    @DrawableRes val Power: Int = R.drawable.ic_mi_power
    @DrawableRes val Gauge: Int = R.drawable.ic_mi_gauge
    @DrawableRes val Rotate: Int = R.drawable.ic_mi_rotate
    @DrawableRes val Scroll: Int = R.drawable.ic_mi_scroll
    @DrawableRes val Note: Int = R.drawable.ic_mi_note
    @DrawableRes val VolUp: Int = R.drawable.ic_mi_vol_up
    @DrawableRes val Vibration: Int = R.drawable.ic_mi_vibration
    @DrawableRes val Tune: Int = R.drawable.ic_mi_tune
    @DrawableRes val Info: Int = R.drawable.ic_mi_info
    @DrawableRes val Mic: Int = R.drawable.ic_mi_mic
    // P6：外观/深色模式
    @DrawableRes val Moon: Int = R.drawable.ic_mi_moon

    // P3 屏内补图（剪贴板/文本/文件/音频）
    @DrawableRes val Image: Int = R.drawable.ic_mi_image
    @DrawableRes val Doc: Int = R.drawable.ic_mi_doc
    @DrawableRes val Send: Int = R.drawable.ic_mi_send
    @DrawableRes val Download: Int = R.drawable.ic_mi_download
    @DrawableRes val Trash: Int = R.drawable.ic_mi_trash
    @DrawableRes val Tablet: Int = R.drawable.ic_mi_tablet
    @DrawableRes val Play: Int = R.drawable.ic_mi_play
    @DrawableRes val Pause: Int = R.drawable.ic_mi_pause
    // 0.40.0 消息中心
    @DrawableRes val Chat: Int = R.drawable.ic_mi_chat
    @DrawableRes val ArrowLeft: Int = R.drawable.ic_mi_arrow_left
    // 0.46.0 消息页：搜索/更多/失败/重试/双勾
    @DrawableRes val Search: Int = R.drawable.ic_mi_search
    @DrawableRes val More: Int = R.drawable.ic_mi_more
    @DrawableRes val Alert: Int = R.drawable.ic_mi_alert
    @DrawableRes val Refresh: Int = R.drawable.ic_mi_refresh
    @DrawableRes val Checks: Int = R.drawable.ic_mi_checks
}

/**
 * 统一图标渲染：默认继承 [LocalContentColor]（与 Material Icon 一致），
 * 语义色由调用方显式传入（如 [MiTokens.IconText]），组件不套背景方块。
 */
@Composable
fun MiIcon(
    @DrawableRes icon: Int,
    contentDescription: String? = null,
    modifier: Modifier = Modifier,
    tint: Color = LocalContentColor.current,
) {
    Icon(
        painter = painterResource(id = icon),
        contentDescription = contentDescription,
        modifier = modifier,
        tint = tint,
    )
}
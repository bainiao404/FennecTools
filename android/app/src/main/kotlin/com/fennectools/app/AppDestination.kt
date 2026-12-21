package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import androidx.compose.ui.graphics.Color
import com.fennectools.core.designsystem.MiIcons
import com.fennectools.core.designsystem.MiTokens

/**
 * S4：全局页面目的地（替代 MainActivity 内的字符串路由）。
 * [requiresConnection] 用于断线回落连接页；[id] 保留给测试/持久化映射。
 */
enum class AppDestination(
    val id: String,
    val title: String,
    val icon: Int,
    val tint: Color,
    val requiresConnection: Boolean,
) {
    CONNECTION("connection", "连接", MiIcons.Link, MiTokens.IconAccent, requiresConnection = false),
    TOUCHPAD("touchpad", "触摸板", MiIcons.Touch, MiTokens.IconAccent, requiresConnection = true),
    TEXT("text", "文本", MiIcons.Text, MiTokens.IconText, requiresConnection = true),
    MESSAGES("messages", "消息", MiIcons.Chat, MiTokens.IconAccent, requiresConnection = false),
    SYNC("sync", "同步", MiIcons.Rotate, MiTokens.IconAccent, requiresConnection = false),
    AUDIO("audio", "音频", MiIcons.Audio, MiTokens.IconAudio, requiresConnection = true),
    CLIPBOARD("clipboard", "剪贴板", MiIcons.Clipboard, MiTokens.IconClip, requiresConnection = false),
    SETTINGS("settings", "设置", MiIcons.Settings, MiTokens.Text3, requiresConnection = false),
    ;

    companion object {
        fun fromId(id: String?): AppDestination =
            entries.firstOrNull { it.id == id } ?: CONNECTION
    }
}
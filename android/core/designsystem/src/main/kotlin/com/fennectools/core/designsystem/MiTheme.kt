package com.fennectools.core.designsystem

import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Shapes
import androidx.compose.material3.Typography
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.Immutable
import androidx.compose.runtime.ReadOnlyComposable
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

/**
 * M3 色板之外的扩展语义色（§3.1 令牌表）。
 * 通过 [MiExt] 读取；不要在这些值上再叠 `MaterialTheme` 的默认色。
 *
 * [track] 是滑杆/开关/进度条的 14%（深色 16%）中性底轨——固定值 [MiTokens.Track]
 * 只适用于浅色，深色主题必须走 [MiExt.track]。
 */
@Immutable
data class MiExtendedColors(
    val success: Color,
    val successSolid: Color,
    val warn: Color,
    val textTertiary: Color,
    val divider: Color,
    val track: Color,
)

private val MiLightExtended = MiExtendedColors(
    success = MiTokens.Ok,
    successSolid = MiTokens.OkSolid,
    warn = MiTokens.Warn,
    textTertiary = MiTokens.Text3,
    divider = MiTokens.Divider,
    track = MiTokens.Track,
)

private val MiDarkExtended = MiExtendedColors(
    success = MiTokens.Ok,
    successSolid = MiTokens.OkSolid,
    warn = MiTokens.Warn,
    textTertiary = MiTokens.DarkText3,
    divider = MiTokens.DarkDivider,
    track = MiTokens.DarkTrack,
)

val LocalMiColors = staticCompositionLocalOf { MiLightExtended }

/** 扩展色的便捷读取入口：`MiExt.success` / `MiExt.textTertiary` / `MiExt.divider`。 */
val MiExt: MiExtendedColors
    @Composable
    @ReadOnlyComposable
    get() = LocalMiColors.current

/**
 * 浅色 MIUI 令牌映射。未列出的 M3 槽位保持 Material 默认值；
 * 已列出的 surfaceContainer* 系列全部改为本套中性灰，避免 M3 基线紫灰泄漏到抽屉/弹层。
 */
private val MiLightScheme = lightColorScheme(
    primary = MiTokens.Accent,
    onPrimary = Color.White,
    primaryContainer = MiTokens.AccentTint,
    onPrimaryContainer = MiTokens.Accent,
    secondary = MiTokens.Accent,
    onSecondary = Color.White,
    secondaryContainer = MiTokens.AccentTint,
    onSecondaryContainer = MiTokens.Accent,
    tertiary = MiTokens.IconAudio,
    onTertiary = Color.White,
    tertiaryContainer = MiTokens.IconAudio.copy(alpha = 0.12f),
    onTertiaryContainer = MiTokens.IconAudio,
    error = MiTokens.Danger,
    onError = Color.White,
    errorContainer = MiTokens.DangerTint,
    onErrorContainer = MiTokens.Danger,
    background = MiTokens.Bg,
    onBackground = MiTokens.Text1,
    surface = MiTokens.Card,
    onSurface = MiTokens.Text1,
    surfaceVariant = MiTokens.Card2,
    onSurfaceVariant = MiTokens.Text2,
    surfaceTint = Color.Transparent, // 卡片保持纯白：MIUI 不用 M3 高程着色
    surfaceDim = MiTokens.BgDeep,
    surfaceBright = MiTokens.Card,
    surfaceContainerLowest = MiTokens.Card,
    surfaceContainerLow = MiTokens.Card,
    surfaceContainer = MiTokens.Card2,
    surfaceContainerHigh = MiTokens.Card2,
    surfaceContainerHighest = MiTokens.BgDeep,
    inverseSurface = MiTokens.CanvasCard,
    inverseOnSurface = Color.White,
    inversePrimary = MiTokens.Accent,
    outline = MiTokens.Divider,
    outlineVariant = MiTokens.Divider,
    scrim = MiTokens.Scrim,
)

private val MiDarkScheme = darkColorScheme(
    primary = MiTokens.Accent,
    onPrimary = Color.White,
    primaryContainer = MiTokens.Accent.copy(alpha = 0.18f),
    onPrimaryContainer = MiTokens.AccentLight,
    secondary = MiTokens.Accent,
    onSecondary = Color.White,
    secondaryContainer = MiTokens.Accent.copy(alpha = 0.18f),
    onSecondaryContainer = MiTokens.AccentLight,
    tertiary = MiTokens.IconAudio,
    onTertiary = Color.White,
    tertiaryContainer = MiTokens.IconAudio.copy(alpha = 0.18f),
    onTertiaryContainer = MiTokens.IconAudio,
    error = MiTokens.Danger,
    onError = Color.White,
    errorContainer = MiTokens.Danger.copy(alpha = 0.18f),
    onErrorContainer = MiTokens.Danger,
    background = MiTokens.DarkBg,
    onBackground = MiTokens.DarkText1,
    surface = MiTokens.DarkCard,
    onSurface = MiTokens.DarkText1,
    surfaceVariant = MiTokens.DarkCard2,
    onSurfaceVariant = MiTokens.DarkText2,
    surfaceTint = Color.Transparent, // 深色卡片也不做 M3 高程着色
    surfaceDim = MiTokens.DarkBgDeep,
    surfaceBright = MiTokens.DarkCard2,
    surfaceContainerLowest = MiTokens.DarkCard,
    surfaceContainerLow = MiTokens.DarkCard,
    surfaceContainer = MiTokens.DarkCard2,
    surfaceContainerHigh = MiTokens.DarkCard2,
    surfaceContainerHighest = MiTokens.DarkBgDeep,
    inverseSurface = MiTokens.Bg,
    inverseOnSurface = MiTokens.Text1,
    inversePrimary = MiTokens.AccentStrong,
    outline = MiTokens.DarkDivider,
    outlineVariant = MiTokens.DarkDivider,
    scrim = MiTokens.DarkScrim,
)

private val MiShapes = Shapes(
    extraSmall = RoundedCornerShape(10.dp),
    small = RoundedCornerShape(MiDimens.RInner),
    medium = RoundedCornerShape(MiDimens.RRow),
    large = RoundedCornerShape(MiDimens.RCard),
    extraLarge = RoundedCornerShape(MiDimens.RSheet),
)

/**
 * 字号体系（§3.3）。只覆写字号/字重/行高，**不写死 color**
 * （参考 0.29.0 PC `TabItem.Foreground` 泄漏先例）。
 */
private val MiTypography = Typography(
    headlineMedium = TextStyle(
        fontFamily = FontFamily.Default,
        fontWeight = FontWeight.Bold,
        fontSize = 26.sp,
        lineHeight = 32.sp,
    ),
    titleMedium = TextStyle(
        fontFamily = FontFamily.Default,
        fontWeight = FontWeight.SemiBold,
        fontSize = 18.sp,
        lineHeight = 24.sp,
    ),
    titleSmall = TextStyle(
        fontFamily = FontFamily.Default,
        fontWeight = FontWeight.SemiBold,
        fontSize = 16.sp,
        lineHeight = 22.sp,
    ),
    bodyMedium = TextStyle(
        fontFamily = FontFamily.Default,
        fontWeight = FontWeight.Normal,
        fontSize = 15.sp,
        lineHeight = 21.sp,
    ),
    bodySmall = TextStyle(
        fontFamily = FontFamily.Default,
        fontWeight = FontWeight.Normal,
        fontSize = 13.sp,
        lineHeight = 18.sp,
    ),
    labelSmall = TextStyle(
        fontFamily = FontFamily.Default,
        fontWeight = FontWeight.Normal,
        fontSize = 12.sp,
        lineHeight = 16.sp,
    ),
)

/**
 * 全局 MIUI 主题入口（0.32.0 P6 接入深色）。
 *
 * 用法：`setContent { MiTheme(darkTheme = ...) { ... } }`。替换裸 `MaterialTheme {}`
 * 即可获得 MIUI 色板/圆角/字号，并可通过 [MiExt] 读取扩展语义色；MiTheme 同时提供画布
 * 色板（[MiCanvasTheme]），浅色外观下画布组件直接拿到浅色色板。
 *
 * @param darkTheme 深色主题（P6）：由 `MiThemeMode`（跟随系统/浅色/深色）在
 *   `MainActivity` 解析后传入；0.34.0 起画布域（[MiCanvasTheme]）通过
 *   [LocalMiDarkTheme] 跟随同一外观，浅色模式下渲染浅色画布。
 */
@Composable
fun MiTheme(
    darkTheme: Boolean = false,
    content: @Composable () -> Unit,
) {
    MaterialTheme(
        colorScheme = if (darkTheme) MiDarkScheme else MiLightScheme,
        shapes = MiShapes,
        typography = MiTypography,
    ) {
        CompositionLocalProvider(
            LocalMiColors provides if (darkTheme) MiDarkExtended else MiLightExtended,
            LocalMiDarkTheme provides darkTheme,
        ) {
            // 0.34.0：画布域同源提供色板（浅色外观=浅色画布）；独立使用 WorkspaceScreen 的
            // 场景仍由它内部的 MiCanvasTheme 兜底（默认深色基线）
            MiCanvasTheme(dark = darkTheme, content = content)
        }
    }
}
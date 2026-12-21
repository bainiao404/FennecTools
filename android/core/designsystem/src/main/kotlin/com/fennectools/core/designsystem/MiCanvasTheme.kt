package com.fennectools.core.designsystem

import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.Immutable
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.graphics.Color

/**
 * 工作台画布局部色板（0.32.0 P5.5；0.34.0 起随应用外观提供深/浅两套）。
 *
 * 画布仍与 MaterialTheme 隔离——应用其余页面/弹层走 MIUI 浅/深色主题，画布用本文件
 * 的局部色板；只是画布自身不再恒定深色：浅色外观下切到 [MiCanvasColors.of] 的浅色色板，
 * 深色外观下保持深色色板（与 0.32.0 逐字段一致）。
 *
 * - 组件取色一律读 [LocalCanvasColors]，不再读 MaterialTheme 的 primary/surfaceVariant
 * - MaterialTheme 仅保留给字体（typography）/形状（shapes）
 * - 组件在画布之外（picker 预览、属性面板）同样在 provider 作用域内 → 预览跟随当前
 *   画布主题（浅色外观=浅色缩略卡，深色外观=深色缩略卡）
 *
 * 色值分组：核心画布色 + 每类组件的完整色组。组件里不再散落 `Color.White.copy(alpha=...)`，
 * 浅色模式的黑色低透明度叠加全部收敛到本文件的浅色色板。
 */
@Immutable
data class MiCanvasChromeColors(
    /** Action 填充面渐变（上→下）。 */
    val fillTop: Color,
    val fillBottom: Color,
    /** 灰显/禁用面（平面填充）。 */
    val fillDim: Color,
    /** 默认 1dp 描边；选中态由 Accent 覆盖。 */
    val stroke: Color,
)

@Immutable
data class MiCanvasKnobColors(
    val metalHi: Color,
    val metalLo: Color,
    val bodyEdge: Color,
    val innerRing: Color,
    val ring: Color,
    val ringDim: Color,
    val centerDot: Color,
    val centerDotDim: Color,
    val disabledTop: Color,
    val disabledBottom: Color,
)

@Immutable
data class MiCanvasWheelColors(
    val bodyHi: Color,
    val bodyMid: Color,
    val bodyLo: Color,
    val tick: Color,
    val tickDim: Color,
    val border: Color,
    val edgeTop: Color,
    val edgeBottom: Color,
    val disabledTop: Color,
    val disabledBottom: Color,
)

@Immutable
data class MiCanvasJoystickColors(
    val disc: Color,
    val discDim: Color,
    val ring: Color,
    val ringDim: Color,
    val arrow: Color,
    val arrowDim: Color,
    val hubHi: Color,
    val hubLo: Color,
    val hubHiDim: Color,
    val hubLoDim: Color,
    val hubEdge: Color,
    val hubEdgeDim: Color,
    val hubHighlight: Color,
)

@Immutable
data class MiCanvasTouchpadColors(
    val body: Color,
    val shadowTop: Color,
    val dot: Color,
    val bracket: Color,
    /** 浅色机身需要 1dp 描边定义边界；深色为 Transparent（保持 0.20.1 原观感）。 */
    val border: Color,
)

@Immutable
data class MiCanvasColors(
    val dark: Boolean = true,
    // 核心画布
    val bg: Color = MiTokens.CanvasBg,
    val card: Color = MiTokens.CanvasCard,
    val cardHi: Color = MiTokens.CanvasCardHi,
    val line: Color = MiTokens.CanvasLine,
    val lineStrong: Color = MiTokens.CanvasLineStrong,
    val text: Color = MiTokens.CanvasText,
    val textDim: Color = MiTokens.CanvasTextDim,
    val glass: Color = MiTokens.CanvasGlass,
    val glassStrong: Color = MiTokens.CanvasGlassStrong,
    val glassPill: Color = MiTokens.CanvasGlassPill,
    val grid: Color = MiTokens.CanvasGrid,
    val placeholder: Color = MiTokens.CanvasPlaceholder,
    val accent: Color = MiTokens.Accent,
    // 组件色组
    val chrome: MiCanvasChromeColors = MiCanvasChromeColors(
        fillTop = Color(0x13FFFFFF),
        fillBottom = Color(0x09FFFFFF),
        fillDim = Color(0x08FFFFFF),
        stroke = Color(0x17FFFFFF),
    ),
    val knob: MiCanvasKnobColors = MiCanvasKnobColors(
        metalHi = MiTokens.CanvasMetalHi,
        metalLo = MiTokens.CanvasMetalLo,
        bodyEdge = Color(0x1FFFFFFF),
        innerRing = Color(0x0FFFFFFF),
        ring = Color(0x38FFFFFF),
        ringDim = Color(0x1AFFFFFF),
        centerDot = Color(0xE6FFFFFF),
        centerDotDim = Color(0x80FFFFFF),
        disabledTop = Color(0x0FFFFFFF),
        disabledBottom = Color(0x05FFFFFF),
    ),
    val wheel: MiCanvasWheelColors = MiCanvasWheelColors(
        bodyHi = MiTokens.CanvasWheelHi,
        bodyMid = MiTokens.CanvasWheelMid,
        bodyLo = MiTokens.CanvasWheelLo,
        tick = Color(0xD9FFFFFF),
        tickDim = Color(0x99FFFFFF),
        border = Color(0x1AFFFFFF),
        edgeTop = Color(0x17FFFFFF),
        edgeBottom = Color(0x80000000),
        disabledTop = Color(0x0FFFFFFF),
        disabledBottom = Color(0x05FFFFFF),
    ),
    val joystick: MiCanvasJoystickColors = MiCanvasJoystickColors(
        disc = Color(0x8C212226),
        discDim = Color(0x47212226),
        ring = Color(0x1FFFFFFF),
        ringDim = Color(0x0FFFFFFF),
        arrow = Color(0x99FFFFFF),
        arrowDim = Color(0x4DFFFFFF),
        hubHi = Color(0xFF34363C),
        hubLo = Color(0xFF212227),
        hubHiDim = Color(0x1AFFFFFF),
        hubLoDim = Color(0x0AFFFFFF),
        hubEdge = Color(0x29FFFFFF),
        hubEdgeDim = Color(0x14FFFFFF),
        hubHighlight = Color(0x38FFFFFF),
    ),
    val touchpad: MiCanvasTouchpadColors = MiCanvasTouchpadColors(
        body = MiTokens.CanvasCard,
        shadowTop = Color(0x47000000),
        dot = Color(0x1AFFFFFF),
        bracket = Color(0x61FFFFFF),
        border = Color.Transparent,
    ),
) {
    companion object {
        /** 按应用外观选择画布色板（纯函数，JVM 单测可直接断言）。 */
        fun of(dark: Boolean): MiCanvasColors = if (dark) DarkPalette else LightPalette
    }
}

/** 深色画布：与 0.32.0 P5.5/P5.6/P5.7 逐字段一致（回归基线）。 */
private val DarkPalette = MiCanvasColors()

/** 浅色画布：白玻璃 / 浅金属拟物（0.34.0）。 */
private val LightPalette = MiCanvasColors(
    dark = false,
    bg = MiTokens.CanvasBgLight,
    card = MiTokens.CanvasCardLight,
    cardHi = MiTokens.CanvasCardHiLight,
    line = MiTokens.CanvasLineLight,
    lineStrong = MiTokens.CanvasLineStrongLight,
    text = MiTokens.CanvasTextLight,
    textDim = MiTokens.CanvasTextDimLight,
    glass = MiTokens.CanvasGlassLight,
    glassStrong = MiTokens.CanvasGlassStrongLight,
    glassPill = MiTokens.CanvasGlassPillLight,
    grid = MiTokens.CanvasGridLight,
    placeholder = MiTokens.CanvasPlaceholderLight,
    chrome = MiCanvasChromeColors(
        fillTop = MiTokens.CanvasButtonFillTopLight,
        fillBottom = MiTokens.CanvasButtonFillBottomLight,
        fillDim = MiTokens.CanvasButtonFillDimLight,
        stroke = MiTokens.CanvasButtonStrokeLight,
    ),
    knob = MiCanvasKnobColors(
        metalHi = MiTokens.CanvasKnobMetalHiLight,
        metalLo = MiTokens.CanvasKnobMetalLoLight,
        bodyEdge = MiTokens.CanvasKnobBodyEdgeLight,
        innerRing = MiTokens.CanvasKnobInnerRingLight,
        ring = MiTokens.CanvasKnobRingLight,
        ringDim = MiTokens.CanvasKnobRingDimLight,
        centerDot = MiTokens.CanvasKnobCenterDotLight,
        centerDotDim = MiTokens.CanvasKnobCenterDotDimLight,
        disabledTop = MiTokens.CanvasKnobDisabledTopLight,
        disabledBottom = MiTokens.CanvasKnobDisabledBottomLight,
    ),
    wheel = MiCanvasWheelColors(
        bodyHi = MiTokens.CanvasWheelHiLight,
        bodyMid = MiTokens.CanvasWheelMidLight,
        bodyLo = MiTokens.CanvasWheelLoLight,
        tick = MiTokens.CanvasWheelTickLight,
        tickDim = MiTokens.CanvasWheelTickDimLight,
        border = MiTokens.CanvasWheelBorderLight,
        edgeTop = MiTokens.CanvasWheelEdgeTopLight,
        edgeBottom = MiTokens.CanvasWheelEdgeBottomLight,
        disabledTop = MiTokens.CanvasWheelDisabledTopLight,
        disabledBottom = MiTokens.CanvasWheelDisabledBottomLight,
    ),
    joystick = MiCanvasJoystickColors(
        disc = MiTokens.CanvasJoystickDiscLight,
        discDim = MiTokens.CanvasJoystickDiscDimLight,
        ring = MiTokens.CanvasJoystickRingLight,
        ringDim = MiTokens.CanvasJoystickRingDimLight,
        arrow = MiTokens.CanvasJoystickArrowLight,
        arrowDim = MiTokens.CanvasJoystickArrowDimLight,
        hubHi = MiTokens.CanvasJoystickHubHiLight,
        hubLo = MiTokens.CanvasJoystickHubLoLight,
        hubHiDim = MiTokens.CanvasJoystickHubHiDimLight,
        hubLoDim = MiTokens.CanvasJoystickHubLoDimLight,
        hubEdge = MiTokens.CanvasJoystickHubEdgeLight,
        hubEdgeDim = MiTokens.CanvasJoystickHubEdgeDimLight,
        hubHighlight = MiTokens.CanvasJoystickHubHighlightLight,
    ),
    touchpad = MiCanvasTouchpadColors(
        body = MiTokens.CanvasTouchpadBodyLight,
        shadowTop = MiTokens.CanvasTouchpadShadowLight,
        dot = MiTokens.CanvasTouchpadDotLight,
        bracket = MiTokens.CanvasTouchpadBracketLight,
        border = MiTokens.CanvasTouchpadBorderLight,
    ),
)

/**
 * 当前应用外观是否为深色（由 [MiTheme] 提供）。画布域默认值故意保持 `true`：
 * 独立组合的 androidTest / 预览未经过 MiTheme 时仍渲染原来的深色画布，避免存量测试
 * 观感漂移；App 内由 MiTheme 传入解析后的 `darkTheme`。
 */
val LocalMiDarkTheme = staticCompositionLocalOf { true }

val LocalCanvasColors = staticCompositionLocalOf { DarkPalette }

/**
 * 工作台画布局部主题：只提供色板，不改 MaterialTheme。
 *
 * @param dark 省略时跟随 [LocalMiDarkTheme]（App 内即当前外观模式）。
 */
@Composable
fun MiCanvasTheme(
    dark: Boolean = LocalMiDarkTheme.current,
    content: @Composable () -> Unit,
) {
    CompositionLocalProvider(
        LocalCanvasColors provides MiCanvasColors.of(dark),
        content = content,
    )
}
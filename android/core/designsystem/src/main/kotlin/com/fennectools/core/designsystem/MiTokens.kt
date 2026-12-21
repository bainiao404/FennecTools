package com.fennectools.core.designsystem

import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.dp

/**
 * 0.32.0 MIUI 改版设计令牌唯一来源（对应参考稿 `design/ui-mockup/src/tokens.css`）。
 *
 * 约束：
 * - 本对象只放**值**，不依赖任何 Composable；主题映射见 [MiTheme]。
 * - 工作台画布色分深/浅两套（[CanvasBg]/[CanvasBgLight] 等），0.34.0 起由
 *   [MiCanvasTheme] 按应用外观选择，不在业务代码里按主题硬编码。
 * - 新色值先加到这里，再由主题/组件消费，不要在业务代码里硬编码。
 */
object MiTokens {
    // 强调色（MIUI 蓝 · 实心色块反馈）
    val Accent = Color(0xFF3482FF)
    val AccentStrong = Color(0xFF1C66E8)
    val AccentLight = Color(0xFF6FA4FF) // 抽屉品牌头渐变亮端
    val AccentTint = Color(0x1A3482FF) // 10%

    // 语义色
    val Ok = Color(0xFF35C759)
    val OkSolid = Color(0xFF2ECC5C)
    val OkTint = Color(0x2435C759) // 14%
    val Warn = Color(0xFFFF9F0A)
    val WarnTint = Color(0x29FF9F0A) // 16%
    val Danger = Color(0xFFFF3B30)
    val DangerTint = Color(0x1FFF3B30) // 12%

    // 浅色主题表面
    val Bg = Color(0xFFF3F4F7)
    val BgDeep = Color(0xFFEBEEF3)
    val Card = Color(0xFFFFFFFF)
    val Card2 = Color(0xFFF6F7FA)
    val Track = Color(0x2417181C) // 14%
    val Text1 = Color(0xEB17181C) // 0.92
    val Text2 = Color(0x8C17181C) // 0.55
    val Text3 = Color(0x5717181C) // 0.34
    val Divider = Color(0x1217181C) // 0.07
    val Glass = Color(0xCCFFFFFF) // 0.80
    val Scrim = Color(0x590A0C10) // 0.35

    // 深色主题表面（P6，对应参考稿 tokens.css `.dark`）
    val DarkBg = Color(0xFF101114)
    val DarkBgDeep = Color(0xFF0C0D10)
    val DarkCard = Color(0xFF1D1F24)
    val DarkCard2 = Color(0xFF26282E)
    val DarkTrack = Color(0x29FFFFFF) // 白 16%
    val DarkText1 = Color(0xEBFFFFFF) // 0.92
    val DarkText2 = Color(0x8CFFFFFF) // 0.55
    val DarkText3 = Color(0x57FFFFFF) // 0.34
    val DarkDivider = Color(0x14FFFFFF) // 白 0.08
    val DarkGlass = Color(0xCC181A1F) // 0.80
    val DarkScrim = Color(0x8C000000) // 黑 0.55

    // 工作台画布深色（0.34.0 起随应用外观切换；对应参考稿 tokens.css 的 --canvas-*）
    val CanvasBg = Color(0xFF17181C)
    val CanvasCard = Color(0xFF212226)
    val CanvasCardHi = Color(0xFF2A2C31) // 旋钮金属盘亮端 / 摇杆 hub
    val CanvasLine = Color(0x14FFFFFF) // 白 8%：网格/卡片描边
    val CanvasLineStrong = Color(0x4DFFFFFF) // 白 30%：选中前边框/固定项虚线
    val CanvasText = Color(0xDBFFFFFF) // 白 86%：主文字/图标
    val CanvasTextDim = Color(0x73FFFFFF) // 白 45%：辅助文字/刻度/未选点
    val CanvasGlass = Color(0xC71C1D22) // 78%：工具栏
    val CanvasGlassStrong = Color(0xB8141519) // 72%：任务栏 dock
    val CanvasGlassPill = Color(0x991C1D22) // 60%：页点 pill
    val CanvasGrid = Color(0x0DFFFFFF) // 白 5%：编辑网格
    val CanvasPlaceholder = Color(0xCC2A2C31) // 任务栏占位圆底（80%）

    // 画布组件金属/圆柱面（参考稿 canvas component 渐变）
    val CanvasMetalHi = Color(0xFF33353B) // 旋钮盘亮端
    val CanvasMetalLo = Color(0xFF1E1F23) // 旋钮盘暗端
    val CanvasWheelHi = Color(0xFF2D2F35) // 滚轮圆柱高光侧
    val CanvasWheelMid = Color(0xFF202226) // 滚轮圆柱中间调
    val CanvasWheelLo = Color(0xFF26282D) // 滚轮圆柱反光侧

    // ---- 工作台画布浅色（0.34.0：画布跟随应用浅色外观）----
    val CanvasBgLight = Color(0xFFF1F3F7)
    val CanvasCardLight = Color(0xFFFFFFFF)
    val CanvasCardHiLight = Color(0xFFF7F8FB)
    val CanvasLineLight = Color(0x1A17181C) // 黑 10%
    val CanvasLineStrongLight = Color(0x4D17181C) // 黑 30%
    val CanvasTextLight = Color(0xE017181C) // 黑 88%
    val CanvasTextDimLight = Color(0x7317181C) // 黑 45%
    val CanvasGlassLight = Color(0xC7FFFFFF) // 白 78%
    val CanvasGlassStrongLight = Color(0xB8FFFFFF) // 白 72%
    val CanvasGlassPillLight = Color(0xCCFFFFFF) // 白 80%
    val CanvasGridLight = Color(0x0D17181C) // 黑 5%
    val CanvasPlaceholderLight = Color(0xFFE9EDF3)

    // 浅色组件面（0.34.0：白玻璃 / 浅金属拟物）
    val CanvasButtonFillTopLight = Color(0xF2FFFFFF) // 95%
    val CanvasButtonFillBottomLight = Color(0xC7FFFFFF) // 78%
    val CanvasButtonFillDimLight = Color(0x0A17181C) // 黑 4%
    val CanvasButtonStrokeLight = Color(0x1417181C) // 黑 8%
    val CanvasKnobMetalHiLight = Color(0xFFFFFFFF)
    val CanvasKnobMetalLoLight = Color(0xFFE2E6EE)
    val CanvasKnobBodyEdgeLight = Color(0x1F17181C) // 黑 12%
    val CanvasKnobInnerRingLight = Color(0x0F17181C) // 黑 6%
    val CanvasKnobRingLight = Color(0x3317181C) // 黑 20%
    val CanvasKnobRingDimLight = Color(0x1A17181C) // 黑 10%
    val CanvasKnobCenterDotLight = Color(0xE617181C) // 黑 90%
    val CanvasKnobCenterDotDimLight = Color(0x8017181C) // 黑 50%
    val CanvasKnobDisabledTopLight = Color(0x0F17181C) // 黑 6%
    val CanvasKnobDisabledBottomLight = Color(0x0517181C) // 黑 2%
    val CanvasWheelHiLight = Color(0xFFFFFFFF)
    val CanvasWheelMidLight = Color(0xFFF2F4F8)
    val CanvasWheelLoLight = Color(0xFFE6EAF1)
    val CanvasWheelTickLight = Color(0xD917181C) // 黑 85%
    val CanvasWheelTickDimLight = Color(0x9917181C) // 黑 60%
    val CanvasWheelBorderLight = Color(0x1A17181C) // 黑 10%
    val CanvasWheelEdgeTopLight = Color(0x0F000000) // 黑 6%：顶部内阴影
    val CanvasWheelEdgeBottomLight = Color(0xB3FFFFFF) // 白 70%：底部受光
    val CanvasWheelDisabledTopLight = Color(0x0F17181C)
    val CanvasWheelDisabledBottomLight = Color(0x0517181C)
    val CanvasJoystickDiscLight = Color(0xB3FFFFFF) // 白 70%
    val CanvasJoystickDiscDimLight = Color(0x0F17181C) // 黑 6%
    val CanvasJoystickRingLight = Color(0x1F17181C) // 黑 12%
    val CanvasJoystickRingDimLight = Color(0x0F17181C) // 黑 6%
    val CanvasJoystickArrowLight = Color(0x9917181C) // 黑 60%
    val CanvasJoystickArrowDimLight = Color(0x4D17181C) // 黑 30%
    val CanvasJoystickHubHiLight = Color(0xFFFFFFFF)
    val CanvasJoystickHubLoLight = Color(0xFFE6EAF1)
    val CanvasJoystickHubHiDimLight = Color(0xFFF5F6F9)
    val CanvasJoystickHubLoDimLight = Color(0xFFE9EDF3)
    val CanvasJoystickHubEdgeLight = Color(0x1F17181C) // 黑 12%
    val CanvasJoystickHubEdgeDimLight = Color(0x0F17181C) // 黑 6%
    val CanvasJoystickHubHighlightLight = Color(0xE6FFFFFF) // 白 90%
    val CanvasTouchpadBodyLight = Color(0xFFFFFFFF)
    val CanvasTouchpadShadowLight = Color(0x1A000000) // 黑 10%
    val CanvasTouchpadDotLight = Color(0x1217181C) // 黑 7%
    val CanvasTouchpadBracketLight = Color(0x4D17181C) // 黑 30%
    val CanvasTouchpadBorderLight = Color(0x1417181C) // 黑 8%

    // 图标语义色（彩色图标、无背景容器）
    val IconAccent = Accent
    val IconText = Color(0xFFA66BFF)
    val IconFile = Color(0xFFFF9500)
    val IconAudio = Color(0xFF00C2B2)
    val IconClip = Ok
    val IconVibe = Color(0xFFFF5C8A)
    val IconNeutral = Text3
}

/**
 * 间距 / 圆角常量（§3.3）。M3 [androidx.compose.material3.Shapes] 槽位映射见 [MiTheme]；
 * 这里额外提供页面与组件排布的直接取值，避免业务层散落魔法数。
 */
object MiDimens {
    // 圆角
    val RCard = 22.dp
    val RSheet = 26.dp
    val RRow = 16.dp
    val RInner = 12.dp

    // 间距
    val PageHorizontal = 20.dp
    val PageTop = 6.dp
    val PageBottom = 30.dp
    val CardPadding = 18.dp
    val CardGap = 14.dp
    val GroupGap = 18.dp
    val RowHorizontal = 18.dp
    val RowVertical = 13.dp
    val RowMinHeight = 54.dp
}
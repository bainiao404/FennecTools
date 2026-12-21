package com.fennectools.feature.workspace

import com.fennectools.core.workspace.*

import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.composed
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.painter.BitmapPainter
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.fennectools.core.designsystem.LocalCanvasColors

/**
 * 按钮面内容色（0.32.0 P5.5 深色玻璃化）：填充面由 [buttonChrome] 画白 7.5%→3.5% 渐变，
 * 这里只返回文字/图标色——启用=CanvasText、灰显=CanvasTextDim。WorkspaceButton 与
 * picker 预览共用（防视觉漂移；D5 已确认预览跟随深色面）。
 */
@Composable
internal fun buttonFaceColors(filled: Boolean): Pair<Color, Color> {
    val canvas = LocalCanvasColors.current
    return Color.Transparent to if (filled) canvas.text else canvas.textDim
}

/**
 * 按钮外观修饰（形状裁剪+玻璃底+描边+选中强调色描边）：胶囊/方角二选
 * （[ButtonShape]），WorkspaceButton 与 picker 预览共用（防视觉漂移）。
 * 深色画布=白 7.5%→3.5% 垂直渐变 + 白 9% 1dp 描边；浅色画布=白 95%→78% 渐变 +
 * 黑 8% 描边（色值见 [com.fennectools.core.designsystem.MiCanvasColors.chrome]）；
 * 灰显=低对比平面；选中=1dp Accent 边 + 外扩 7dp 虚线框（1.6dp）。
 */
internal fun Modifier.buttonChrome(shape: String, filled: Boolean, selected: Boolean): Modifier = composed {
    val shapeDef = if (shape == ButtonShape.RECT) {
        RoundedCornerShape(12.dp)
    } else {
        RoundedCornerShape(percent = 50)
    }
    val canvas = LocalCanvasColors.current
    val bg: Brush = if (filled) {
        Brush.verticalGradient(listOf(canvas.chrome.fillTop, canvas.chrome.fillBottom))
    } else {
        SolidColor(canvas.chrome.fillDim)
    }
    this
        .shadow(elevation = 2.dp, shape = shapeDef, clip = false)
        .then(
            if (selected) {
                Modifier.canvasSelectionFrame(shape = shapeDef, inset = 7.dp)
            } else {
                Modifier
            }
        )
        .clip(shapeDef)
        // 基底层：保证同一外观放在弹层（picker 预览）里也有画布底色衬底，
        // 浅色预览=浅色底/深色预览=深色底；画布上基色与背景相同=无缝
        .background(canvas.bg, shapeDef)
        .background(bg, shapeDef)
        .border(
            width = 1.dp,
            color = if (selected) canvas.accent else canvas.chrome.stroke,
            shape = shapeDef,
        )
}

/**
 * 点按语义组件渲染（预置/自定义/文本，0.18.0 自 WorkspaceScreen 抽出独立文件）：
 * 胶囊/方角形状 + 灰显配色 + 图标替代文字标签（0.16.0）。触发发送与文本弹层唤出
 * 由 WorkspaceScreen 经 [onClick] 注入，本组件只管视觉与命中。
 */
@OptIn(ExperimentalFoundationApi::class)
@Composable
internal fun WorkspaceButton(
    widget: Action,
    canvasW: Float,
    canvasH: Float,
    label: String,
    editing: Boolean,
    selected: Boolean,
    enabled: Boolean,
    resolveCustomIcon: ((String) -> ImageBitmap?)?,
    onSelect: () -> Unit,
    onClick: () -> Unit,
    onLongClick: (() -> Unit)?,
    onDrag: (androidx.compose.ui.geometry.Offset) -> Unit,
) {
    val canvas = LocalCanvasColors.current
    val contentColor = buttonFaceColors(editing || enabled).second
    // 手柄 ABXY 四面键标签着 Xbox 惯例色（0.21.0）；禁用态回灰显色，其余键不受影响
    // 0.34.0：浅色画布用加深变体，避免黄/绿字在白按钮上对比不足
    val faceColor = if (editing || enabled) {
        (widget.trigger as? HotkeyBinding.Gamepad)?.let { gamepadFaceColor(it.buttonId, canvas.dark) }
    } else {
        null
    }
    val labelColor = faceColor ?: contentColor
    // 内置矢量图标用强调色（参考稿）；灰显跟随文字降级色
    val builtinIconTint = if (editing || enabled) canvas.accent else contentColor
    val density = LocalDensity.current
    val widthDp = with(density) { (widget.rect.w * canvasW).toDp() }
    val heightDp = with(density) { (widget.rect.h * canvasH).toDp() }
    Box(
        modifier = Modifier
            .canvasNode(
                widget = widget,
                canvasW = canvasW,
                canvasH = canvasH,
                editing = editing,
                enabled = enabled,
                onSelect = onSelect,
                onDrag = onDrag,
                onClick = onClick,
                // 0.35.0 顺带接线：0.19.0「自定义键长按编辑」参数此前未传导（CanvasNode 新增 onLongClick）
                onLongClick = onLongClick,
            )
            .buttonChrome(widget.shape, filled = editing || enabled, selected = selected),
        contentAlignment = Alignment.Center,
    ) {
        val labelText: @Composable () -> Unit = {
            Text(
                label,
                style = MaterialTheme.typography.bodyMedium.copy(fontWeight = FontWeight.SemiBold),
                color = labelColor,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
        }
        when (val icon = widget.icon) {
            null -> labelText()
            else -> {
                // 图标替代文字标签（0.16.0）：内置矢量随主题色着色（灰显自动跟随）、导入图片
                // 原样显示（灰显半透明）；尺寸=短边×0.6；标识无效/位图未就绪回退文字标签
                val iconSize = minOf(widthDp, heightDp) * ICON_SIZE_FRACTION
                val builtinDef = BuiltinIcons.byRef(icon)
                val bitmap = resolveCustomIcon?.invoke(icon.toTag())
                when {
                    builtinDef != null -> Icon(
                        painter = painterResource(builtinDef.res),
                        contentDescription = null,
                        tint = builtinIconTint,
                        modifier = Modifier.size(iconSize),
                    )
                    bitmap != null -> Image(
                        painter = BitmapPainter(bitmap),
                        contentDescription = null,
                        modifier = Modifier
                            .size(iconSize)
                            .alpha(if (editing || enabled) 1f else 0.5f),
                    )
                    else -> labelText()
                }
            }
        }
    }
}

/** 图标占组件短边的比例（0.16.0：图标替代文字标签的渲染尺寸）。 */
private const val ICON_SIZE_FRACTION = 0.6f

/**
 * ABXY 四面键 Xbox 惯例色（画布标签着色，0.21.0）；其余手柄键返回 null=默认主题色。
 * 深色画布用高饱和亮色；浅色画布用加深变体（白底可读性）。
 */
private fun gamepadFaceColor(buttonId: Int, dark: Boolean): Color? = when (buttonId) {
    com.fennectools.core.protocol.ProtocolConsts.GamepadButton.A ->
        if (dark) Color(0xFF43B02A) else Color(0xFF2E7D32)
    com.fennectools.core.protocol.ProtocolConsts.GamepadButton.B ->
        if (dark) Color(0xFFE23636) else Color(0xFFC62828)
    com.fennectools.core.protocol.ProtocolConsts.GamepadButton.X ->
        if (dark) Color(0xFF2E9BE0) else Color(0xFF1565C0)
    com.fennectools.core.protocol.ProtocolConsts.GamepadButton.Y ->
        if (dark) Color(0xFFE8B23A) else Color(0xFF8A6D00)
    else -> null
}

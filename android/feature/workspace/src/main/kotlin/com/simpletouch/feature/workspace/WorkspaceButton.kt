package com.simpletouch.feature.workspace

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
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.painter.BitmapPainter
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp

/**
 * 按钮面配色（填充色, 内容色）对：编辑态/启用=primary 系，禁用灰显=surfaceVariant 系。
 * WorkspaceButton 与 picker 预览共用（防视觉漂移）。
 */
@Composable
internal fun buttonFaceColors(filled: Boolean): Pair<Color, Color> =
    if (filled) {
        MaterialTheme.colorScheme.primary to MaterialTheme.colorScheme.onPrimary
    } else {
        MaterialTheme.colorScheme.surfaceVariant to MaterialTheme.colorScheme.onSurfaceVariant
    }

/**
 * 按钮外观修饰（形状裁剪+底色+选中描边）：胶囊/方角二选（[ButtonShape]），WorkspaceButton
 * 与 picker 预览共用（防视觉漂移）。
 */
internal fun Modifier.buttonChrome(shape: String, filled: Boolean, selected: Boolean): Modifier = composed {
    val shapeDef = if (shape == ButtonShape.RECT) {
        RoundedCornerShape(10.dp)
    } else {
        RoundedCornerShape(percent = 50)
    }
    val bg = buttonFaceColors(filled).first
    this
        .clip(shapeDef)
        .background(bg)
        .border(
            width = 2.dp,
            color = if (selected) MaterialTheme.colorScheme.tertiary else Color.Transparent,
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
    val contentColor = buttonFaceColors(editing || enabled).second
    // 手柄 ABXY 四面键标签着 Xbox 惯例色（0.21.0）；禁用态回灰显色，其余键不受影响
    val faceColor = if (editing || enabled) {
        (widget.trigger as? HotkeyBinding.Gamepad)?.let { gamepadFaceColor(it.buttonId) }
    } else {
        null
    }
    val labelColor = faceColor ?: contentColor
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
            )
            .buttonChrome(widget.shape, filled = editing || enabled, selected = selected),
        contentAlignment = Alignment.Center,
    ) {
        val labelText: @Composable () -> Unit = {
            Text(
                label,
                style = MaterialTheme.typography.bodyMedium,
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
                        tint = contentColor,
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

/** ABXY 四面键 Xbox 惯例色（画布标签着色，0.21.0）；其余手柄键返回 null=默认主题色。 */
private fun gamepadFaceColor(buttonId: Int): Color? = when (buttonId) {
    com.simpletouch.protocol.ProtocolConsts.GamepadButton.A -> Color(0xFF43B02A)
    com.simpletouch.protocol.ProtocolConsts.GamepadButton.B -> Color(0xFFE23636)
    com.simpletouch.protocol.ProtocolConsts.GamepadButton.X -> Color(0xFF2E9BE0)
    com.simpletouch.protocol.ProtocolConsts.GamepadButton.Y -> Color(0xFFE8B23A)
    else -> null
}

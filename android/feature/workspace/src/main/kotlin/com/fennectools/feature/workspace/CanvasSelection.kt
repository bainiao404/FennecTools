package com.fennectools.feature.workspace

import com.fennectools.core.workspace.*

import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawWithContent
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Outline
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.PathEffect
import androidx.compose.ui.graphics.Shape
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.drawscope.translate
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import com.fennectools.core.designsystem.MiTokens

/**
 * 编辑态选中外框（0.32.0 P5.6 对齐参考稿）：**1.6dp Accent 虚线框，落在组件边界之外**
 * （参考稿 CanvasButton `inset:-7px`、Knob/Joystick `inset:-3px`、Wheel `inset:-6px`）。
 *
 * 实现要点：
 * - `drawWithContent` 先画内容、后画外框；外框路径按 [inset] 向外扩张并平移回来，
 *   因此不会被组件自身的 clip 裁掉（本 modifier 须放在 clip 之前）。
 * - 形状由调用方传入（胶囊/圆角方/触摸板圆角），路径由 [Shape.createOutline] 生成，
 *   避免手写 Path 在多形状下漂移。
 * - 仅视觉装饰，不参与命中测试（pointerInput 仍在组件自身）。
 */
internal fun Modifier.canvasSelectionFrame(
    shape: Shape,
    inset: Dp = 3.dp,
    color: Color = MiTokens.Accent,
    width: Dp = 1.6.dp,
    dashOn: Dp = 4.dp,
    dashOff: Dp = 3.dp,
): Modifier = drawWithContent {
    drawContent()
    val insetPx = inset.toPx()
    val outline = shape.createOutline(
        size = Size(size.width + insetPx * 2f, size.height + insetPx * 2f),
        layoutDirection = layoutDirection,
        density = this,
    )
    val path = when (outline) {
        is Outline.Rounded -> Path().apply { addRoundRect(outline.roundRect) }
        is Outline.Rectangle -> Path().apply { addRect(outline.rect) }
        is Outline.Generic -> Path().apply { addPath(outline.path) }
    }
    translate(left = -insetPx, top = -insetPx) {
        drawPath(
            path = path,
            color = color,
            style = Stroke(
                width = width.toPx(),
                pathEffect = PathEffect.dashPathEffect(
                    floatArrayOf(dashOn.toPx(), dashOff.toPx()),
                ),
            ),
        )
    }
}
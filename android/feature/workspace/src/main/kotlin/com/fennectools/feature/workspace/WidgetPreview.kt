package com.fennectools.feature.workspace

import com.fennectools.core.workspace.*

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.fennectools.core.designsystem.LocalCanvasColors
import com.fennectools.core.designsystem.MiIcon
import com.fennectools.core.designsystem.MiIcons

/**
 * 「添加组件」picker 预览卡迷你视觉（0.19.0）：与画布真实组件**同源渲染**——
 * 调 [WorkspaceButton]/[KnobWidget]/[WheelWidget]/[JoystickWidget] 抽出的同一套
 * 绘制函数（buttonChrome/drawKnobFace/drawWheelFace/drawJoystickFace），添加前
 * 所见即所得，防视觉漂移。预览为纯视觉（无手势层），静态展示运行态观感。
 */

/** 预览视觉统一边长（旋钮/摇杆圆盘、滚轮条带高度）。 */
internal val WIDGET_PREVIEW_SIZE: Dp = 56.dp

/** 滚轮预览条带宽度（纵向长条）。 */
internal val WIDGET_PREVIEW_WHEEL_WIDTH: Dp = 32.dp

/** 点按组件预览（与画布 [WorkspaceButton] 同源外观：胶囊+primary 底）。 */
@Composable
internal fun ButtonPreviewVisual(label: String, modifier: Modifier = Modifier) {
    val contentColor = buttonFaceColors(filled = true).second
    Box(
        modifier = modifier.buttonChrome(shape = ButtonShape.PILL, filled = true, selected = false),
        contentAlignment = Alignment.Center,
    ) {
        Text(label, style = MaterialTheme.typography.bodyMedium, color = contentColor, maxLines = 1)
    }
}

/**
 * 触摸板预览（可移除后经 picker 恢复）：拟物面示意——同画布触摸板色板的机身/描边
 * + 点阵（不做手势层，纯视觉）。
 */
@Composable
internal fun TouchpadPreviewVisual(modifier: Modifier = Modifier) {
    val tp = LocalCanvasColors.current.touchpad
    val shape = RoundedCornerShape(10.dp)
    Box(
        modifier = modifier
            .clip(shape)
            .background(tp.body)
            .border(1.dp, tp.border, shape)
            .drawBehind {
                val step = 10.dp.toPx()
                val radius = 0.7.dp.toPx()
                var y = step
                while (y < size.height) {
                    var x = step
                    while (x < size.width) {
                        drawCircle(tp.dot, radius, Offset(x, y))
                        x += step
                    }
                    y += step
                }
            },
    )
}

/** 旋钮预览（静态指针指向左上 -60°，与画布 [KnobWidget] 同源绘制）。 */
@Composable
internal fun KnobPreviewVisual(modifier: Modifier = Modifier) {
    val canvas = LocalCanvasColors.current
    val bodyBrush = Brush.linearGradient(listOf(canvas.knob.metalHi, canvas.knob.metalLo))
    Box(
        modifier = modifier.drawBehind {
            drawKnobFace(
                displayAngle = -60f,
                bodyBrush = bodyBrush,
                pointerColor = canvas.accent,
                ringColor = canvas.knob.ring,
                centerDotColor = canvas.knob.centerDot,
                bodyEdge = canvas.knob.bodyEdge,
                innerRing = canvas.knob.innerRing,
            )
        },
    )
}

/** 滚轮预览（纵向条带、静止 0 刻度位，与画布 [WheelWidget] 同源绘制）。 */
@Composable
internal fun WheelPreviewVisual(modifier: Modifier = Modifier) {
    val canvas = LocalCanvasColors.current
    val bodyBrush = Brush.horizontalGradient(
        listOf(canvas.wheel.bodyHi, canvas.wheel.bodyMid, canvas.wheel.bodyLo)
    )
    Box(
        modifier = modifier.drawBehind {
            drawWheelFace(
                orientation = WheelOrientation.VERTICAL,
                stepDp = WheelConfig.DEFAULT_STEP_DP,
                displaySteps = 0f,
                bodyBrush = bodyBrush,
                tickColor = canvas.wheel.tick,
                centerColor = canvas.accent,
                borderColor = canvas.wheel.border,
                edgeTopColor = canvas.wheel.edgeTop,
                edgeBottomColor = canvas.wheel.edgeBottom,
            )
        },
    )
}

/** 摇杆预览（回中静止态，与画布 [JoystickWidget] 同源绘制）。 */
@Composable
internal fun JoystickPreviewVisual(modifier: Modifier = Modifier) {
    // 调色板在组合作用域读取（drawBehind 非 Composable 上下文，经验 #42）
    val canvas = LocalCanvasColors.current
    val j = canvas.joystick
    val palette = JoystickPalette(
        disc = j.disc,
        ring = j.ring,
        arrowIdle = j.arrow,
        arrowLit = canvas.accent,
        hubHi = j.hubHi,
        hubLo = j.hubLo,
        hubEdge = j.hubEdge,
        hubHighlightIdle = j.hubHighlight,
        hubHighlightLit = canvas.accent.copy(alpha = 0.9f),
        dot = canvas.accent.copy(alpha = 0.9f),
    )
    Box(
        modifier = modifier.drawBehind {
            drawJoystickFace(
                palette = palette,
                centerBinding = null,
                zone = JoystickZone.CENTER,
                gestureActive = false,
                displayDot = Offset.Zero,
            )
        },
    )
}

/** 任务栏预览（0.24.0：图标 dock 条示意——4 占位圆+指示条；0.25.0 首格示意堆叠计数角标）。 */
@Composable
internal fun TaskbarPreviewVisual(modifier: Modifier = Modifier) {
    val canvas = LocalCanvasColors.current
    val baseColor = canvas.textDim
    val indicatorOn = canvas.accent
    val shape = RoundedCornerShape(10.dp)
    Row(
        modifier = modifier
            .clip(shape)
            .background(canvas.bg)
            .background(canvas.glassStrong)
            .border(1.dp, canvas.line, shape)
            .padding(horizontal = 8.dp, vertical = 2.dp),
        horizontalArrangement = Arrangement.spacedBy(6.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        repeat(4) { index ->
            Column(
                horizontalAlignment = Alignment.CenterHorizontally,
                verticalArrangement = Arrangement.spacedBy(2.dp),
            ) {
                Box(contentAlignment = Alignment.Center) {
                    Box(
                        modifier = Modifier
                            .size(16.dp)
                            .clip(CircleShape)
                            .background(baseColor.copy(alpha = 0.5f)),
                    )
                    if (index == 1) {
                        // 堆叠示意：第二格右上角计数角标
                        Box(
                            modifier = Modifier
                                .align(Alignment.TopEnd)
                                .size(8.dp)
                                .clip(CircleShape)
                                .background(canvas.accent),
                            contentAlignment = Alignment.Center,
                        ) {
                            Text(
                                "2",
                                style = MaterialTheme.typography.labelSmall.copy(fontSize = 6.sp),
                                color = Color.White,
                                maxLines = 1,
                            )
                        }
                    }
                }
                Box(
                    modifier = Modifier
                        .size(width = 12.dp, height = 2.dp)
                        .clip(RoundedCornerShape(1.dp))
                        .background(indicatorOn.copy(alpha = if (index == 0) 0.95f else 0.35f)),
                )
            }
        }
    }
}

/** 剪贴板预览（0.35.0；0.38.0 内嵌列表示意——表头 + 两条假行，与画布同源外观）。 */
@Composable
internal fun ClipboardPreviewVisual(modifier: Modifier = Modifier) {
    val canvas = LocalCanvasColors.current
    Column(
        modifier = modifier
            .buttonChrome(shape = ButtonShape.RECT, filled = true, selected = false)
            .padding(horizontal = 6.dp, vertical = 3.dp),
        verticalArrangement = Arrangement.spacedBy(3.dp),
    ) {
        Text(
            "剪贴板 · 3 条",
            style = MaterialTheme.typography.labelSmall.copy(fontSize = 8.sp),
            color = canvas.textDim,
            maxLines = 1,
        )
        listOf("文本内容预览…", "图片 514×274").forEachIndexed { index, preview ->
            Row(
                horizontalArrangement = Arrangement.spacedBy(4.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Box(
                    modifier = Modifier
                        .size(10.dp)
                        .clip(RoundedCornerShape(3.dp))
                        .background(canvas.line.copy(alpha = 0.4f)),
                    contentAlignment = Alignment.Center,
                ) {
                    MiIcon(
                        icon = if (index == 0) MiIcons.Text else MiIcons.Image,
                        contentDescription = null,
                        modifier = Modifier.size(7.dp),
                        tint = canvas.textDim,
                    )
                }
                Text(
                    preview,
                    style = MaterialTheme.typography.labelSmall.copy(fontSize = 8.sp),
                    color = canvas.text,
                    maxLines = 1,
                )
            }
        }
    }
}

/** 文件夹预览（0.36.0：文件夹磁贴条示意——3 个文件夹图标+名称，与 dock 模式同源外观）。 */
@Composable
internal fun FolderPreviewVisual(modifier: Modifier = Modifier) {
    val canvas = LocalCanvasColors.current
    val shape = RoundedCornerShape(10.dp)
    Row(
        modifier = modifier
            .clip(shape)
            .background(canvas.bg)
            .background(canvas.glassStrong)
            .border(1.dp, canvas.line, shape)
            .padding(horizontal = 8.dp, vertical = 3.dp),
        horizontalArrangement = Arrangement.spacedBy(12.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        listOf("项目", "下载", "素材").forEachIndexed { index, name ->
            Column(horizontalAlignment = Alignment.CenterHorizontally) {
                MiIcon(
                    icon = MiIcons.Folder,
                    contentDescription = null,
                    modifier = Modifier.size(15.dp),
                    tint = if (index == 0) canvas.accent else canvas.textDim,
                )
                Text(
                    name,
                    style = MaterialTheme.typography.labelSmall.copy(fontSize = 7.sp),
                    color = canvas.textDim,
                    maxLines = 1,
                )
            }
        }
    }
}

/** 磁贴板预览（0.42.0/0.47.0）：2×2 彩色磁贴 + 一块 C 混合动态玻璃示意。 */
@Composable
internal fun TileBoardPreviewVisual(modifier: Modifier = Modifier) {
    val canvas = LocalCanvasColors.current
    val shape = RoundedCornerShape(10.dp)
    val colors = listOf(
        Color(0xFF0078D4),
        Color(0xFF8764B8),
        Color(0xFF00B294),
    )
    Box(
        modifier = modifier
            .clip(shape)
            .background(canvas.bg)
            .background(canvas.glassStrong)
            .border(1.dp, canvas.line, shape)
            .padding(horizontal = 8.dp, vertical = 4.dp),
        contentAlignment = Alignment.Center,
    ) {
        Column(verticalArrangement = Arrangement.spacedBy(3.dp)) {
            Row(horizontalArrangement = Arrangement.spacedBy(3.dp)) {
                Box(Modifier.size(13.dp).clip(RoundedCornerShape(2.dp)).background(colors[0]))
                Box(Modifier.size(13.dp).clip(RoundedCornerShape(2.dp)).background(colors[1]))
            }
            Row(horizontalArrangement = Arrangement.spacedBy(3.dp)) {
                Box(Modifier.size(13.dp).clip(RoundedCornerShape(2.dp)).background(colors[2]))
                Box(
                    Modifier
                        .size(13.dp)
                        .clip(RoundedCornerShape(2.dp))
                        .background(canvas.cardHi)
                        .border(
                            1.dp,
                            Color(0x33FFFFFF),
                            RoundedCornerShape(2.dp),
                        ),
                )
            }
        }
    }
}

/** 属性面板板选择缩略图（0.47）：按真实 row/col/span 绘制，颜色与运行态同源。 */
@Composable
internal fun TileBoardMiniPreview(summary: TileBoardSummary, modifier: Modifier = Modifier) {
    val canvas = LocalCanvasColors.current
    val shape = RoundedCornerShape(6.dp)
    val columns = summary.columns.coerceIn(2, 6)
    val rows = summary.previewTiles
        .maxOfOrNull { it.row + it.spanH }
        ?.coerceAtLeast(4)
        ?: 4
    Canvas(
        modifier = modifier
            .clip(shape)
            .background(canvas.bg)
            .border(1.dp, canvas.line, shape)
            .padding(3.dp),
    ) {
        val gap = 2.dp.toPx()
        val cellWidth = (size.width - gap * (columns - 1)) / columns
        val cellHeight = (size.height - gap * (rows - 1)) / rows
        if (cellWidth <= 0f || cellHeight <= 0f) return@Canvas
        for (row in 0 until rows) {
            for (col in 0 until columns) {
                drawRoundRect(
                    color = canvas.line.copy(alpha = 0.07f),
                    topLeft = Offset(col * (cellWidth + gap), row * (cellHeight + gap)),
                    size = Size(cellWidth, cellHeight),
                    cornerRadius = CornerRadius(1.2.dp.toPx()),
                )
            }
        }
        summary.previewTiles.forEach { tile ->
            drawRoundRect(
                color = Color(tile.colorArgb),
                topLeft = Offset(
                    tile.col * (cellWidth + gap),
                    tile.row * (cellHeight + gap),
                ),
                size = Size(
                    cellWidth * tile.spanW + gap * (tile.spanW - 1),
                    cellHeight * tile.spanH + gap * (tile.spanH - 1),
                ),
                cornerRadius = CornerRadius(2.2.dp.toPx()),
            )
        }
    }
}

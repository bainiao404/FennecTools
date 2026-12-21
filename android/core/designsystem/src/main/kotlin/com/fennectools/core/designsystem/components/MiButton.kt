package com.fennectools.core.designsystem.components

import androidx.annotation.DrawableRes
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

/**
 * 按钮层级（§3.4 三条硬性规则）：
 * - [Primary] / [Danger]：实心饱和色块（蓝 / 红）
 * - [Outline]：描边蓝（次级并列操作）
 * - [Text] / [GhostDanger]：纯色文字链接（蓝 / 红），不加背景
 */
enum class MiButtonKind { Primary, Outline, Danger, Text, GhostDanger }

@Composable
fun MiButton(
    text: String,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    kind: MiButtonKind = MiButtonKind.Primary,
    @DrawableRes iconRes: Int? = null,
    enabled: Boolean = true,
    /** 紧凑规格（0.32.0 P5.6 画布顶栏「编辑布局」）：padding 16×8 / 13sp / 15dp 图标。 */
    compact: Boolean = false,
) {
    val accent = MaterialTheme.colorScheme.primary
    val danger = MaterialTheme.colorScheme.error

    val containerColor = when (kind) {
        MiButtonKind.Primary -> accent
        MiButtonKind.Danger -> danger
        MiButtonKind.Outline -> MaterialTheme.colorScheme.surface
        MiButtonKind.Text, MiButtonKind.GhostDanger -> Color.Transparent
    }
    val contentColor = when (kind) {
        MiButtonKind.Primary, MiButtonKind.Danger -> Color.White
        MiButtonKind.Outline, MiButtonKind.Text -> accent
        MiButtonKind.GhostDanger -> danger
    }
    val border = if (kind == MiButtonKind.Outline) {
        BorderStroke(1.5.dp, if (enabled) accent else accent.copy(alpha = 0.38f))
    } else {
        null
    }
    val contentPadding = if (compact) {
        PaddingValues(horizontal = 16.dp, vertical = 8.dp)
    } else {
        when (kind) {
            MiButtonKind.Primary -> PaddingValues(horizontal = 26.dp, vertical = 12.dp)
            MiButtonKind.Outline -> PaddingValues(horizontal = 22.dp, vertical = 10.dp)
            MiButtonKind.Danger -> PaddingValues(horizontal = 20.dp, vertical = 10.dp)
            MiButtonKind.Text -> PaddingValues(horizontal = 12.dp, vertical = 10.dp)
            MiButtonKind.GhostDanger -> PaddingValues(horizontal = 12.dp, vertical = 8.dp)
        }
    }
    val fontSize = if (compact) {
        13.sp
    } else {
        when (kind) {
            MiButtonKind.Primary -> 15.sp
            MiButtonKind.Outline, MiButtonKind.Danger, MiButtonKind.Text -> 14.sp
            MiButtonKind.GhostDanger -> 13.sp
        }
    }

    Button(
        onClick = onClick,
        modifier = modifier,
        enabled = enabled,
        shape = CircleShape,
        colors = ButtonDefaults.buttonColors(
            containerColor = containerColor,
            contentColor = contentColor,
            disabledContainerColor = containerColor.copy(alpha = 0.12f),
            disabledContentColor = contentColor.copy(alpha = 0.38f),
        ),
        border = border,
        contentPadding = contentPadding,
        elevation = ButtonDefaults.buttonElevation(
            defaultElevation = 0.dp,
            pressedElevation = 0.dp,
            disabledElevation = 0.dp,
        ),
    ) {
        if (iconRes != null) {
            Icon(
                painter = painterResource(id = iconRes),
                contentDescription = null,
                modifier = Modifier.size(if (compact) 15.dp else 19.dp),
            )
            Spacer(modifier = Modifier.width(7.dp))
        }
        Text(
            text = text,
            style = MaterialTheme.typography.bodyMedium.copy(
                fontWeight = FontWeight.SemiBold,
                fontSize = fontSize,
            ),
        )
    }
}
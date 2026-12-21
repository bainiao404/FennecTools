package com.fennectools.core.designsystem.components

import androidx.compose.foundation.layout.padding
import androidx.compose.material3.HorizontalDivider
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import com.fennectools.core.designsystem.MiExt

/**
 * 行分隔线：默认 1dp 极浅色；[startIndent] 用于对齐缩略位右侧（如剪贴板 84dp）。
 */
@Composable
fun MiDivider(
    modifier: Modifier = Modifier,
    startIndent: Dp = 0.dp,
    endIndent: Dp = 0.dp,
) {
    HorizontalDivider(
        modifier = modifier.padding(start = startIndent, end = endIndent),
        thickness = 1.dp,
        color = MiExt.divider,
    )
}
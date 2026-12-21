package com.fennectools.core.designsystem.components

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Slider
import androidx.compose.material3.SliderDefaults
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.dp
import com.fennectools.core.designsystem.MiExt

/**
 * MIUI 滑杆（设置页与工作台量化滑杆共用）：
 * 白色 18dp 圆点拇指 + 1.5dp 蓝色描边 + 轻阴影；强调色实心轨道 + 14% 中性底轨；
 * 去掉 M3 1.3 的轨道末端 stop indicator（参考稿无此圆点）。
 *
 * 委托 M3 [Slider]，`SemanticsActions.SetProgress` 无障碍测试路径不变（经验 #38）。
 */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun MiSlider(
    value: Float,
    onValueChange: (Float) -> Unit,
    modifier: Modifier = Modifier,
    enabled: Boolean = true,
    valueRange: ClosedFloatingPointRange<Float> = 0f..1f,
    steps: Int = 0,
) {
    Slider(
        value = value,
        onValueChange = onValueChange,
        modifier = modifier,
        enabled = enabled,
        valueRange = valueRange,
        steps = steps,
        colors = miSliderColors(),
        thumb = {
            Box(
                modifier = Modifier
                    .size(18.dp)
                    .shadow(2.dp, CircleShape)
                    .background(Color.White, CircleShape)
                    .border(1.5.dp, MaterialTheme.colorScheme.primary, CircleShape),
            )
        },
        track = { state ->
            SliderDefaults.Track(
                sliderState = state,
                colors = miSliderColors(),
                enabled = enabled,
                drawStopIndicator = { _ -> },
            )
        },
    )
}

@Composable
private fun miSliderColors() = SliderDefaults.colors(
    thumbColor = Color.White,
    activeTrackColor = MaterialTheme.colorScheme.primary,
    activeTickColor = Color.Transparent,
    inactiveTrackColor = MiExt.track,
    inactiveTickColor = Color.Transparent,
)
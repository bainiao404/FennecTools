package com.fennectools.feature.workspace

import com.fennectools.core.workspace.*

import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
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
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.fennectools.core.designsystem.LocalCanvasColors

/** 页点 testTag 前缀（androidTest 定位；实际 tag=前缀+页下标）。 */
const val PAGE_DOT_TAG_PREFIX = "workspace_page_dot_"

/** 加页 chip testTag（编辑态）。 */
const val PAGE_ADD_TAG = "workspace_page_add"

/** 页点指示器容器 testTag。 */
const val PAGE_INDICATOR_TAG = "workspace_page_indicator"

/** 单个页点点击格（视觉点居中的同时保留可点区；参考稿点距 9 + 点径 6/8）。 */
private val DOT_CELL_DP = 18.dp

/**
 * 页点指示器（0.27.0）：画布右下角悬浮 pill（0.32.0 P5.6 对齐参考稿位置/尺寸）——
 * 点按圆点直达对应页；编辑态长按圆点=请求删页（二次确认弹层由调用方挂载）、行尾「＋」=
 * 在当前页后插入新页（触摸板复制当前页）。运行态仅多页（pageCount>1）时组合（存量单页
 * 用户零变化）；编辑态恒显（单页也提供「＋」加页入口）。
 *
 * 视觉：`rgba(28,29,34,.6)` 玻璃 pill + 8×14 内边距 + 0 2dp 10dp 阴影；圆点 6dp 白 55%、
 * 当前页 8dp Accent + 12dp 光晕；「＋」白 75%。点距 9dp 由「18dp 点击格 + 0 间距」实现，
 * 视觉点边缘间距 10–12dp（与参考稿一致），同时保留 18dp 可点区（testTag 不变）。
 */
@OptIn(ExperimentalFoundationApi::class)
@Composable
internal fun PageIndicator(
    pageCount: Int,
    currentPage: Int,
    editing: Boolean,
    onSelectPage: (Int) -> Unit,
    onAddPage: () -> Unit,
    onRequestDeletePage: (Int) -> Unit,
    modifier: Modifier = Modifier,
) {
    if (!editing && pageCount <= 1) return
    val canvas = LocalCanvasColors.current
    val pillShape = RoundedCornerShape(percent = 50)
    Row(
        modifier = modifier
            .testTag(PAGE_INDICATOR_TAG)
            .shadow(elevation = 2.dp, shape = pillShape, clip = false)
            .clip(pillShape)
            .background(canvas.glassPill)
            .padding(horizontal = 14.dp, vertical = 8.dp),
        horizontalArrangement = Arrangement.spacedBy(0.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        repeat(pageCount) { index ->
            val active = index == currentPage
            Box(
                modifier = Modifier
                    .size(DOT_CELL_DP)
                    .clip(CircleShape)
                    .combinedClickable(
                        onClick = { onSelectPage(index) },
                        onLongClick = if (editing) {
                            { onRequestDeletePage(index) }
                        } else {
                            null
                        },
                    )
                    .testTag("$PAGE_DOT_TAG_PREFIX$index"),
                contentAlignment = Alignment.Center,
            ) {
                if (active) {
                    // 参考稿 active 点 8dp + 6px 强调色光晕
                    Box(
                        modifier = Modifier
                            .size(12.dp)
                            .clip(CircleShape)
                            .background(canvas.accent.copy(alpha = 0.22f)),
                        contentAlignment = Alignment.Center,
                    ) {
                        Box(
                            modifier = Modifier
                                .size(8.dp)
                                .clip(CircleShape)
                                .background(canvas.accent),
                        )
                    }
                } else {
                    Box(
                        modifier = Modifier
                            .size(6.dp)
                            .clip(CircleShape)
                            .background(canvas.text.copy(alpha = 0.55f)),
                    )
                }
            }
        }
        if (editing && pageCount < WorkspaceGeometry.MAX_PAGES) {
            Box(
                modifier = Modifier
                    .size(DOT_CELL_DP)
                    .clip(CircleShape)
                    .clickable(onClick = onAddPage)
                    .testTag(PAGE_ADD_TAG),
                contentAlignment = Alignment.Center,
            ) {
                Text(
                    "＋",
                    style = MaterialTheme.typography.labelMedium.copy(fontSize = 13.sp),
                    color = canvas.text.copy(alpha = 0.75f),
                )
            }
        }
    }
}
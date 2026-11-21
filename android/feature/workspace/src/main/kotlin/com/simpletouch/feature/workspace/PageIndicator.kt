package com.simpletouch.feature.workspace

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
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp

/** 页点 testTag 前缀（androidTest 定位；实际 tag=前缀+页下标）。 */
const val PAGE_DOT_TAG_PREFIX = "workspace_page_dot_"

/** 加页 chip testTag（编辑态）。 */
const val PAGE_ADD_TAG = "workspace_page_add"

/** 页点指示器容器 testTag。 */
const val PAGE_INDICATOR_TAG = "workspace_page_indicator"

/**
 * 页点指示器（0.27.0）：画布底部居中悬浮 pill——点按圆点直达对应页；编辑态长按圆点=
 * 请求删页（二次确认弹层由调用方挂载）、行尾「＋」=在当前页后插入新页（触摸板复制当前页）。
 * 运行态仅多页（pageCount>1）时组合（存量单页用户零变化）；编辑态恒显（单页也提供
 * 「＋」加页入口）。容器 pill 底衬保证亮/暗画布背景上均可见，圆点本身仍走主题色。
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
    Row(
        modifier = modifier
            .testTag(PAGE_INDICATOR_TAG)
            .clip(RoundedCornerShape(12.dp))
            .background(MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.65f))
            .padding(horizontal = 6.dp, vertical = 3.dp),
        horizontalArrangement = Arrangement.spacedBy(2.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        repeat(pageCount) { index ->
            val active = index == currentPage
            Box(
                modifier = Modifier
                    .size(22.dp)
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
                Box(
                    modifier = Modifier
                        .size(if (active) 8.dp else 6.dp)
                        .clip(CircleShape)
                        .background(
                            if (active) {
                                MaterialTheme.colorScheme.primary
                            } else {
                                MaterialTheme.colorScheme.onSurfaceVariant.copy(alpha = 0.55f)
                            }
                        ),
                )
            }
        }
        if (editing && pageCount < WorkspaceGeometry.MAX_PAGES) {
            Box(
                modifier = Modifier
                    .size(22.dp)
                    .clip(CircleShape)
                    .clickable(onClick = onAddPage)
                    .testTag(PAGE_ADD_TAG),
                contentAlignment = Alignment.Center,
            ) {
                Text(
                    "＋",
                    style = MaterialTheme.typography.labelMedium,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
            }
        }
    }
}

package com.fennectools.app

import com.fennectools.core.sync.*

import com.fennectools.core.audio.*

import com.fennectools.core.chat.*

import com.fennectools.core.clipboard.*

import com.fennectools.core.workspace.*

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.fennectools.core.designsystem.MiExt
import com.fennectools.core.designsystem.components.MiCard

/** 运行日志卡：标题 + 时间/内容双列 + 新日志自动滚底。 */
@Composable
internal fun RunLogCard(logs: List<String>, modifier: Modifier = Modifier) {
    val listState = rememberLazyListState()
    val lastLine = logs.lastOrNull()
    LaunchedEffect(logs.size, lastLine) {
        if (lastLine != null) listState.animateScrollToItem(logs.lastIndex)
    }

    MiCard(modifier = modifier) {
        Row(
            modifier = Modifier
                .fillMaxWidth()
                .padding(start = 18.dp, end = 18.dp, top = 14.dp, bottom = 10.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Text(
                text = "运行日志",
                modifier = Modifier.weight(1f),
                style = MaterialTheme.typography.titleSmall.copy(fontSize = 15.sp),
            )
            Text(
                text = "共 ${logs.size} 条",
                style = MaterialTheme.typography.bodySmall.copy(fontSize = 12.sp),
                color = MiExt.textTertiary,
            )
        }
        LazyColumn(
            state = listState,
            modifier = Modifier
                .fillMaxWidth()
                .weight(1f),
            contentPadding = PaddingValues(start = 18.dp, end = 18.dp, bottom = 14.dp),
            verticalArrangement = Arrangement.spacedBy(7.dp),
        ) {
            if (logs.isEmpty()) {
                item {
                    Text(
                        text = "暂无日志",
                        style = MaterialTheme.typography.bodySmall,
                        color = MiExt.textTertiary,
                    )
                }
            }
            items(logs) { line -> LogLine(line) }
        }
    }
}

@Composable
private fun LogLine(line: String) {
    val style = MaterialTheme.typography.bodySmall.copy(
        fontFamily = FontFamily.Monospace,
        fontSize = 12.sp,
        lineHeight = 17.sp,
    )
    val hasTime = line.length >= 8 && line[2] == ':' && line[5] == ':'
    Row(
        modifier = Modifier.fillMaxWidth(),
        verticalAlignment = Alignment.Top,
    ) {
        if (hasTime) {
            Text(
                text = line.take(8),
                style = style,
                color = MiExt.textTertiary,
            )
            Spacer(modifier = Modifier.width(8.dp))
            Text(
                text = line.drop(8).trimStart(),
                modifier = Modifier.weight(1f),
                style = style,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        } else {
            Text(
                text = line,
                style = style,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
    }
}

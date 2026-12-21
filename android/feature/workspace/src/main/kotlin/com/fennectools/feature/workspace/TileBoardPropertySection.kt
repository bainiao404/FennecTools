package com.fennectools.feature.workspace

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.RadioButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.fennectools.core.designsystem.MiTokens
import com.fennectools.core.workspace.*

// 磁贴板属性分区：绑定 PC 磁贴板快照中的默认板/任意板。

/**
 * 磁贴板分区（0.42.0）：仅绑定 PC 磁贴板 + 形状；磁贴内容/位置/动作由 PC 编辑器维护，
 * 板列表来自 TILE_SYNC 快照（未连接时为空，仍保留已保存绑定可改回默认）。
 */
@Composable
internal fun TileBoardSection(
    tileBoard: TileBoard,
    boards: List<TileBoardSummary>,
    defaultBoardId: String?,
    scheme: LayoutScheme,
    pageIndex: Int,
    onDraftChange: (LayoutScheme) -> Unit,
) {
    ShapeChipsRow(shape = tileBoard.shape, onSelect = {
        onDraftChange(scheme.withShape(pageIndex, tileBoard.id, it))
    })
    Text("绑定磁贴板", style = MaterialTheme.typography.labelMedium)
    val selected = tileBoard.config.boardId
    val defaultName = boards.firstOrNull { it.id == defaultBoardId }?.name
    BoardPickRow(
        label = "跟随 PC 默认板",
        trailing = if (selected == null) "当前" else defaultName,
        selected = selected == null,
        onClick = {
            onDraftChange(scheme.withTileBoardConfig(pageIndex, tileBoard.id, TileBoardConfig(null)))
        },
        modifier = Modifier.testTag(TILE_BOARD_FOLLOW_ROW_TAG),
    )
    boards.forEachIndexed { index, board ->
        BoardChoiceRow(
            board = board,
            selected = selected == board.id,
            isDefault = board.id == defaultBoardId,
            onClick = {
                onDraftChange(
                    scheme.withTileBoardConfig(
                        pageIndex,
                        tileBoard.id,
                        TileBoardConfig(board.id),
                    )
                )
            },
            modifier = Modifier.testTag(TILE_BOARD_ROW_PREFIX + index),
        )
    }
    val boundLabel = when {
        selected == null -> "跟随默认（${defaultName ?: "未同步"}）"
        else -> boards.firstOrNull { it.id == selected }?.name ?: "未同步/已删除"
    }
    Text(
        "当前绑定：$boundLabel",
        style = MaterialTheme.typography.labelSmall,
        color = MaterialTheme.colorScheme.onSurfaceVariant,
    )
    if (boards.isEmpty()) {
        Text(
            "PC 端尚未同步磁贴板（未连接/未创建）。磁贴内容与布局在 PC 端「磁贴」页编辑。",
            style = MaterialTheme.typography.bodySmall,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
        )
    } else if (selected != null && boards.none { it.id == selected }) {
        Text(
            "当前绑定的磁贴板未同步或已删除；可改选其他板或跟随默认板。",
            style = MaterialTheme.typography.bodySmall,
            color = MaterialTheme.colorScheme.error,
        )
    }
    Text(
        "自由画布磁贴：PC 端拖放并网格吸附，允许留空；点按磁贴由 PC 执行应用/文件/网址动作。" +
            "板内容、位置、尺寸与图标全部在 PC 端编辑，手机只负责绑定与展示。",
        style = MaterialTheme.typography.bodySmall,
        color = MaterialTheme.colorScheme.onSurfaceVariant,
    )
}

@Composable
private fun BoardPickRow(
    label: String,
    trailing: String?,
    selected: Boolean,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
) {
    Row(
        modifier = modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(8.dp))
            .background(MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.5f))
            .clickable(onClick = onClick)
            .padding(horizontal = 8.dp, vertical = 6.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(4.dp),
    ) {
        RadioButton(selected = selected, onClick = onClick)
        Text(
            label,
            style = MaterialTheme.typography.bodyMedium,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
            modifier = Modifier.weight(1f),
        )
        if (trailing != null) {
            Text(
                trailing,
                style = MaterialTheme.typography.labelSmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
    }
}

/** 磁贴板选择行（0.47）：真实板缩略图 + 名称/列数/磁贴数 + 默认徽标。 */
@Composable
private fun BoardChoiceRow(
    board: TileBoardSummary,
    selected: Boolean,
    isDefault: Boolean,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
) {
    Row(
        modifier = modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(10.dp))
            .background(
                if (selected) {
                    MaterialTheme.colorScheme.primary.copy(alpha = 0.12f)
                } else {
                    MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.45f)
                },
            )
            .clickable(onClick = onClick)
            .padding(horizontal = 7.dp, vertical = 6.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        TileBoardMiniPreview(
            summary = board,
            modifier = Modifier
                .width(56.dp)
                .height(40.dp),
        )
        Column(modifier = Modifier.weight(1f)) {
            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(5.dp),
            ) {
                Text(
                    board.name.ifEmpty { "未命名板" },
                    style = MaterialTheme.typography.bodyMedium,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.weight(1f, fill = false),
                )
                if (isDefault) {
                    Text(
                        "默认",
                        style = MaterialTheme.typography.labelSmall,
                        color = MiTokens.Warn,
                        modifier = Modifier
                            .clip(RoundedCornerShape(6.dp))
                            .background(MiTokens.WarnTint)
                            .padding(horizontal = 5.dp, vertical = 1.dp),
                    )
                }
            }
            Text(
                "${board.columns} 列 · ${board.tileCount} 磁贴",
                style = MaterialTheme.typography.labelSmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
        RadioButton(selected = selected, onClick = onClick)
    }
}

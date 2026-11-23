package com.simpletouch.feature.clipboard

import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/** 空态提示 testTag（androidTest 断言空列表现象）。 */
const val CLIPBOARD_EMPTY_TAG = "clipboard_empty"

/** 条目行 testTag 前缀（`clipboard_item_<id>`）。 */
const val CLIPBOARD_ITEM_TAG_PREFIX = "clipboard_item_"

/** 「全部清空」按钮 testTag。 */
const val CLIPBOARD_CLEAR_TAG = "clipboard_clear"

/** 清空确认对话框 testTag。 */
const val CLIPBOARD_CLEAR_CONFIRM_TAG = "clipboard_clear_confirm"

/**
 * 剪贴板页（0.30.0，无状态组合，同 FileTransferScreen 约定）：
 * 展示 PC→手机 推送的文本/图片历史；点文本=复制到系统剪贴板、点图片=保存到相册（由 :app 层执行），
 * 长按单条删除、右上「全部清空」二次确认。
 *
 * 能力门控：对端 caps 缺 CLIPBOARD → 文本不可达（旧 Agent）；缺 CLIPBOARD_IMAGE → 图片不可达（Agent < 0.30.0）。
 * 本机开关关闭时显示提示（此时丢弃推送）。
 *
 * @param ui 状态快照
 * @param onCopyText 点文本条目（复制到手机剪贴板）
 * @param onSaveImage 点图片条目（保存到相册）
 * @param onDelete 长按删除单条
 * @param onClearAll 清空全部
 */
@Composable
fun ClipboardScreen(
    ui: ClipboardUiState,
    onCopyText: (ClipboardItem) -> Unit,
    onSaveImage: (ClipboardItem) -> Unit,
    onDelete: (ClipboardItem) -> Unit,
    onClearAll: () -> Unit,
) {
    var confirmClear by remember { mutableStateOf(false) }

    Column(modifier = Modifier.fillMaxSize().padding(16.dp)) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Column {
                Text("PC 剪贴板", style = MaterialTheme.typography.titleMedium)
                Text(
                    "共 ${ui.items.size} 条 · 最多保留 ${ClipboardHistoryOps.MAX_ITEMS} 条",
                    style = MaterialTheme.typography.bodySmall,
                )
            }
            OutlinedButton(
                onClick = { confirmClear = true },
                enabled = ui.items.isNotEmpty(),
                modifier = Modifier.testTag(CLIPBOARD_CLEAR_TAG),
            ) { Text("全部清空") }
        }

        // 能力门控/开关状态说明（全开时不显示，保持界面干净）
        val notes = buildList {
            if (!ui.enabled) add("本机剪贴板同步已关闭（设置页可开启）")
            if (!ui.peerTextSupported) add("PC 未声明剪贴板能力（旧版 Agent）")
            if (!ui.peerImageSupported) add("PC 未声明图片同步（需 Agent ≥ 0.30.0）")
        }
        if (notes.isNotEmpty()) {
            Text(
                notes.joinToString("；"),
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.error,
                modifier = Modifier.padding(top = 6.dp),
            )
        }

        // 接收中进度
        ui.receiving?.let { recv ->
            Column(modifier = Modifier.fillMaxWidth().padding(top = 10.dp)) {
                Text(
                    "正在接收图片… ${recv.bytesDone / 1024}KB / ${recv.totalBytes / 1024}KB",
                    style = MaterialTheme.typography.bodySmall,
                )
                val fraction = recv.fraction
                if (fraction != null) {
                    LinearProgressIndicator(
                        progress = { fraction },
                        modifier = Modifier.fillMaxWidth().padding(top = 4.dp),
                    )
                } else {
                    LinearProgressIndicator(modifier = Modifier.fillMaxWidth().padding(top = 4.dp))
                }
            }
        }

        if (ui.items.isEmpty()) {
            Box(
                modifier = Modifier.fillMaxSize().testTag(CLIPBOARD_EMPTY_TAG),
                contentAlignment = Alignment.Center,
            ) {
                Text(
                    "暂无内容\n在 PC 上复制文本或图片即可同步到这里",
                    style = MaterialTheme.typography.bodyMedium,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
            }
            return@Column
        }

        LazyColumn(
            modifier = Modifier.fillMaxSize().padding(top = 10.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            items(ui.items, key = { "${it.kind.name}_${it.id}" }) { item ->
                ClipboardItemRow(
                    item = item,
                    onClick = {
                        when (item.kind) {
                            ClipboardItem.Kind.TEXT -> onCopyText(item)
                            ClipboardItem.Kind.IMAGE -> onSaveImage(item)
                        }
                    },
                    onLongClick = { onDelete(item) },
                )
            }
        }
    }

    if (confirmClear) {
        AlertDialog(
            onDismissRequest = { confirmClear = false },
            title = { Text("清空剪贴板历史？") },
            text = { Text("将删除全部 ${ui.items.size} 条记录与已保存的图片副本（相册里的图片不受影响）。") },
            confirmButton = {
                TextButton(
                    onClick = { confirmClear = false; onClearAll() },
                    modifier = Modifier.testTag(CLIPBOARD_CLEAR_CONFIRM_TAG),
                ) { Text("清空") }
            },
            dismissButton = {
                TextButton(onClick = { confirmClear = false }) { Text("取消") }
            },
        )
    }
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun ClipboardItemRow(
    item: ClipboardItem,
    onClick: () -> Unit,
    onLongClick: () -> Unit,
) {
    Card(
        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceVariant),
        shape = RoundedCornerShape(12.dp),
        modifier = Modifier
            .fillMaxWidth()
            .testTag(CLIPBOARD_ITEM_TAG_PREFIX + item.id)
            .combinedClickable(onClick = onClick, onLongClick = onLongClick),
    ) {
        Row(
            modifier = Modifier.fillMaxWidth().padding(12.dp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            when (item.kind) {
                ClipboardItem.Kind.TEXT -> {
                    Column(modifier = Modifier.weight(1f)) {
                        Text(
                            item.preview(),
                            style = MaterialTheme.typography.bodyMedium,
                            maxLines = 2,
                            overflow = TextOverflow.Ellipsis,
                        )
                        Text(
                            "${item.text?.length ?: 0} 字符 · ${formatTime(item.receivedAtMs)} · 点按复制",
                            style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant,
                        )
                    }
                }
                ClipboardItem.Kind.IMAGE -> {
                    Thumbnail(item)
                    Column(modifier = Modifier.weight(1f).padding(start = 12.dp)) {
                        Text(
                            "图片 ${item.width}×${item.height}",
                            style = MaterialTheme.typography.bodyMedium,
                        )
                        Text(
                            "${item.byteSize / 1024}KB · ${formatTime(item.receivedAtMs)} · 点按存相册",
                            style = MaterialTheme.typography.bodySmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant,
                        )
                    }
                }
            }
        }
    }
}

/** 图片缩略图（解码失败/文件缺失时退化为占位文案）。 */
@Composable
private fun Thumbnail(item: ClipboardItem) {
    val bitmap = remember(item.id) { ThumbnailLoader.load(item.imagePath, 96) }
    Box(
        modifier = Modifier
            .size(64.dp)
            .clip(RoundedCornerShape(8.dp))
            .background(MaterialTheme.colorScheme.surface),
        contentAlignment = Alignment.Center,
    ) {
        if (bitmap != null) {
            Image(
                bitmap = bitmap.asImageBitmap(),
                contentDescription = "剪贴板图片缩略图",
                contentScale = ContentScale.Crop,
                modifier = Modifier.fillMaxSize(),
            )
        } else {
            Text(
                "IMG",
                style = MaterialTheme.typography.labelSmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
    }
}

/**
 * 缩略图解码器（可替换：androidTest 注入内存图，避免依赖真实文件）。
 * 默认实现按 inSampleSize 采样解码，避免大图 OOM。
 */
object ThumbnailLoader {
    var load: (path: String?, sampleSize: Int) -> android.graphics.Bitmap? = ::decodeSampled
}

/** 默认解码实现：[sampleSize]=目标边长像素（0=不采样）。 */
internal fun decodeSampled(path: String?, sampleSize: Int): android.graphics.Bitmap? {
    if (path == null) return null
    return runCatching {
        val bounds = android.graphics.BitmapFactory.Options().apply { inJustDecodeBounds = true }
        android.graphics.BitmapFactory.decodeFile(path, bounds)
        if (bounds.outWidth <= 0 || bounds.outHeight <= 0) return null
        var scale = 1
        if (sampleSize > 0) {
            while (bounds.outWidth / (scale * 2) >= sampleSize && bounds.outHeight / (scale * 2) >= sampleSize) {
                scale *= 2
            }
        }
        android.graphics.BitmapFactory.decodeFile(path, android.graphics.BitmapFactory.Options().apply {
            inSampleSize = scale
        })
    }.getOrNull()
}

private fun formatTime(epochMs: Long): String {
    if (epochMs <= 0L) return "—"
    return SimpleDateFormat("HH:mm:ss", Locale.US).format(Date(epochMs))
}
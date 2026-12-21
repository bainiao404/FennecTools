package com.fennectools.feature.workspace

import com.fennectools.core.workspace.*

import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.selection.SelectionContainer
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.fennectools.core.protocol.ProtocolConsts

/** 文件夹预览面板 testTag（sheet 内嵌与 inline 弹窗共用）。 */
const val FOLDER_PREVIEW_TAG = "workspace_folder_preview"
const val FOLDER_PREVIEW_BACK_TAG = "workspace_folder_preview_back"
const val FOLDER_PREVIEW_OPEN_TAG = "workspace_folder_preview_open"
const val FOLDER_PREVIEW_DOWNLOAD_TAG = "workspace_folder_preview_download"

/**
 * 图片/文本预览面板（0.36.0）：sheet 内切 pane 与 inline 模式 Dialog 共用。
 * 加载/错误/图片适应宽度/文本等宽可选复制；底部「在 PC 打开 / 下载到手机」。
 */
@Composable
internal fun FolderPreviewPanel(
    preview: FolderPreviewInfo,
    onBack: () -> Unit,
    onOpenOnPc: () -> Unit,
    onDownload: () -> Unit,
    onRetry: (() -> Unit)? = null,
    modifier: Modifier = Modifier,
) {
    Column(modifier = modifier.testTag(FOLDER_PREVIEW_TAG)) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            TextButton(onClick = onBack, modifier = Modifier.testTag(FOLDER_PREVIEW_BACK_TAG)) {
                Text("返回")
            }
            Text(
                text = preview.fileName.ifEmpty { "预览" },
                style = MaterialTheme.typography.titleSmall,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
                modifier = Modifier.weight(1f),
            )
            if (preview.byteSize > 0) {
                Text(
                    text = FolderFormat.size(preview.byteSize.toLong()),
                    style = MaterialTheme.typography.labelSmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
            }
        }
        Box(modifier = Modifier.weight(1f).fillMaxWidth()) {
            when {
                preview.loading -> Column(
                    modifier = Modifier.fillMaxSize(),
                    horizontalAlignment = Alignment.CenterHorizontally,
                    verticalArrangement = Arrangement.Center,
                ) {
                    CircularProgressIndicator(modifier = Modifier.size(30.dp))
                    Spacer(Modifier.size(10.dp))
                    Text("正在从 PC 读取…", style = MaterialTheme.typography.bodySmall)
                    if (preview.byteSize > 0) {
                        Text(
                            text = "已接收 ${FolderFormat.size(preview.byteSize.toLong())}",
                            style = MaterialTheme.typography.labelSmall,
                            color = MaterialTheme.colorScheme.onSurfaceVariant,
                        )
                    }
                }
                preview.error != null -> Column(
                    modifier = Modifier.fillMaxSize().padding(16.dp),
                    horizontalAlignment = Alignment.CenterHorizontally,
                    verticalArrangement = Arrangement.Center,
                ) {
                    Text(preview.error!!, style = MaterialTheme.typography.bodyMedium)
                    if (onRetry != null) {
                        TextButton(onClick = onRetry) { Text("重试") }
                    }
                }
                preview.kind == ProtocolConsts.Folder.PreviewKind.IMAGE && preview.bitmap != null ->
                    Image(
                        bitmap = preview.bitmap!!,
                        contentDescription = preview.fileName,
                        contentScale = ContentScale.Fit,
                        modifier = Modifier.fillMaxSize().background(Color.Black),
                    )
                preview.kind == ProtocolConsts.Folder.PreviewKind.TEXT && preview.text != null -> {
                    Column(modifier = Modifier.fillMaxSize()) {
                        if (preview.truncated) {
                            Text(
                                "文件较大，仅显示前 ${FolderFormat.size(ProtocolConsts.Folder.MAX_PREVIEW_TEXT_BYTES.toLong())}",
                                style = MaterialTheme.typography.labelSmall,
                                color = MaterialTheme.colorScheme.error,
                                modifier = Modifier.padding(horizontal = 12.dp, vertical = 4.dp),
                            )
                        }
                        SelectionContainer(modifier = Modifier.weight(1f)) {
                            Text(
                                text = preview.text!!,
                                fontFamily = FontFamily.Monospace,
                                fontSize = 12.sp,
                                modifier = Modifier
                                    .fillMaxSize()
                                    .verticalScroll(rememberScrollState())
                                    .padding(horizontal = 12.dp, vertical = 6.dp),
                            )
                        }
                    }
                }
                else -> Text(
                    "暂无可显示内容",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                    modifier = Modifier.align(Alignment.Center),
                )
            }
        }
        Row(
            modifier = Modifier.fillMaxWidth().padding(top = 2.dp),
            horizontalArrangement = Arrangement.End,
        ) {
            TextButton(
                onClick = onOpenOnPc,
                enabled = !preview.loading && preview.error == null,
                modifier = Modifier.testTag(FOLDER_PREVIEW_OPEN_TAG),
            ) { Text("在 PC 打开") }
            TextButton(
                onClick = onDownload,
                enabled = !preview.loading && preview.error == null,
                modifier = Modifier.testTag(FOLDER_PREVIEW_DOWNLOAD_TAG),
            ) { Text("下载到手机") }
        }
    }
}
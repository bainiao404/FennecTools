package com.fennectools.feature.workspace

import com.fennectools.core.workspace.*

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.BottomSheetDefaults
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.input.TextFieldValue
import androidx.compose.ui.unit.dp
import com.fennectools.core.designsystem.MiDimens

/** KEY 退格的 HID 用法码（与 FennecToolsIme 触摸条 ⌫ 同值）。 */
const val HID_BACKSPACE_USAGE = 0x2A

/** 文本输入弹层 testTag（androidTest 定位）。 */
const val TEXT_INPUT_FIELD_TAG = "workspace_text_input_field"

/**
 * 文本输入底部弹层（0.11.0；0.11.1 实时同步；0.18.0 自 WorkspaceScreen 抽出）：
 * 运行态点按文本组件唤出，输入**实时同步**到 PC 焦点窗口——IME 候选上屏即逐段 TEXT
 * 直注、回删逐码点 KEY 退格（差分见 [TextSyncDiff]），手机输入框与 PC 端保持镜像，
 * 无发送按钮（一次性直注由「文本」页承担）。
 * 底部锚定 + imePadding：规避横屏 IME 弹起把居中对话框顶出上半屏（任务继承.md 经验 #35）。
 */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
internal fun TextInputSheet(
    onInput: (inserted: String, deletedCount: Int) -> Unit,
    onDismiss: () -> Unit,
) {
    var value by remember { mutableStateOf(TextFieldValue("")) }
    // 本轮弹层内已同步到 PC 的提交文本（弹层关闭即重置，重开从空镜像开始）
    var synced by remember { mutableStateOf("") }
    ModalBottomSheet(
        onDismissRequest = onDismiss,
        shape = RoundedCornerShape(topStart = MiDimens.RSheet, topEnd = MiDimens.RSheet),
        containerColor = MaterialTheme.colorScheme.surface,
        dragHandle = { BottomSheetDefaults.DragHandle() },
    ) {
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .imePadding()
                .padding(horizontal = MiDimens.PageHorizontal, vertical = 16.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            Text("实时输入到 PC 焦点窗口", style = MaterialTheme.typography.titleMedium)
            OutlinedTextField(
                value = value,
                onValueChange = { v ->
                    // 提交文本=剔除 IME 组词区：组词中的拼音不上屏 PC，候选上屏才参与同步
                    val committed = v.composition?.takeIf { it.length > 0 }
                        ?.let { v.text.removeRange(it.start, it.end) }
                        ?: v.text
                    val (deleted, inserted) = TextSyncDiff.diff(synced, committed)
                    if (deleted > 0 || inserted.isNotEmpty()) {
                        synced = committed
                        onInput(inserted, deleted)
                    }
                    value = v
                },
                modifier = Modifier
                    .fillMaxWidth()
                    .height(120.dp)
                    .testTag(TEXT_INPUT_FIELD_TAG),
                shape = MaterialTheme.shapes.medium,
                placeholder = { Text("在此打字，逐字同步到 PC（含中文）…") },
            )
            Text(
                "输入/回删实时镜像到 PC；组词中的拼音不同步",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
            Row(
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                modifier = Modifier.align(Alignment.End),
            ) {
                TextButton(onClick = onDismiss) { Text("关闭") }
            }
            Spacer(modifier = Modifier.size(8.dp))
        }
    }
}

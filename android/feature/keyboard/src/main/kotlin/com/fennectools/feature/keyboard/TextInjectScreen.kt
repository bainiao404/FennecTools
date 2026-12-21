package com.fennectools.feature.keyboard

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextField
import androidx.compose.material3.TextFieldDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.fennectools.core.designsystem.MiDimens
import com.fennectools.core.designsystem.MiExt
import com.fennectools.core.designsystem.MiIcon
import com.fennectools.core.designsystem.MiIcons
import com.fennectools.core.designsystem.MiTokens
import com.fennectools.core.designsystem.components.MiButton
import com.fennectools.core.designsystem.components.MiButtonKind
import com.fennectools.core.designsystem.components.MiCard
import com.fennectools.core.designsystem.components.MiDivider
import com.fennectools.core.protocol.Capabilities
import com.fennectools.core.protocol.InputChannel
import com.fennectools.core.protocol.InputEvent

/**
 * 文本直注页（0.32.0 P3 MIUI 卡片版）：
 * - 直注：手机输入法组词 → TEXT 消息 → PC KEYEVENTF_UNICODE 逐字符键入焦点窗口
 * - 剪贴板：本页草稿 → PC 剪贴板（CLIPBOARD_SET）；PC 剪贴板变更自动推送显示
 * 行为与 0.31.0 一致：草稿长度计数、caps 门控、发送路径、PC 剪贴板复制。
 */
@Composable
fun TextInjectScreen(
    channel: InputChannel,
    caps: Capabilities,
    pcClipboard: String?,
    onCopyPcToPhone: (String) -> Unit,
) {
    var draft by remember { mutableStateOf("") }

    Column(
        modifier = Modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(
                start = MiDimens.PageHorizontal,
                end = MiDimens.PageHorizontal,
                top = MiDimens.PageTop,
                bottom = MiDimens.PageBottom,
            ),
        verticalArrangement = Arrangement.spacedBy(MiDimens.CardGap),
    ) {
        // 草稿卡
        MiCard(modifier = Modifier.fillMaxWidth()) {
            Column(modifier = Modifier.fillMaxWidth().padding(16.dp)) {
                TextField(
                    value = draft,
                    onValueChange = { draft = it },
                    modifier = Modifier
                        .fillMaxWidth()
                        .height(160.dp),
                    placeholder = { Text("在此输入要打到 PC 的文字…") },
                    shape = MaterialTheme.shapes.medium,
                    textStyle = MaterialTheme.typography.bodyMedium.copy(fontSize = 15.sp, lineHeight = 22.sp),
                    colors = TextFieldDefaults.colors(
                        focusedContainerColor = MaterialTheme.colorScheme.surfaceVariant,
                        unfocusedContainerColor = MaterialTheme.colorScheme.surfaceVariant,
                        disabledContainerColor = MaterialTheme.colorScheme.surfaceVariant,
                        focusedIndicatorColor = Color.Transparent,
                        unfocusedIndicatorColor = Color.Transparent,
                        disabledIndicatorColor = Color.Transparent,
                    ),
                )
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .padding(top = 10.dp),
                    horizontalArrangement = Arrangement.SpaceBetween,
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    Text(
                        text = "直注：逐字符键入焦点窗口 · 剪贴板：整段写入 PC",
                        style = MaterialTheme.typography.bodySmall.copy(fontSize = 11.5.sp),
                        color = MiExt.textTertiary,
                    )
                    Text(
                        text = "${draft.length} 字符",
                        style = MaterialTheme.typography.bodySmall.copy(
                            fontSize = 11.5.sp,
                            fontFamily = FontFamily.Monospace,
                        ),
                        color = MiExt.textTertiary,
                    )
                }
            }
        }

        // 操作：主操作实心蓝，次级描边
        MiButton(
            text = "直注发送",
            onClick = {
                channel.send(InputEvent.TextInput(draft))
                draft = ""
            },
            kind = MiButtonKind.Primary,
            iconRes = MiIcons.Send,
            enabled = caps.textInject && draft.isNotEmpty(),
            modifier = Modifier.fillMaxWidth(),
        )
        MiButton(
            text = "发送到 PC 剪贴板",
            onClick = { channel.send(InputEvent.ClipboardApplyContent(draft)) },
            kind = MiButtonKind.Outline,
            iconRes = MiIcons.Clipboard,
            enabled = caps.clipboardTables && draft.isNotEmpty(),
            modifier = Modifier.fillMaxWidth(),
        )
        if (!caps.textInject || !caps.clipboardTables) {
            Text(
                text = "能力门控：" + buildList {
                    if (!caps.textInject) add("TEXT_INJECT 未开（直注禁用）")
                    if (!caps.clipboardTables) add("双表剪贴板未开（发送禁用）")
                }.joinToString("；"),
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.error,
            )
        }

        // PC 剪贴板卡
        MiCard(modifier = Modifier.fillMaxWidth()) {
            Column(modifier = Modifier.fillMaxWidth().padding(16.dp)) {
                Text(
                    text = "PC 剪贴板（PC 端变更自动推送）",
                    style = MaterialTheme.typography.titleSmall,
                )
                Spacer(modifier = Modifier.height(10.dp))
                Box(
                    modifier = Modifier
                        .fillMaxWidth()
                        .height(80.dp)
                        .clip(MaterialTheme.shapes.medium)
                        .background(MaterialTheme.colorScheme.surfaceVariant)
                        .padding(12.dp),
                ) {
                    Text(
                        text = pcClipboard?.takeIf { it.isNotEmpty() } ?: "（空）",
                        style = MaterialTheme.typography.bodyMedium,
                        color = MaterialTheme.colorScheme.onSurface,
                    )
                }
                Spacer(modifier = Modifier.height(10.dp))
                MiButton(
                    text = "复制到手机剪贴板",
                    onClick = { pcClipboard?.let(onCopyPcToPhone) },
                    kind = MiButtonKind.Outline,
                    iconRes = MiIcons.Clipboard,
                    enabled = pcClipboard != null,
                    modifier = Modifier.fillMaxWidth(),
                )
            }
        }

        // 使用说明（彩色图标、无底盒）
        MiCard(modifier = Modifier.fillMaxWidth()) {
            TipRow(
                icon = MiIcons.Send,
                tint = MiTokens.IconAccent,
                title = "直注发送",
                subtitle = "把草稿逐字符键入 PC 焦点窗口（中文由手机输入法组词）",
            )
            MiDivider(startIndent = 38.dp, endIndent = 16.dp)
            TipRow(
                icon = MiIcons.Clipboard,
                tint = MiTokens.IconClip,
                title = "整段剪贴板",
                subtitle = "写入 PC 剪贴板后 Ctrl+V 粘贴，适合长文本",
            )
        }

        Text(
            text = "提示：自研键盘（直通/直注 + 触摸条）需在系统设置启用「FennecTools 键盘」并切换为当前输入法",
            style = MaterialTheme.typography.bodySmall,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
        )
    }
}

@Composable
private fun TipRow(
    icon: Int,
    tint: Color,
    title: String,
    subtitle: String,
) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .padding(horizontal = 16.dp, vertical = 13.dp),
        verticalAlignment = Alignment.Top,
    ) {
        Box(modifier = Modifier.size(24.dp).padding(top = 1.dp)) {
            MiIcon(
                icon = icon,
                contentDescription = null,
                modifier = Modifier.size(24.dp),
                tint = tint,
            )
        }
        Spacer(modifier = Modifier.width(14.dp))
        Column(modifier = Modifier.weight(1f)) {
            Text(
                text = title,
                style = MaterialTheme.typography.bodyMedium.copy(
                    fontSize = 14.sp,
                    fontWeight = FontWeight.SemiBold,
                ),
            )
            Text(
                text = subtitle,
                style = MaterialTheme.typography.bodySmall.copy(fontSize = 12.sp, lineHeight = 18.sp),
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
    }
}
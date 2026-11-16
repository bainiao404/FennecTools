package com.simpletouch.feature.hotkeys

import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.background
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.simpletouch.protocol.Capabilities
import com.simpletouch.protocol.InputChannel
import com.simpletouch.protocol.InputEvent
import com.simpletouch.protocol.ProtocolConsts

/**
 * 快捷键面板（0.7.0 分区版）：
 * - 「预置」：11 预置键网格 → HOTKEY 消息（presetId 见 protocol.md §4，M2 语义不变）
 * - 「自定义」：用户自建键序按钮 → HOTKEY_KEYS(0x23) 直传（v1.1），按 PC caps bit4 门控，
 *   点击发送、长按编辑；「＋添加」打开编辑弹窗
 *
 * 能力门控：预置媒体类=CONSUMER 位、键序类=MACROS 位；自定义区=CUSTOM_KEYS 位（旧 PC 握手无此位
 * → 显示升级提示）。零传输依赖：只经 [InputChannel.send] 发事件（方案文档 §4 耦合控制）。
 */
private data class Preset(val id: Int, val label: String, val consumer: Boolean)

private val PRESETS = listOf(
    Preset(ProtocolConsts.HotkeyPreset.VOLUME_UP, "音量+", consumer = true),
    Preset(ProtocolConsts.HotkeyPreset.VOLUME_DOWN, "音量−", consumer = true),
    Preset(ProtocolConsts.HotkeyPreset.VOLUME_MUTE, "静音", consumer = true),
    Preset(ProtocolConsts.HotkeyPreset.PLAY_PAUSE, "播放/暂停", consumer = true),
    Preset(ProtocolConsts.HotkeyPreset.MEDIA_PREV, "上一曲", consumer = true),
    Preset(ProtocolConsts.HotkeyPreset.MEDIA_NEXT, "下一曲", consumer = true),
    Preset(ProtocolConsts.HotkeyPreset.PAGE_UP, "PgUp", consumer = false),
    Preset(ProtocolConsts.HotkeyPreset.PAGE_DOWN, "PgDn", consumer = false),
    Preset(ProtocolConsts.HotkeyPreset.F5, "F5", consumer = false),
    Preset(ProtocolConsts.HotkeyPreset.ESC, "Esc", consumer = false),
    Preset(ProtocolConsts.HotkeyPreset.WIN_D, "Win+D", consumer = false),
)

@Composable
fun HotkeyButtonGrid(
    channel: InputChannel,
    caps: Capabilities,
    modifier: Modifier = Modifier,
    columns: Int = 4,
    customHotkeys: List<CustomHotkey> = emptyList(),
    onAddCustom: () -> Unit = {},
    onEditCustom: (CustomHotkey) -> Unit = {},
) {
    Column(modifier = modifier, verticalArrangement = Arrangement.spacedBy(8.dp)) {
        Text("预置", style = MaterialTheme.typography.titleSmall)
        PresetGrid(channel, caps, columns)

        Text("自定义", style = MaterialTheme.typography.titleSmall)
        if (!caps.customKeys) {
            Text(
                "PC Agent 版本较低（<0.7.0），自定义快捷键不可用——升级 PC 端并重连后启用",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        } else {
            Text(
                "点击发送键序 · 长按编辑 · 最多 $MAX_CUSTOM_HOTKEYS 个",
                style = MaterialTheme.typography.labelSmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
            CustomGrid(channel, customHotkeys, columns, onAddCustom, onEditCustom)
        }
    }
}

@Composable
private fun PresetGrid(channel: InputChannel, caps: Capabilities, columns: Int) {
    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
        PRESETS.chunked(columns).forEach { rowPresets ->
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(8.dp),
            ) {
                rowPresets.forEach { preset ->
                    val enabled = if (preset.consumer) caps.consumer else caps.macros
                    Button(
                        onClick = { channel.send(InputEvent.HotkeyTrigger(preset.id)) },
                        enabled = enabled,
                        modifier = Modifier
                            .weight(1f)
                            .height(56.dp),
                        colors = ButtonDefaults.buttonColors(),
                    ) {
                        Text(preset.label, style = MaterialTheme.typography.bodyMedium)
                    }
                }
                // 末行补齐占位，保持网格对齐
                repeat(columns - rowPresets.size) {
                    Spacer(modifier = Modifier.weight(1f))
                }
            }
        }

        Text(
            text = when {
                caps.consumer && caps.macros -> "点击发送 HOTKEY → PC 端映射表注入（hotkeys.json 可改键序）"
                !caps.consumer && !caps.macros -> "等待 PC 握手…（能力门控：媒体键=CONSUMER，键序=MACROS）"
                !caps.consumer -> "PC 不支持媒体键（CONSUMER 位未开启），相关按钮已禁用"
                else -> "PC 不支持键序注入（MACROS 位未开启），相关按钮已禁用"
            },
            style = MaterialTheme.typography.bodySmall,
        )
    }
}

/** 自定义网格：null 占位表示「＋添加」块（未到上限时附在末尾）。 */
@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun CustomGrid(
    channel: InputChannel,
    customHotkeys: List<CustomHotkey>,
    columns: Int,
    onAddCustom: () -> Unit,
    onEditCustom: (CustomHotkey) -> Unit,
) {
    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
        val cells = customHotkeys +
            if (customHotkeys.size < MAX_CUSTOM_HOTKEYS) listOf<CustomHotkey?>(null) else emptyList()
        cells.chunked(columns).forEach { rowCells ->
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(8.dp),
            ) {
                rowCells.forEach { cell ->
                    if (cell == null) {
                        OutlinedButton(
                            onClick = onAddCustom,
                            modifier = Modifier
                                .weight(1f)
                                .height(56.dp),
                        ) {
                            Text("＋ 添加", style = MaterialTheme.typography.bodyMedium)
                        }
                    } else {
                        Box(
                            modifier = Modifier
                                .weight(1f)
                                .height(56.dp)
                                .clip(RoundedCornerShape(12.dp))
                                .background(MaterialTheme.colorScheme.primary)
                                .combinedClickable(
                                    onClick = { channel.send(InputEvent.HotkeyKeys(cell.steps)) },
                                    onLongClick = { onEditCustom(cell) },
                                ),
                            contentAlignment = Alignment.Center,
                        ) {
                            Text(
                                cell.label,
                                style = MaterialTheme.typography.bodyMedium,
                                color = MaterialTheme.colorScheme.onPrimary,
                                maxLines = 1,
                                overflow = TextOverflow.Ellipsis,
                            )
                        }
                    }
                }
                repeat(columns - rowCells.size) {
                    Spacer(modifier = Modifier.weight(1f))
                }
            }
        }
    }
}

package com.fennectools.feature.workspace

import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.FilterChip
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import com.fennectools.core.protocol.Capabilities
import com.fennectools.core.workspace.*

// 摇杆属性分区：输出模式、死区、五向按住绑定与选键面板。

@OptIn(ExperimentalFoundationApi::class)
@Composable
internal fun JoystickSection(
    joystick: Joystick,
    caps: Capabilities,
    onConfigChange: (JoystickConfig) -> Unit,
    onEditSlot: (JoystickSlot) -> Unit,
) {
    val config = joystick.config
    val axisMode = config.output == JoystickOutput.GAMEPAD_AXIS
    // 输出模式二选（0.23.0，互斥）：轴 chip 在缺 bit8 时禁用 + 降级文案（对齐手柄区措辞）
    Row(
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Text("输出", style = MaterialTheme.typography.labelMedium)
        FilterChip(
            selected = !axisMode,
            onClick = { onConfigChange(config.copy(output = JoystickOutput.KEYS)) },
            label = { Text("按键绑定") },
            modifier = Modifier.testTag(JOYSTICK_OUTPUT_KEYS_CHIP_TAG),
        )
        FilterChip(
            selected = axisMode,
            enabled = caps.gamepadAxis,
            onClick = { onConfigChange(config.copy(output = JoystickOutput.GAMEPAD_AXIS)) },
            label = { Text("手柄摇杆轴") },
            modifier = Modifier.testTag(JOYSTICK_OUTPUT_AXIS_CHIP_TAG),
        )
    }
    if (!caps.gamepadAxis) {
        Text(
            "PC 端虚拟手柄不可用（未安装 ViGEmBus 驱动）——安装驱动并重连后启用",
            style = MaterialTheme.typography.bodySmall,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
        )
    }
    Row(
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Text("死区", style = MaterialTheme.typography.labelMedium)
        QuantizedSlider(
            value = config.deadZonePercent.toFloat(),
            onValueChange = { onConfigChange(config.copy(deadZonePercent = it.toInt())) },
            range = JoystickConfig.DEAD_ZONE_MIN_PERCENT.toFloat()..JoystickConfig.DEAD_ZONE_MAX_PERCENT.toFloat(),
            step = 5f,
            modifier = Modifier.weight(1f).testTag(JOYSTICK_DEADZONE_SLIDER_TAG),
        )
        Text("${config.deadZonePercent}%", style = MaterialTheme.typography.labelMedium)
    }
    Text(
        if (axisMode) {
            "推杆=虚拟手柄左摇杆轴模拟量（推满拉满、死区内回中；绑定槽位不生效）"
        } else {
            "推住方向=按住绑定键（松手/回中抬起，类似 WASD）；斜向自动组合相邻两键"
        },
        style = MaterialTheme.typography.bodySmall,
        color = MaterialTheme.colorScheme.onSurfaceVariant,
    )
    if (!axisMode) {
        JoystickBindingRow(
            label = "上",
            binding = config.up,
            modifier = Modifier.testTag(JOYSTICK_UP_ROW_TAG),
            onClick = { onEditSlot(JoystickSlot.UP) },
            onClear = { onConfigChange(config.copy(up = null)) },
        )
        JoystickBindingRow(
            label = "下",
            binding = config.down,
            modifier = Modifier.testTag(JOYSTICK_DOWN_ROW_TAG),
            onClick = { onEditSlot(JoystickSlot.DOWN) },
            onClear = { onConfigChange(config.copy(down = null)) },
        )
        JoystickBindingRow(
            label = "左",
            binding = config.left,
            modifier = Modifier.testTag(JOYSTICK_LEFT_ROW_TAG),
            onClick = { onEditSlot(JoystickSlot.LEFT) },
            onClear = { onConfigChange(config.copy(left = null)) },
        )
        JoystickBindingRow(
            label = "右",
            binding = config.right,
            modifier = Modifier.testTag(JOYSTICK_RIGHT_ROW_TAG),
            onClick = { onEditSlot(JoystickSlot.RIGHT) },
            onClear = { onConfigChange(config.copy(right = null)) },
        )
        JoystickBindingRow(
            label = "中心（按住）",
            binding = config.center,
            modifier = Modifier.testTag(JOYSTICK_CENTER_ROW_TAG),
            onClick = { onEditSlot(JoystickSlot.CENTER) },
            onClear = { onConfigChange(config.copy(center = null)) },
        )
    }
}
// ---------- 摇杆选键（自 JoystickConfigSheet 迁入，渲染不变） ----------

/** 摇杆按住式绑定行（0.22.0 槽位类型化为 [HeldBinding]；布局遵循 BindingRow 教训：Spacer 占位、行尾清除按钮不抢行点击）。 */
@OptIn(ExperimentalFoundationApi::class)
@Composable
internal fun JoystickBindingRow(
    label: String,
    binding: HeldBinding?,
    onClick: () -> Unit,
    onClear: () -> Unit,
    modifier: Modifier = Modifier,
) {
    Row(
        modifier = modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(8.dp))
            .background(MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.5f))
            .clickable(onClick = onClick)
            .padding(horizontal = 12.dp, vertical = 10.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(label, style = MaterialTheme.typography.bodyMedium)
        Spacer(modifier = Modifier.weight(1f))
        Text(
            binding?.label() ?: HotkeyBinding.LABEL_UNBOUND,
            style = MaterialTheme.typography.bodyMedium,
            color = if (binding == null) MaterialTheme.colorScheme.onSurfaceVariant else MaterialTheme.colorScheme.onSurface,
        )
        TextButton(onClick = onClear) { Text("清除") }
    }
}

/**
 * 分组按住式选键面板（FilterChip 流式布局；current=当前槽位绑定，选中态回显）。
 * 0.22.0 追加手柄按键区（[HeldBinding.Gamepad]，caps.gamepadBtn 门控——未装 ViGEmBus
 * 驱动时降级文案，措辞对齐 KeyPickList 手柄区）。
 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
internal fun JoystickKeyPickList(
    caps: Capabilities,
    current: HeldBinding?,
    onPick: (HeldBinding) -> Unit,
    onBack: () -> Unit,
) {
    Column(
        modifier = Modifier.fillMaxWidth(),
        verticalArrangement = Arrangement.spacedBy(4.dp),
    ) {
        Text("选择按键（按住语义，单键）", style = MaterialTheme.typography.titleMedium)
        JoystickKeys.GROUPED.forEach { (group, keys) ->
            Text(group, style = MaterialTheme.typography.titleSmall, modifier = Modifier.padding(top = 8.dp))
            FlowRow(
                horizontalArrangement = Arrangement.spacedBy(8.dp),
            ) {
                keys.forEach { key ->
                    FilterChip(
                        selected = current == HeldBinding.Key(key.usage),
                        onClick = { onPick(HeldBinding.Key(key.usage)) },
                        label = { Text(key.label) },
                    )
                }
            }
        }
        Text("手柄按键（按住式）", style = MaterialTheme.typography.titleSmall, modifier = Modifier.padding(top = 8.dp))
        if (!caps.gamepadBtn) {
            Text(
                "PC 端虚拟手柄不可用（未安装 ViGEmBus 驱动）——安装驱动并重连后启用",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        } else {
            FlowRow(
                horizontalArrangement = Arrangement.spacedBy(8.dp),
            ) {
                GamepadButtons.ALL.forEach { button ->
                    FilterChip(
                        selected = current == HeldBinding.Gamepad(button.id),
                        onClick = { onPick(HeldBinding.Gamepad(button.id)) },
                        label = { Text(button.label) },
                        modifier = Modifier.testTag(JOYSTICK_PICK_GAMEPAD_CHIP_PREFIX + button.id),
                    )
                }
            }
        }
        TextButton(
            onClick = onBack,
            modifier = Modifier.align(Alignment.End).padding(top = 8.dp),
        ) { Text("返回") }
    }
}

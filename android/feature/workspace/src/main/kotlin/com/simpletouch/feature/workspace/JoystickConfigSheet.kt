package com.simpletouch.feature.workspace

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
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.FilterChip
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Slider
import androidx.compose.material3.Surface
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
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import kotlin.math.roundToInt

/**
 * 摇杆配置弹层（0.14.0；居中 Dialog 呈现）：死区滑杆（[JoystickConfig.DEAD_ZONE_MIN_PERCENT]–
 * [JoystickConfig.DEAD_ZONE_MAX_PERCENT]% 5% 步进）+ 上/下/左/右/中心五条单键绑定行
 * （按住式语义，绑定来自 [JoystickKeys] 目录，与 knob/wheel 的预置/自定义键序绑定不同）。
 * 添加按键 picker 的新建流程与编辑态「摇杆设置」共用。
 *
 * 选键在**同一弹层内切换内容**，不叠二级弹窗（嵌套弹窗 compose test 索引不到——0.12.0 实测，
 * 任务继承.md 经验 #36）；绑定行布局全 fill 权重（经验 #37）。
 */
@Composable
internal fun JoystickConfigSheet(
    initial: JoystickConfig,
    isCreate: Boolean,
    onConfirm: (JoystickConfig) -> Unit,
    onDismiss: () -> Unit,
) {
    var config by remember(initial) { mutableStateOf(initial) }
    var pickingSlot by remember { mutableStateOf<JoystickSlot?>(null) }
    Dialog(
        onDismissRequest = {
            // 选键态返回键/点外部=回到配置面板；配置态=关闭弹层
            if (pickingSlot != null) pickingSlot = null else onDismiss()
        },
    ) {
        Surface(shape = RoundedCornerShape(16.dp), color = MaterialTheme.colorScheme.surface) {
            if (pickingSlot == null) {
                Column(
                    modifier = Modifier.fillMaxWidth()
                        .heightIn(max = CONFIG_DIALOG_MAX_HEIGHT)
                        .verticalScroll(rememberScrollState())
                        .padding(16.dp),
                    verticalArrangement = Arrangement.spacedBy(8.dp),
                ) {
                    Text(if (isCreate) "添加摇杆" else "摇杆设置", style = MaterialTheme.typography.titleMedium)
                    Row(
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.spacedBy(8.dp),
                    ) {
                        Text("死区", style = MaterialTheme.typography.labelMedium)
                        Slider(
                            value = config.deadZonePercent.toFloat(),
                            onValueChange = { value ->
                                config = config.copy(
                                    deadZonePercent = ((value / 5f).roundToInt() * 5)
                                        .coerceIn(JoystickConfig.DEAD_ZONE_MIN_PERCENT, JoystickConfig.DEAD_ZONE_MAX_PERCENT),
                                )
                            },
                            valueRange = JoystickConfig.DEAD_ZONE_MIN_PERCENT.toFloat()..JoystickConfig.DEAD_ZONE_MAX_PERCENT.toFloat(),
                            steps = (JoystickConfig.DEAD_ZONE_MAX_PERCENT - JoystickConfig.DEAD_ZONE_MIN_PERCENT) / 5 - 1,
                            modifier = Modifier.weight(1f).testTag(JOYSTICK_DEADZONE_SLIDER_TAG),
                        )
                        Text("${config.deadZonePercent}%", style = MaterialTheme.typography.labelMedium)
                    }
                    Text(
                        "推住方向=按住绑定键（松手/回中抬起，类似 WASD）；斜向自动组合相邻两键",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                    JoystickBindingRow(
                        label = "上",
                        usage = config.up,
                        modifier = Modifier.testTag(JOYSTICK_UP_ROW_TAG),
                        onClick = { pickingSlot = JoystickSlot.UP },
                        onClear = { config = config.copy(up = null) },
                    )
                    JoystickBindingRow(
                        label = "下",
                        usage = config.down,
                        modifier = Modifier.testTag(JOYSTICK_DOWN_ROW_TAG),
                        onClick = { pickingSlot = JoystickSlot.DOWN },
                        onClear = { config = config.copy(down = null) },
                    )
                    JoystickBindingRow(
                        label = "左",
                        usage = config.left,
                        modifier = Modifier.testTag(JOYSTICK_LEFT_ROW_TAG),
                        onClick = { pickingSlot = JoystickSlot.LEFT },
                        onClear = { config = config.copy(left = null) },
                    )
                    JoystickBindingRow(
                        label = "右",
                        usage = config.right,
                        modifier = Modifier.testTag(JOYSTICK_RIGHT_ROW_TAG),
                        onClick = { pickingSlot = JoystickSlot.RIGHT },
                        onClear = { config = config.copy(right = null) },
                    )
                    JoystickBindingRow(
                        label = "中心（按住）",
                        usage = config.center,
                        modifier = Modifier.testTag(JOYSTICK_CENTER_ROW_TAG),
                        onClick = { pickingSlot = JoystickSlot.CENTER },
                        onClear = { config = config.copy(center = null) },
                    )
                    Row(
                        horizontalArrangement = Arrangement.spacedBy(8.dp),
                        modifier = Modifier.align(Alignment.End),
                    ) {
                        TextButton(onClick = onDismiss) { Text("取消") }
                        Button(onClick = { onConfirm(config.normalized()) }) {
                            Text(if (isCreate) "放置" else "确定")
                        }
                    }
                }
            } else {
                // 滚动容器提升到弹层层（JoystickKeyPickList 自身不再带 scroll，经验同 #36 单滚动容器）
                Column(
                    modifier = Modifier.fillMaxWidth()
                        .heightIn(max = CONFIG_DIALOG_MAX_HEIGHT)
                        .verticalScroll(rememberScrollState()),
                ) {
                    JoystickKeyPickList(
                        current = when (pickingSlot) {
                            JoystickSlot.UP -> config.up
                            JoystickSlot.DOWN -> config.down
                            JoystickSlot.LEFT -> config.left
                            JoystickSlot.RIGHT -> config.right
                            JoystickSlot.CENTER -> config.center
                            null -> null
                        },
                        onPick = { usage ->
                            config = when (pickingSlot) {
                                JoystickSlot.UP -> config.copy(up = usage)
                                JoystickSlot.DOWN -> config.copy(down = usage)
                                JoystickSlot.LEFT -> config.copy(left = usage)
                                JoystickSlot.RIGHT -> config.copy(right = usage)
                                JoystickSlot.CENTER -> config.copy(center = usage)
                                null -> config
                            }
                            pickingSlot = null
                        },
                        onBack = { pickingSlot = null },
                    )
                }
            }
        }
    }
}

/** 绑定行指向的配置槽位。 */
private enum class JoystickSlot { UP, DOWN, LEFT, RIGHT, CENTER }

/** 单键绑定行（布局遵循 BindingRow 教训：Spacer 占位、行尾清除按钮不抢行点击）。 */
@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun JoystickBindingRow(
    label: String,
    usage: Int?,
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
            JoystickKeys.labelOrInvalid(usage),
            style = MaterialTheme.typography.bodyMedium,
            color = if (usage == null) MaterialTheme.colorScheme.onSurfaceVariant else MaterialTheme.colorScheme.onSurface,
        )
        TextButton(onClick = onClear) { Text("清除") }
    }
}

/** 分组单键选键面板（FilterChip 流式布局；current=当前槽位绑定，选中态回显）。 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun JoystickKeyPickList(
    current: Int?,
    onPick: (Int) -> Unit,
    onBack: () -> Unit,
) {
    Column(
        modifier = Modifier.fillMaxWidth().padding(16.dp),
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
                        selected = current == key.usage,
                        onClick = { onPick(key.usage) },
                        label = { Text(key.label) },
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

/** 摇杆配置弹层 testTag（androidTest 定位）。 */
const val JOYSTICK_DEADZONE_SLIDER_TAG = "workspace_joystick_deadzone_slider"
const val JOYSTICK_UP_ROW_TAG = "workspace_joystick_up_row"
const val JOYSTICK_DOWN_ROW_TAG = "workspace_joystick_down_row"
const val JOYSTICK_LEFT_ROW_TAG = "workspace_joystick_left_row"
const val JOYSTICK_RIGHT_ROW_TAG = "workspace_joystick_right_row"
const val JOYSTICK_CENTER_ROW_TAG = "workspace_joystick_center_row"

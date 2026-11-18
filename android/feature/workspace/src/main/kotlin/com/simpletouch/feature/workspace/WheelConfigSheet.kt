package com.simpletouch.feature.workspace

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.material3.Button
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilterChip
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.Slider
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
import androidx.compose.ui.unit.dp
import com.simpletouch.protocol.Capabilities
import com.simpletouch.protocol.CustomHotkey
import kotlin.math.roundToInt

/**
 * 滚轮配置底部弹层（0.13.0）：朝向二选一（纵向/横向，切换保留两向绑定、仅行标签变化）+
 * 灵敏度滑杆（[WheelConfig.STEP_MIN_DP]–[WheelConfig.STEP_MAX_DP] dp、8dp 步进）+
 * 方向绑定行（标签随朝向：向上/向下 或 向左/向右）。添加按键 picker 的新建流程与
 * 编辑态「滚轮设置」共用。
 *
 * 选键（预置键+自定义快捷键，复用 [KeyPickList]，caps 门控一致）在**同一弹层内切换内容**，
 * 不叠 Dialog（弹层上叠弹窗不可靠——0.12.0 instrumentation 实测索引不到嵌套弹窗）。
 */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
internal fun WheelConfigSheet(
    initial: WheelConfig,
    caps: Capabilities,
    customHotkeys: List<CustomHotkey>,
    isCreate: Boolean,
    onConfirm: (WheelConfig) -> Unit,
    onDismiss: () -> Unit,
) {
    var config by remember(initial) { mutableStateOf(initial) }
    var pickingDirection by remember { mutableStateOf<WheelDirection?>(null) }
    ModalBottomSheet(
        onDismissRequest = {
            // 选键态返回键/滑关=回到配置面板；配置态=关闭弹层
            if (pickingDirection != null) pickingDirection = null else onDismiss()
        },
    ) {
        if (pickingDirection == null) {
            Column(
                modifier = Modifier.fillMaxWidth().padding(16.dp),
                verticalArrangement = Arrangement.spacedBy(8.dp),
            ) {
                Text(if (isCreate) "添加滚轮" else "滚轮设置", style = MaterialTheme.typography.titleMedium)
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                ) {
                    Text("方向", style = MaterialTheme.typography.labelMedium)
                    FilterChip(
                        selected = config.orientation == WheelOrientation.VERTICAL,
                        onClick = { config = config.copy(orientation = WheelOrientation.VERTICAL) },
                        label = { Text("纵向") },
                        modifier = Modifier.testTag(WHEEL_ORIENTATION_VERTICAL_TAG),
                    )
                    FilterChip(
                        selected = config.orientation == WheelOrientation.HORIZONTAL,
                        onClick = { config = config.copy(orientation = WheelOrientation.HORIZONTAL) },
                        label = { Text("横向") },
                        modifier = Modifier.testTag(WHEEL_ORIENTATION_HORIZONTAL_TAG),
                    )
                }
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                ) {
                    Text("灵敏度", style = MaterialTheme.typography.labelMedium)
                    Slider(
                        value = config.stepDp.toFloat(),
                        onValueChange = { value ->
                            config = config.copy(
                                stepDp = ((value / 8f).roundToInt() * 8)
                                    .coerceIn(WheelConfig.STEP_MIN_DP, WheelConfig.STEP_MAX_DP),
                            )
                        },
                        valueRange = WheelConfig.STEP_MIN_DP.toFloat()..WheelConfig.STEP_MAX_DP.toFloat(),
                        steps = (WheelConfig.STEP_MAX_DP - WheelConfig.STEP_MIN_DP) / 8 - 1,
                        modifier = Modifier.weight(1f).testTag(WHEEL_STEP_SLIDER_TAG),
                    )
                    Text("${config.stepDp}dp/格", style = MaterialTheme.typography.labelMedium)
                }
                Text(
                    "每滑过 ${config.stepDp}dp 触发一次绑定按键；手抬起后重新计段",
                    style = MaterialTheme.typography.bodySmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
                val horizontal = config.orientation == WheelOrientation.HORIZONTAL
                val posLabel = if (horizontal) "向左" else "向上"
                val negLabel = if (horizontal) "向右" else "向下"
                BindingRow(
                    label = posLabel,
                    binding = config.positive,
                    customHotkeys = customHotkeys,
                    modifier = Modifier.testTag(WHEEL_POSITIVE_ROW_TAG),
                    onClick = { pickingDirection = WheelDirection.POSITIVE },
                    onClear = { config = config.copy(positive = null) },
                )
                BindingRow(
                    label = negLabel,
                    binding = config.negative,
                    customHotkeys = customHotkeys,
                    modifier = Modifier.testTag(WHEEL_NEGATIVE_ROW_TAG),
                    onClick = { pickingDirection = WheelDirection.NEGATIVE },
                    onClear = { config = config.copy(negative = null) },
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
                Spacer(modifier = Modifier.size(8.dp))
            }
        } else {
            Column(
                modifier = Modifier.fillMaxWidth().padding(16.dp),
                verticalArrangement = Arrangement.spacedBy(4.dp),
            ) {
                Text("选择按键", style = MaterialTheme.typography.titleMedium)
                KeyPickList(
                    caps = caps,
                    customHotkeys = customHotkeys,
                    onPick = { kind, refId ->
                        val binding = KnobBinding(kind, refId)
                        config = if (pickingDirection == WheelDirection.POSITIVE) {
                            config.copy(positive = binding)
                        } else {
                            config.copy(negative = binding)
                        }
                        pickingDirection = null
                    },
                )
                TextButton(
                    onClick = { pickingDirection = null },
                    modifier = Modifier.align(Alignment.End),
                ) { Text("返回") }
            }
        }
    }
}

private enum class WheelDirection { POSITIVE, NEGATIVE }

/** 滚轮配置弹层 testTag（androidTest 定位）。 */
const val WHEEL_ORIENTATION_VERTICAL_TAG = "workspace_wheel_orientation_vertical"
const val WHEEL_ORIENTATION_HORIZONTAL_TAG = "workspace_wheel_orientation_horizontal"
const val WHEEL_STEP_SLIDER_TAG = "workspace_wheel_step_slider"
const val WHEEL_POSITIVE_ROW_TAG = "workspace_wheel_pos_row"
const val WHEEL_NEGATIVE_ROW_TAG = "workspace_wheel_neg_row"

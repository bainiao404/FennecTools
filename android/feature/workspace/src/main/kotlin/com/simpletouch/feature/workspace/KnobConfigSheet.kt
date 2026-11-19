package com.simpletouch.feature.workspace

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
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
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import com.simpletouch.protocol.Capabilities
import com.simpletouch.protocol.CustomHotkey
import kotlin.math.roundToInt

/**
 * 旋钮配置弹层（0.12.0；居中 Dialog 呈现）：灵敏度滑杆（[KnobConfig.STEP_MIN_DEGREES]–[KnobConfig.STEP_MAX_DEGREES]°
 * 5° 步进）+ 顺/逆时针方向绑定行。添加按键 picker 的新建流程与编辑态「旋钮设置」共用。
 *
 * 选键（预置键+自定义快捷键，复用 [KeyPickList]，caps 门控一致）在**同一弹层内切换内容**，
 * 不叠二级弹窗（嵌套弹窗 compose test 索引不到——0.12.0 instrumentation 实测）。
 */
@Composable
internal fun KnobConfigSheet(
    initial: KnobConfig,
    caps: Capabilities,
    customHotkeys: List<CustomHotkey>,
    isCreate: Boolean,
    onConfirm: (KnobConfig) -> Unit,
    onDismiss: () -> Unit,
) {
    var config by remember(initial) { mutableStateOf(initial) }
    var pickingDirection by remember { mutableStateOf<KnobDirection?>(null) }
    Dialog(
        onDismissRequest = {
            // 选键态返回键/点外部=回到配置面板；配置态=关闭弹层
            if (pickingDirection != null) pickingDirection = null else onDismiss()
        },
    ) {
        Surface(shape = RoundedCornerShape(16.dp), color = MaterialTheme.colorScheme.surface) {
            if (pickingDirection == null) {
                Column(
                    modifier = Modifier.fillMaxWidth()
                        .heightIn(max = CONFIG_DIALOG_MAX_HEIGHT)
                        .verticalScroll(rememberScrollState())
                        .padding(16.dp),
                    verticalArrangement = Arrangement.spacedBy(8.dp),
                ) {
                    Text(if (isCreate) "添加旋钮" else "旋钮设置", style = MaterialTheme.typography.titleMedium)
                    Row(
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.spacedBy(8.dp),
                    ) {
                        Text("灵敏度", style = MaterialTheme.typography.labelMedium)
                        Slider(
                            value = config.stepDegrees.toFloat(),
                            onValueChange = { value ->
                                config = config.copy(
                                    stepDegrees = ((value / 5f).roundToInt() * 5)
                                        .coerceIn(KnobConfig.STEP_MIN_DEGREES, KnobConfig.STEP_MAX_DEGREES),
                                )
                            },
                            valueRange = KnobConfig.STEP_MIN_DEGREES.toFloat()..KnobConfig.STEP_MAX_DEGREES.toFloat(),
                            steps = (KnobConfig.STEP_MAX_DEGREES - KnobConfig.STEP_MIN_DEGREES) / 5 - 1,
                            modifier = Modifier.weight(1f).testTag(KNOB_STEP_SLIDER_TAG),
                        )
                        Text("${config.stepDegrees}°/步", style = MaterialTheme.typography.labelMedium)
                    }
                    Text(
                        "每转过 ${config.stepDegrees}° 触发一次绑定按键；手抬起后重新计段",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                    BindingRow(
                        label = "顺时针",
                        binding = config.cw,
                        customHotkeys = customHotkeys,
                        modifier = Modifier.testTag(KNOB_CW_ROW_TAG),
                        onClick = { pickingDirection = KnobDirection.CW },
                        onClear = { config = config.copy(cw = null) },
                    )
                    BindingRow(
                        label = "逆时针",
                        binding = config.ccw,
                        customHotkeys = customHotkeys,
                        modifier = Modifier.testTag(KNOB_CCW_ROW_TAG),
                        onClick = { pickingDirection = KnobDirection.CCW },
                        onClear = { config = config.copy(ccw = null) },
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
                Column(
                    modifier = Modifier.fillMaxWidth()
                        .heightIn(max = CONFIG_DIALOG_MAX_HEIGHT)
                        .verticalScroll(rememberScrollState())
                        .padding(16.dp),
                    verticalArrangement = Arrangement.spacedBy(4.dp),
                ) {
                    Text("选择按键", style = MaterialTheme.typography.titleMedium)
                    KeyPickList(
                        caps = caps,
                        customHotkeys = customHotkeys,
                        onPick = { kind, refId ->
                            val binding = KnobBinding(kind, refId)
                            config = if (pickingDirection == KnobDirection.CW) {
                                config.copy(cw = binding)
                            } else {
                                config.copy(ccw = binding)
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
}

private enum class KnobDirection { CW, CCW }

/** 旋钮配置弹层 testTag（androidTest 定位）。 */
const val KNOB_STEP_SLIDER_TAG = "workspace_knob_step_slider"
const val KNOB_CW_ROW_TAG = "workspace_knob_cw_row"
const val KNOB_CCW_ROW_TAG = "workspace_knob_ccw_row"

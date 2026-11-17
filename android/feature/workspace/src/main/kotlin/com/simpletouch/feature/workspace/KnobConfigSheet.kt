package com.simpletouch.feature.workspace

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Button
import androidx.compose.material3.ExperimentalMaterial3Api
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
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.simpletouch.protocol.Capabilities
import com.simpletouch.protocol.CustomHotkey
import kotlin.math.roundToInt

/**
 * 旋钮配置底部弹层（0.12.0）：灵敏度滑杆（[KnobConfig.STEP_MIN_DEGREES]–[KnobConfig.STEP_MAX_DEGREES]°
 * 5° 步进）+ 顺/逆时针方向绑定行。添加按键 picker 的新建流程与编辑态「旋钮设置」共用。
 *
 * 选键（预置键+自定义快捷键，复用 [KeyPickList]，caps 门控一致）在**同一弹层内切换内容**，
 * 不叠 Dialog（弹层上叠弹窗不可靠——0.12.0 instrumentation 实测索引不到嵌套弹窗）。
 */
@OptIn(ExperimentalMaterial3Api::class)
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

private enum class KnobDirection { CW, CCW }

/** 方向绑定行：左侧方向名，右侧当前绑定 label（未绑定/已失效灰显）+ 清除按钮。 */
@Composable
private fun BindingRow(
    label: String,
    binding: KnobBinding?,
    customHotkeys: List<CustomHotkey>,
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
            .padding(horizontal = 12.dp, vertical = 6.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        // 权重全部 fill=true：「清除」恒钉在行右端（fill=false 的未用满份额会留在行尾，
        // 把按钮推到行中心吃掉行点击——0.12.0 instrumentation 实测）
        Text(label, style = MaterialTheme.typography.bodyMedium)
        Spacer(modifier = Modifier.weight(1f))
        Text(
            bindingLabel(binding, customHotkeys),
            style = MaterialTheme.typography.labelMedium,
            color = if (binding == null) {
                MaterialTheme.colorScheme.onSurfaceVariant
            } else {
                MaterialTheme.colorScheme.onSurface
            },
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
            textAlign = androidx.compose.ui.text.style.TextAlign.End,
            modifier = Modifier.weight(3f),
        )
        TextButton(onClick = onClear) { Text("清除") }
    }
}

private fun bindingLabel(binding: KnobBinding?, customHotkeys: List<CustomHotkey>): String =
    when (binding?.kind) {
        ButtonKind.PRESET -> WorkspacePresets.byId(binding.refId)?.label ?: "已失效"
        ButtonKind.CUSTOM -> customHotkeys.firstOrNull { it.id == binding.refId }?.label ?: "已失效"
        else -> "未绑定"
    }

/** 旋钮配置弹层 testTag（androidTest 定位）。 */
const val KNOB_STEP_SLIDER_TAG = "workspace_knob_step_slider"
const val KNOB_CW_ROW_TAG = "workspace_knob_cw_row"
const val KNOB_CCW_ROW_TAG = "workspace_knob_ccw_row"

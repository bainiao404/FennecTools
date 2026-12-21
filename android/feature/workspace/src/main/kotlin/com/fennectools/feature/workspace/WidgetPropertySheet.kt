package com.fennectools.feature.workspace

import com.fennectools.core.workspace.*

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
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.FilterChip
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.RadioButton
import androidx.compose.material3.Switch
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
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import com.fennectools.core.designsystem.MiTokens
import com.fennectools.core.protocol.Capabilities
import com.fennectools.core.protocol.CustomHotkey

/**
 * 统一属性面板（0.19.0）：选中组件的全部可编辑属性按类型分组一处编辑——绑定/形状/图标/
 * 音效/震动（点按组件）、灵敏度/方向绑定/反馈（旋钮/滚轮）、死区/五向绑定（摇杆）；
 * 尺寸编辑在画布缩放手柄（[ResizeHandleOverlay]），不在面板。
 *
 * - 资源选择（选键/图标/音效/震动）为**同弹层内切面板**（0.12.0 经验 #36——嵌套弹窗
 *   compose test 索引不到），内切态点外部/返回键先回主面板再关弹层
 * - 全部改动**实时回写草稿**（SchemeOps 定点操作，钳制随操作收口），「完成」仅关闭——
 *   替代旧三张 ConfigSheet 的确认制与工具栏散装入口（图标/音效/震动/类型设置）
 * - 面板从当前草稿渲染（[widget] 由调用方每次重组传入），实时编辑所见即所得
 */

/** 属性面板 testTag（androidTest 定位）。 */
const val WIDGET_PROPERTY_SHEET_TAG = "workspace_property_sheet"

// ---------- 以下 testTag 值与 0.18.0 及之前保持一致（自三张 ConfigSheet 迁入） ----------

/** 旋钮配置区 testTag（androidTest 定位）。 */
const val KNOB_STEP_SLIDER_TAG = "workspace_knob_step_slider"
const val KNOB_CW_ROW_TAG = "workspace_knob_cw_row"
const val KNOB_CCW_ROW_TAG = "workspace_knob_ccw_row"

/** 滚轮配置区 testTag（androidTest 定位）。 */
const val WHEEL_ORIENTATION_VERTICAL_TAG = "workspace_wheel_orientation_vertical"
const val WHEEL_ORIENTATION_HORIZONTAL_TAG = "workspace_wheel_orientation_horizontal"
const val WHEEL_STEP_SLIDER_TAG = "workspace_wheel_step_slider"
const val WHEEL_POSITIVE_ROW_TAG = "workspace_wheel_pos_row"
const val WHEEL_NEGATIVE_ROW_TAG = "workspace_wheel_neg_row"

/** 摇杆配置区 testTag（androidTest 定位）。 */
const val JOYSTICK_DEADZONE_SLIDER_TAG = "workspace_joystick_deadzone_slider"
const val JOYSTICK_UP_ROW_TAG = "workspace_joystick_up_row"
const val JOYSTICK_DOWN_ROW_TAG = "workspace_joystick_down_row"

/** 磁贴板配置区 testTag（0.42.0）。 */
const val TILE_BOARD_FOLLOW_ROW_TAG = "workspace_tile_board_follow"
const val TILE_BOARD_ROW_PREFIX = "workspace_tile_board_row_"
const val JOYSTICK_LEFT_ROW_TAG = "workspace_joystick_left_row"
const val JOYSTICK_RIGHT_ROW_TAG = "workspace_joystick_right_row"
const val JOYSTICK_CENTER_ROW_TAG = "workspace_joystick_center_row"

/** 摇杆选键面板手柄区 chip testTag 前缀（0.22.0，后接 GamepadButton id）。 */
const val JOYSTICK_PICK_GAMEPAD_CHIP_PREFIX = "workspace_joystick_pick_gp_"

/** 摇杆输出模式 chip testTag（0.23.0 轴模式）。 */
const val JOYSTICK_OUTPUT_KEYS_CHIP_TAG = "workspace_joystick_output_keys_chip"
const val JOYSTICK_OUTPUT_AXIS_CHIP_TAG = "workspace_joystick_output_axis_chip"

/** 任务栏配置区 testTag（0.25.0：图标大小滑杆+堆叠开关）。 */
const val TASKBAR_ICON_SIZE_SLIDER_TAG = "workspace_taskbar_icon_size_slider"
const val TASKBAR_STACK_SWITCH_TAG = "workspace_taskbar_stack_switch"

/** 文件夹分区 tags（0.36.0；完整 tag=前缀+模式/绑定/动作）。 */
const val FOLDER_MODE_CHIP_PREFIX = "workspace_folder_mode_"
const val FOLDER_BIND_CHIP_PREFIX = "workspace_folder_bind_"
const val FOLDER_TAP_CHIP_PREFIX = "workspace_folder_tap_"
const val FOLDER_BIND_AUTO_TAG = "workspace_folder_bind_auto"

/** 内切面板状态机：主面板 ↔ 选键/图标/音效/震动（同弹层内容切换，不叠二级弹窗）。 */
private sealed interface PropertyPane {
    data object Main : PropertyPane

    /** 绑定选键（预置/自定义）：[BindingTarget] 决定回写槽位，[placedKeys] 过滤已放置键。 */
    data class BindingPick(val target: BindingTarget, val placedKeys: Set<Any>) : PropertyPane

    /** 摇杆按住式选键（[HeldBinding] 域：单键/手柄键，与点按域 HotkeyBinding 不同源）。 */
    data class JoystickPick(val slot: JoystickSlot) : PropertyPane
    data object IconPick : PropertyPane
    data object SoundPick : PropertyPane
    data object VibePick : PropertyPane
}

/** 绑定回写槽位（点按组件触发 / 旋钮顺逆时针 / 滚轮正负方向）。 */
private sealed interface BindingTarget {
    data object ActionTrigger : BindingTarget
    data object KnobCW : BindingTarget
    data object KnobCCW : BindingTarget
    data object WheelPositive : BindingTarget
    data object WheelNegative : BindingTarget
}

/** 摇杆绑定行指向的配置槽位（0.14.0 语义自 JoystickConfigSheet 迁入）。 */
internal enum class JoystickSlot { UP, DOWN, LEFT, RIGHT, CENTER }

/** 面板标题（组件类型中文名 + 「属性」）。 */
private fun widgetTitle(widget: CanvasWidget): String = when (widget) {
    is Action -> if (widget.trigger == null) "文本组件属性" else "按键属性"
    is Knob -> "旋钮属性"
    is Wheel -> "滚轮属性"
    is Joystick -> "摇杆属性"
    is Taskbar -> "任务栏属性"
    is Clipboard -> "剪贴板属性"
    is Folder -> "文件夹属性"
    is TileBoard -> "磁贴板属性"
}

@Composable
internal fun WidgetPropertySheet(
    widget: CanvasWidget,
    scheme: LayoutScheme,
    pageIndex: Int,
    caps: Capabilities,
    customHotkeys: List<CustomHotkey>,
    sound: SoundPort,
    icon: IconPort,
    vibe: VibePort,
    /** PC 共享文件夹快照（0.36.0 文件夹绑定选择；断线/不支持时为空）。 */
    folderRoots: List<FolderRoot> = emptyList(),
    /** PC 磁贴板快照摘要（0.42.0 板绑定选择；断线/未同步时为空）。 */
    tileBoards: List<TileBoardSummary> = emptyList(),
    /** PC 指定默认板 id（0.47：属性面板标记默认徽标）。 */
    tileDefaultBoardId: String? = null,
    onDraftChange: (LayoutScheme) -> Unit,
    onDismiss: () -> Unit,
) {
    var pane by remember(widget.id) { mutableStateOf<PropertyPane>(PropertyPane.Main) }
    SheetDialog(
        onDismiss = {
            // 内切态点外部=回主面板（同弹层切换语义）；主面板点外部=关弹层
            if (pane == PropertyPane.Main) onDismiss() else pane = PropertyPane.Main
        },
        tag = WIDGET_PROPERTY_SHEET_TAG,
    ) {
        when (val p = pane) {
            PropertyPane.Main -> {
                Text(widgetTitle(widget), style = MaterialTheme.typography.titleMedium)
                when (widget) {
                    is Action -> ActionSection(
                        action = widget,
                        scheme = scheme,
                        pageIndex = pageIndex,
                        customHotkeys = customHotkeys,
                        iconItems = icon.items,
                        soundItems = sound.items,
                        vibeItems = vibe.items,
                        onDraftChange = onDraftChange,
                        onEditTrigger = {
                            // 已放置过滤=排除自身（换绑时自身旧绑定即将被替换）
                            val placed = scheme.pages[pageIndex].widgets
                                .filter { it.id != widget.id }
                                .map { it.dedupKey }
                                .toSet()
                            pane = PropertyPane.BindingPick(BindingTarget.ActionTrigger, placed)
                        },
                        onEditIcon = { pane = PropertyPane.IconPick },
                        onEditSound = { pane = PropertyPane.SoundPick },
                        onEditVibe = { pane = PropertyPane.VibePick },
                    )
                    is Knob -> KnobSection(
                        knob = widget,
                        customHotkeys = customHotkeys,
                        soundItems = sound.items,
                        vibeItems = vibe.items,
                        onConfigChange = { onDraftChange(scheme.withKnobConfig(pageIndex, widget.id, it)) },
                        onEditBinding = { pane = PropertyPane.BindingPick(it, emptySet()) },
                        onEditSound = { pane = PropertyPane.SoundPick },
                        onEditVibe = { pane = PropertyPane.VibePick },
                    )
                    is Wheel -> WheelSection(
                        wheel = widget,
                        customHotkeys = customHotkeys,
                        soundItems = sound.items,
                        vibeItems = vibe.items,
                        onConfigChange = { onDraftChange(scheme.withWheelConfig(pageIndex, widget.id, it)) },
                        onEditBinding = { pane = PropertyPane.BindingPick(it, emptySet()) },
                        onEditSound = { pane = PropertyPane.SoundPick },
                        onEditVibe = { pane = PropertyPane.VibePick },
                    )
                    is Joystick -> JoystickSection(
                        joystick = widget,
                        caps = caps,
                        onConfigChange = { onDraftChange(scheme.withJoystickConfig(pageIndex, widget.id, it)) },
                        onEditSlot = { pane = PropertyPane.JoystickPick(it) },
                    )
                    is Taskbar -> TaskbarSection(
                        taskbar = widget,
                        scheme = scheme,
                        pageIndex = pageIndex,
                        onDraftChange = onDraftChange,
                    )
                    is Clipboard -> ClipboardSection(
                        clipboard = widget,
                        scheme = scheme,
                        pageIndex = pageIndex,
                        onDraftChange = onDraftChange,
                    )
                    is Folder -> FolderSection(
                        folder = widget,
                        roots = folderRoots,
                        scheme = scheme,
                        pageIndex = pageIndex,
                        onDraftChange = onDraftChange,
                    )
                    is TileBoard -> TileBoardSection(
                        tileBoard = widget,
                        boards = tileBoards,
                        defaultBoardId = tileDefaultBoardId,
                        scheme = scheme,
                        pageIndex = pageIndex,
                        onDraftChange = onDraftChange,
                    )
                }
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    horizontalArrangement = Arrangement.End,
                ) {
                    Button(onClick = onDismiss) { Text("完成") }
                }
            }

            is PropertyPane.BindingPick -> KeyPickPane(
                caps = caps,
                customHotkeys = customHotkeys,
                placedKeys = p.placedKeys,
                onPick = { binding ->
                    when (p.target) {
                        BindingTarget.ActionTrigger -> onDraftChange(scheme.withTrigger(pageIndex, widget.id, binding))
                        BindingTarget.KnobCW -> (widget as? Knob)?.let {
                            onDraftChange(scheme.withKnobConfig(pageIndex, it.id, it.config.copy(cw = binding)))
                        }
                        BindingTarget.KnobCCW -> (widget as? Knob)?.let {
                            onDraftChange(scheme.withKnobConfig(pageIndex, it.id, it.config.copy(ccw = binding)))
                        }
                        BindingTarget.WheelPositive -> (widget as? Wheel)?.let {
                            onDraftChange(scheme.withWheelConfig(pageIndex, it.id, it.config.copy(positive = binding)))
                        }
                        BindingTarget.WheelNegative -> (widget as? Wheel)?.let {
                            onDraftChange(scheme.withWheelConfig(pageIndex, it.id, it.config.copy(negative = binding)))
                        }
                    }
                    pane = PropertyPane.Main
                },
                onBack = { pane = PropertyPane.Main },
            )

            is PropertyPane.JoystickPick -> {
                val joystick = widget as? Joystick
                JoystickKeyPickList(
                    caps = caps,
                    current = when (p.slot) {
                        JoystickSlot.UP -> joystick?.config?.up
                        JoystickSlot.DOWN -> joystick?.config?.down
                        JoystickSlot.LEFT -> joystick?.config?.left
                        JoystickSlot.RIGHT -> joystick?.config?.right
                        JoystickSlot.CENTER -> joystick?.config?.center
                    },
                    onPick = { binding ->
                        joystick?.let {
                            val config = when (p.slot) {
                                JoystickSlot.UP -> it.config.copy(up = binding)
                                JoystickSlot.DOWN -> it.config.copy(down = binding)
                                JoystickSlot.LEFT -> it.config.copy(left = binding)
                                JoystickSlot.RIGHT -> it.config.copy(right = binding)
                                JoystickSlot.CENTER -> it.config.copy(center = binding)
                            }
                            onDraftChange(scheme.withJoystickConfig(pageIndex, it.id, config))
                        }
                        pane = PropertyPane.Main
                    },
                    onBack = { pane = PropertyPane.Main },
                )
            }

            PropertyPane.IconPick -> IconPickPane(
                initial = (widget as? Action)?.icon?.toTag(),
                icons = icon.items,
                resolveCustom = icon::resolve,
                onDelete = icon::delete,
                onImport = icon::import,
                onApply = { tag -> onDraftChange(scheme.withIcon(pageIndex, widget.id, ResourceRef.parse(tag))) },
                onBack = { pane = PropertyPane.Main },
            )

            PropertyPane.SoundPick -> {
                val feedback = widget.feedbackOrNull
                SoundPickPane(
                    initial = feedback?.sound?.toTag(),
                    initialVolume = feedback?.soundGain,
                    sounds = sound.items,
                    globalVolume = sound.globalGain,
                    onPreview = sound::preview,
                    onDelete = sound::delete,
                    onImport = sound::import,
                    onApply = { tag, gain ->
                        onDraftChange(scheme.withSound(pageIndex, widget.id, ResourceRef.parse(tag), gain))
                    },
                    onBack = { pane = PropertyPane.Main },
                )
            }

            PropertyPane.VibePick -> {
                val feedback = widget.feedbackOrNull
                VibePickPane(
                    initial = feedback?.vibration?.toTag(),
                    initialIntensity = feedback?.vibeGain,
                    patterns = vibe.items,
                    globalIntensity = vibe.globalGain,
                    supportsAmplitudeControl = vibe.supportsAmplitudeControl,
                    onPreview = vibe::preview,
                    onPreviewDraft = vibe::previewDraft,
                    onDelete = vibe::delete,
                    onSaveCustom = vibe::saveCustom,
                    onApply = { tag, gain ->
                        onDraftChange(scheme.withVibration(pageIndex, widget.id, ResourceRef.parse(tag), gain))
                    },
                    onBack = { pane = PropertyPane.Main },
                )
            }
        }
    }
}

// ---------- 主面板各类型分区（实时回写，布局遵循经验 #37 全 fill 权重） ----------

@Composable
private fun ActionSection(
    action: Action,
    scheme: LayoutScheme,
    pageIndex: Int,
    customHotkeys: List<CustomHotkey>,
    iconItems: List<ResourceItem>,
    soundItems: List<ResourceItem>,
    vibeItems: List<ResourceItem>,
    onDraftChange: (LayoutScheme) -> Unit,
    onEditTrigger: () -> Unit,
    onEditIcon: () -> Unit,
    onEditSound: () -> Unit,
    onEditVibe: () -> Unit,
) {
    val trigger = action.trigger
    if (trigger != null) {
        PropertyRow(label = "按键", value = bindingLabel(trigger, customHotkeys), onEdit = onEditTrigger)
        ShapeChipsRow(shape = action.shape, onSelect = { onDraftChange(scheme.withShape(pageIndex, action.id, it)) })
    } else {
        Text(
            "文本输入组件：运行态点按唤出输入弹层，实时同步到 PC（每页至多一个）",
            style = MaterialTheme.typography.bodySmall,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
        )
    }
    // 图标域=preset/custom/text 三类 Action（手势组件专属视觉不参与——0.16.0 语义）
    PropertyRow(label = "图标", value = resourceLabel(action.icon?.toTag(), iconItems, "文字标签"), onEdit = onEditIcon)
    if (trigger != null) {
        FeedbackRows(action.feedback, soundItems, vibeItems, onEditSound, onEditVibe)
    }
}

@Composable
private fun KnobSection(
    knob: Knob,
    customHotkeys: List<CustomHotkey>,
    soundItems: List<ResourceItem>,
    vibeItems: List<ResourceItem>,
    onConfigChange: (KnobConfig) -> Unit,
    onEditBinding: (BindingTarget) -> Unit,
    onEditSound: () -> Unit,
    onEditVibe: () -> Unit,
) {
    val config = knob.config
    Row(
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Text("灵敏度", style = MaterialTheme.typography.labelMedium)
        QuantizedSlider(
            value = config.stepDegrees.toFloat(),
            onValueChange = { onConfigChange(config.copy(stepDegrees = it.toInt())) },
            range = KnobConfig.STEP_MIN_DEGREES.toFloat()..KnobConfig.STEP_MAX_DEGREES.toFloat(),
            step = 5f,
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
        onClick = { onEditBinding(BindingTarget.KnobCW) },
        onClear = { onConfigChange(config.copy(cw = null)) },
    )
    BindingRow(
        label = "逆时针",
        binding = config.ccw,
        customHotkeys = customHotkeys,
        modifier = Modifier.testTag(KNOB_CCW_ROW_TAG),
        onClick = { onEditBinding(BindingTarget.KnobCCW) },
        onClear = { onConfigChange(config.copy(ccw = null)) },
    )
    FeedbackRows(knob.feedback, soundItems, vibeItems, onEditSound, onEditVibe)
}

@Composable
private fun WheelSection(
    wheel: Wheel,
    customHotkeys: List<CustomHotkey>,
    soundItems: List<ResourceItem>,
    vibeItems: List<ResourceItem>,
    onConfigChange: (WheelConfig) -> Unit,
    onEditBinding: (BindingTarget) -> Unit,
    onEditSound: () -> Unit,
    onEditVibe: () -> Unit,
) {
    val config = wheel.config
    Row(
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Text("方向", style = MaterialTheme.typography.labelMedium)
        FilterChip(
            selected = config.orientation == WheelOrientation.VERTICAL,
            onClick = { onConfigChange(config.copy(orientation = WheelOrientation.VERTICAL)) },
            label = { Text("纵向") },
            modifier = Modifier.testTag(WHEEL_ORIENTATION_VERTICAL_TAG),
        )
        FilterChip(
            selected = config.orientation == WheelOrientation.HORIZONTAL,
            onClick = { onConfigChange(config.copy(orientation = WheelOrientation.HORIZONTAL)) },
            label = { Text("横向") },
            modifier = Modifier.testTag(WHEEL_ORIENTATION_HORIZONTAL_TAG),
        )
    }
    Row(
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Text("灵敏度", style = MaterialTheme.typography.labelMedium)
        QuantizedSlider(
            value = config.stepDp.toFloat(),
            onValueChange = { onConfigChange(config.copy(stepDp = it.toInt())) },
            range = WheelConfig.STEP_MIN_DP.toFloat()..WheelConfig.STEP_MAX_DP.toFloat(),
            step = 8f,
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
    BindingRow(
        label = if (horizontal) "向左" else "向上",
        binding = config.positive,
        customHotkeys = customHotkeys,
        modifier = Modifier.testTag(WHEEL_POSITIVE_ROW_TAG),
        onClick = { onEditBinding(BindingTarget.WheelPositive) },
        onClear = { onConfigChange(config.copy(positive = null)) },
    )
    BindingRow(
        label = if (horizontal) "向右" else "向下",
        binding = config.negative,
        customHotkeys = customHotkeys,
        modifier = Modifier.testTag(WHEEL_NEGATIVE_ROW_TAG),
        onClick = { onEditBinding(BindingTarget.WheelNegative) },
        onClear = { onConfigChange(config.copy(negative = null)) },
    )
    FeedbackRows(wheel.feedback, soundItems, vibeItems, onEditSound, onEditVibe)
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun JoystickSection(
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

// ---------- 主面板共用件 ----------

/**
 * 磁贴板分区（0.42.0）：仅绑定 PC 磁贴板 + 形状；磁贴内容/位置/动作由 PC 编辑器维护，
 * 板列表来自 TILE_SYNC 快照（未连接时为空，仍保留已保存绑定可改回默认）。
 */
@Composable
private fun TileBoardSection(
    tileBoard: TileBoard,
    boards: List<TileBoardSummary>,
    defaultBoardId: String?,
    scheme: LayoutScheme,
    pageIndex: Int,
    onDraftChange: (LayoutScheme) -> Unit,
) {
    ShapeChipsRow(shape = tileBoard.shape, onSelect = {
        onDraftChange(scheme.withShape(pageIndex, tileBoard.id, it))
    })
    Text("绑定磁贴板", style = MaterialTheme.typography.labelMedium)
    val selected = tileBoard.config.boardId
    val defaultName = boards.firstOrNull { it.id == defaultBoardId }?.name
    BoardPickRow(
        label = "跟随 PC 默认板",
        trailing = if (selected == null) "当前" else defaultName,
        selected = selected == null,
        onClick = {
            onDraftChange(scheme.withTileBoardConfig(pageIndex, tileBoard.id, TileBoardConfig(null)))
        },
        modifier = Modifier.testTag(TILE_BOARD_FOLLOW_ROW_TAG),
    )
    boards.forEachIndexed { index, board ->
        BoardChoiceRow(
            board = board,
            selected = selected == board.id,
            isDefault = board.id == defaultBoardId,
            onClick = {
                onDraftChange(
                    scheme.withTileBoardConfig(
                        pageIndex,
                        tileBoard.id,
                        TileBoardConfig(board.id),
                    )
                )
            },
            modifier = Modifier.testTag(TILE_BOARD_ROW_PREFIX + index),
        )
    }
    val boundLabel = when {
        selected == null -> "跟随默认（${defaultName ?: "未同步"}）"
        else -> boards.firstOrNull { it.id == selected }?.name ?: "未同步/已删除"
    }
    Text(
        "当前绑定：$boundLabel",
        style = MaterialTheme.typography.labelSmall,
        color = MaterialTheme.colorScheme.onSurfaceVariant,
    )
    if (boards.isEmpty()) {
        Text(
            "PC 端尚未同步磁贴板（未连接/未创建）。磁贴内容与布局在 PC 端「磁贴」页编辑。",
            style = MaterialTheme.typography.bodySmall,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
        )
    } else if (selected != null && boards.none { it.id == selected }) {
        Text(
            "当前绑定的磁贴板未同步或已删除；可改选其他板或跟随默认板。",
            style = MaterialTheme.typography.bodySmall,
            color = MaterialTheme.colorScheme.error,
        )
    }
    Text(
        "自由画布磁贴：PC 端拖放并网格吸附，允许留空；点按磁贴由 PC 执行应用/文件/网址动作。" +
            "板内容、位置、尺寸与图标全部在 PC 端编辑，手机只负责绑定与展示。",
        style = MaterialTheme.typography.bodySmall,
        color = MaterialTheme.colorScheme.onSurfaceVariant,
    )
}

@Composable
private fun BoardPickRow(
    label: String,
    trailing: String?,
    selected: Boolean,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
) {
    Row(
        modifier = modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(8.dp))
            .background(MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.5f))
            .clickable(onClick = onClick)
            .padding(horizontal = 8.dp, vertical = 6.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(4.dp),
    ) {
        RadioButton(selected = selected, onClick = onClick)
        Text(
            label,
            style = MaterialTheme.typography.bodyMedium,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
            modifier = Modifier.weight(1f),
        )
        if (trailing != null) {
            Text(
                trailing,
                style = MaterialTheme.typography.labelSmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
    }
}

/** 磁贴板选择行（0.47）：真实板缩略图 + 名称/列数/磁贴数 + 默认徽标。 */
@Composable
private fun BoardChoiceRow(
    board: TileBoardSummary,
    selected: Boolean,
    isDefault: Boolean,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
) {
    Row(
        modifier = modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(10.dp))
            .background(
                if (selected) {
                    MaterialTheme.colorScheme.primary.copy(alpha = 0.12f)
                } else {
                    MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.45f)
                },
            )
            .clickable(onClick = onClick)
            .padding(horizontal = 7.dp, vertical = 6.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        TileBoardMiniPreview(
            summary = board,
            modifier = Modifier
                .width(56.dp)
                .height(40.dp),
        )
        Column(modifier = Modifier.weight(1f)) {
            Row(
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(5.dp),
            ) {
                Text(
                    board.name.ifEmpty { "未命名板" },
                    style = MaterialTheme.typography.bodyMedium,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                    modifier = Modifier.weight(1f, fill = false),
                )
                if (isDefault) {
                    Text(
                        "默认",
                        style = MaterialTheme.typography.labelSmall,
                        color = MiTokens.Warn,
                        modifier = Modifier
                            .clip(RoundedCornerShape(6.dp))
                            .background(MiTokens.WarnTint)
                            .padding(horizontal = 5.dp, vertical = 1.dp),
                    )
                }
            }
            Text(
                "${board.columns} 列 · ${board.tileCount} 磁贴",
                style = MaterialTheme.typography.labelSmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
        RadioButton(selected = selected, onClick = onClick)
    }
}

/** 任务栏分区（0.24.0 形状；0.25.0 增图标大小滑杆+堆叠开关——实时回写草稿）。 */
@Composable
private fun TaskbarSection(
    taskbar: Taskbar,
    scheme: LayoutScheme,
    pageIndex: Int,
    onDraftChange: (LayoutScheme) -> Unit,
) {
    ShapeChipsRow(shape = taskbar.shape, onSelect = { onDraftChange(scheme.withShape(pageIndex, taskbar.id, it)) })
    val config = taskbar.config
    Row(
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Text("图标大小", style = MaterialTheme.typography.labelMedium)
        QuantizedSlider(
            value = config.iconSizeDp.toFloat(),
            onValueChange = {
                onDraftChange(scheme.withTaskbarConfig(pageIndex, taskbar.id, config.copy(iconSizeDp = it.toInt())))
            },
            range = TaskbarConfig.ICON_SIZE_MIN_DP.toFloat()..TaskbarConfig.ICON_SIZE_MAX_DP.toFloat(),
            step = 2f,
            modifier = Modifier.weight(1f).testTag(TASKBAR_ICON_SIZE_SLIDER_TAG),
        )
        Text("${config.iconSizeDp}dp", style = MaterialTheme.typography.labelMedium)
    }
    Row(
        modifier = Modifier.fillMaxWidth(),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.SpaceBetween,
    ) {
        Text("堆叠同应用窗口", style = MaterialTheme.typography.bodyMedium)
        Switch(
            checked = config.stack,
            onCheckedChange = {
                onDraftChange(scheme.withTaskbarConfig(pageIndex, taskbar.id, config.copy(stack = it)))
            },
            modifier = Modifier.testTag(TASKBAR_STACK_SWITCH_TAG),
        )
    }
    Text(
        "镜像 PC 系统任务栏（运行中窗口+固定未运行项）：点按图标=激活/最小化切换（固定项=启动）、" +
            "长按=关闭确认；组件高度容纳多行时图标换行为网格，堆叠开启时同应用多窗口合并一格、" +
            "点按/长按弹窗口列表",
        style = MaterialTheme.typography.bodySmall,
        color = MaterialTheme.colorScheme.onSurfaceVariant,
    )
}

/**
 * 剪贴板分区（0.35.0；0.38.0 内嵌列表改版后仅形状切换——点按行为配置已随历史弹层退役）。
 * 历史数据/粘贴动作不在属性面板（组件面直接渲染），面板只改方案侧配置。
 */
@Composable
private fun ClipboardSection(
    clipboard: Clipboard,
    scheme: LayoutScheme,
    pageIndex: Int,
    onDraftChange: (LayoutScheme) -> Unit,
) {
    Text(
        "组件面直接显示所选表的历史：点按条目=粘贴到 PC 光标处，长按条目=复制/存相册/置顶/删除；" +
            "两表独立，每表最多 100 条，筛选/清空在「剪贴板」页",
        style = MaterialTheme.typography.bodySmall,
        color = MaterialTheme.colorScheme.onSurfaceVariant,
    )
    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
        FilterChip(
            selected = clipboard.table == 1,
            onClick = { onDraftChange(scheme.withClipboardTable(pageIndex, clipboard.id, 1)) },
            label = { Text("安卓表") },
        )
        FilterChip(
            selected = clipboard.table == 0,
            onClick = { onDraftChange(scheme.withClipboardTable(pageIndex, clipboard.id, 0)) },
            label = { Text("PC 表") },
        )
    }
    ShapeChipsRow(shape = clipboard.shape, onSelect = { onDraftChange(scheme.withShape(pageIndex, clipboard.id, it)) })
}

/** 属性行（主面板通用入口行）：左属性名 + 右当前值（灰显）+「›」可编辑指示。 */
@Composable
private fun PropertyRow(
    label: String,
    value: String,
    onEdit: () -> Unit,
) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(8.dp))
            .background(MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.5f))
            .clickable(onClick = onEdit)
            .padding(horizontal = 12.dp, vertical = 10.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(label, style = MaterialTheme.typography.bodyMedium)
        Spacer(modifier = Modifier.weight(1f))
        Text(
            value,
            style = MaterialTheme.typography.labelMedium,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
            textAlign = TextAlign.End,
            modifier = Modifier.weight(3f),
        )
        Text("›", style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
    }
}

/** 形状切换行（仅点按语义组件；手势组件视觉自带形状）。 */
@Composable
private fun ShapeChipsRow(shape: String, onSelect: (String) -> Unit) {
    Row(
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Text("形状", style = MaterialTheme.typography.labelMedium)
        FilterChip(
            selected = shape == ButtonShape.PILL,
            onClick = { onSelect(ButtonShape.PILL) },
            label = { Text("胶囊") },
        )
        FilterChip(
            selected = shape == ButtonShape.RECT,
            onClick = { onSelect(ButtonShape.RECT) },
            label = { Text("方角") },
        )
    }
}

/** 触发反馈行（音效+震动两通道，Action/Knob/Wheel 共用；Joystick 类型域排除不渲染）。 */
@Composable
private fun FeedbackRows(
    feedback: TriggerFeedback,
    soundItems: List<ResourceItem>,
    vibeItems: List<ResourceItem>,
    onEditSound: () -> Unit,
    onEditVibe: () -> Unit,
) {
    PropertyRow(
        label = "音效",
        value = resourceLabel(feedback.sound?.toTag(), soundItems, "无（静音）"),
        onEdit = onEditSound,
    )
    PropertyRow(
        label = "震动",
        value = resourceLabel(feedback.vibration?.toTag(), vibeItems, "无（不震）"),
        onEdit = onEditVibe,
    )
}

/** 资源标识显示名：内置查目录条目名（[ResourceItem.id]=完整标识域）、自定义显示文件名、null=占位文案。 */
internal fun resourceLabel(tag: String?, items: List<ResourceItem>, noneLabel: String): String =
    when (val ref = ResourceRef.parse(tag)) {
        null -> noneLabel
        is ResourceRef.Builtin -> items.firstOrNull { it.id == ref.toTag() }?.label ?: ref.id
        is ResourceRef.File -> ref.name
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

/**
 * 文件夹分区（0.36.0）：呈现方式四选 + card/inline 绑定文件夹 + 文件点按动作。
 * 目录本身只在 PC 端配置（此面板只能从 PC 快照中选择，不提供增删改）。
 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun FolderSection(
    folder: Folder,
    roots: List<FolderRoot>,
    scheme: LayoutScheme,
    pageIndex: Int,
    onDraftChange: (LayoutScheme) -> Unit,
) {
    val config = folder.config
    fun update(next: FolderConfig) =
        onDraftChange(scheme.withFolderConfig(pageIndex, folder.id, next))

    ShapeChipsRow(shape = folder.shape, onSelect = { onDraftChange(scheme.withShape(pageIndex, folder.id, it)) })

    Text("呈现方式", style = MaterialTheme.typography.labelMedium, modifier = Modifier.padding(top = 4.dp))
    FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
        listOf(
            FolderConfig.MODE_DOCK to "文件夹坞",
            FolderConfig.MODE_CARD to "单卡片",
            FolderConfig.MODE_INLINE to "内嵌列表",
            FolderConfig.MODE_SHORTCUT to "快捷入口",
        ).forEach { (mode, label) ->
            FilterChip(
                selected = config.mode == mode,
                onClick = { update(config.copy(mode = mode)) },
                label = { Text(label) },
                modifier = Modifier.testTag(FOLDER_MODE_CHIP_PREFIX + mode),
            )
        }
    }

    if (config.mode == FolderConfig.MODE_CARD || config.mode == FolderConfig.MODE_INLINE) {
        Text("绑定文件夹", style = MaterialTheme.typography.labelMedium, modifier = Modifier.padding(top = 8.dp))
        if (roots.isEmpty()) {
            Text(
                "未连接 PC 或 PC 未配置共享文件夹；当前按「跟随第一个文件夹」运行",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
        }
        FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            FilterChip(
                selected = config.folderId == null,
                onClick = { update(config.copy(folderId = null)) },
                label = { Text("跟随第一个") },
                modifier = Modifier.testTag(FOLDER_BIND_AUTO_TAG),
            )
            roots.forEachIndexed { index, root ->
                FilterChip(
                    selected = config.folderId == root.id,
                    onClick = { update(config.copy(folderId = root.id)) },
                    label = {
                        Text(
                            if (root.available) root.name else "${root.name}（不可用）",
                            maxLines = 1,
                            overflow = TextOverflow.Ellipsis,
                        )
                    },
                    modifier = Modifier.testTag(FOLDER_BIND_CHIP_PREFIX + index),
                )
            }
        }
        if (config.folderId != null && roots.none { it.id == config.folderId }) {
            Text(
                "已绑定的文件夹在 PC 端已移除/重命名（组件运行态显示不可用，请重新选择）",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.error,
            )
        }
    }

    if (config.mode != FolderConfig.MODE_SHORTCUT) {
        Text("文件点按", style = MaterialTheme.typography.labelMedium, modifier = Modifier.padding(top = 8.dp))
        FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            listOf(
                FolderConfig.TAP_OPEN to "在 PC 打开",
                FolderConfig.TAP_DOWNLOAD to "下载到手机",
                FolderConfig.TAP_PREVIEW to "预览",
            ).forEach { (action, label) ->
                FilterChip(
                    selected = config.tapAction == action,
                    onClick = { update(config.copy(tapAction = action)) },
                    label = { Text(label) },
                    modifier = Modifier.testTag(FOLDER_TAP_CHIP_PREFIX + action),
                )
            }
        }
    }

    Text(
        when (config.mode) {
            FolderConfig.MODE_DOCK ->
                "点按文件夹打开浏览弹层；长按=在 PC 资源管理器打开。目录只在 PC 端「文件」页配置。"
            FolderConfig.MODE_CARD ->
                "卡片显示绑定文件夹；点按浏览、长按=PC 资源管理器打开。"
            FolderConfig.MODE_INLINE ->
                "组件内直接浏览：表头可切换文件夹/返回上级/刷新；文件点按按上方动作，长按=完整菜单。"
            else ->
                "点按文件夹=在 PC 资源管理器中打开（不提供手机端浏览）。"
        },
        style = MaterialTheme.typography.bodySmall,
        color = MaterialTheme.colorScheme.onSurfaceVariant,
        modifier = Modifier.padding(top = 8.dp),
    )
}

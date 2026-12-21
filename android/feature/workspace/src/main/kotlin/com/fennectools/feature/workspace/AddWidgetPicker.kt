package com.fennectools.feature.workspace

import com.fennectools.core.workspace.*

import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.background
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.FilterChip
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import androidx.compose.material3.Surface
import com.fennectools.core.protocol.Capabilities
import com.fennectools.core.protocol.CustomHotkey

/** 添加组件 picker 功能组件预览卡 testTag（androidTest 定位；值与 0.18.0 及之前一致）。 */
const val PICKER_TOUCHPAD_ROW_TAG = "workspace_picker_touchpad_row"
const val PICKER_TEXT_ROW_TAG = "workspace_picker_text_row"
const val PICKER_KNOB_ROW_TAG = "workspace_picker_knob_row"
const val PICKER_WHEEL_ROW_TAG = "workspace_picker_wheel_row"
const val PICKER_JOYSTICK_ROW_TAG = "workspace_picker_joystick_row"
const val PICKER_TASKBAR_ROW_TAG = "workspace_picker_taskbar_row"
const val PICKER_CLIPBOARD_ROW_TAG = "workspace_picker_clipboard_row"
const val PICKER_FOLDER_ROW_TAG = "workspace_picker_folder_row"
const val PICKER_TILE_BOARD_ROW_TAG = "workspace_picker_tile_board_row"

/** 添加组件 picker 弹层 testTag（androidTest 定位）。 */
const val WIDGET_ADD_PICKER_TAG = "workspace_add_picker"

/** 手柄按键 chip 的 testTag 前缀（androidTest 定位，完整 tag=前缀+按键标签，如 workspace_picker_gp_A）。 */
const val PICKER_GAMEPAD_CHIP_PREFIX = "workspace_picker_gp_"

/** 预置键占位 id（能力门控检查用，不入方案）。 */
private const val PREVIEW_WIDGET_ID = -1L

/**
 * 「添加组件」picker（0.10.0；0.19.0 视觉升级）：「点按按键」区=预置/自定义 chip 网格
 * （已放置/PC 不支持灰显）+ 新建自定义入口；「功能组件」区=触摸板/文本/旋钮/滚轮/摇杆/
 * 任务栏/剪贴板/文件夹/磁贴板迷你预览卡（与画布渲染同源，见 [WidgetPreview]）。触摸板
 * 卡片=移除后的恢复入口（当前页已有触摸板时灰显「已放置」）。组件构造统一走
 * [WidgetFactory]；创建时序（先放置后配置：智能落位+自动选中+手势组件自动弹属性面板）
 * 由 WorkspaceScreen 接线。组件数达 [WorkspaceGeometry.MAX_WIDGETS_PER_PAGE] 时全区禁用
 * （防 normalize 静默截断；触摸板不计入组件数）。
 */
@Composable
internal fun AddWidgetPicker(
    scheme: LayoutScheme,
    /** 当前编辑页下标（0.27.0 多页：已放置判断/落位/构造恒作用该页）。 */
    pageIndex: Int,
    caps: Capabilities,
    customHotkeys: List<CustomHotkey>,
    onAdd: (CanvasWidget) -> Unit,
    /** 触摸板移除后的恢复入口（默认底部全宽落位）。 */
    onAddTouchpad: () -> Unit,
    onAddKnob: () -> Unit,
    onAddWheel: () -> Unit,
    onAddJoystick: () -> Unit,
    onAddTaskbar: () -> Unit,
    onAddClipboard: () -> Unit,
    onAddFolder: () -> Unit,
    onAddTileBoard: () -> Unit,
    onCreateCustom: () -> Unit,
    onDismiss: () -> Unit,
) {
    // 已放置判断键（0.27.0 按当前页：预置/自定义按绑定值、文本组件每页唯一、手势组件按 id）
    val currentPage = scheme.pages[pageIndex.coerceIn(0, scheme.pages.size - 1)]
    val placedKeys = remember(currentPage) {
        currentPage.widgets.map { it.dedupKey }.toSet()
    }
    val atLimit = currentPage.widgets.size >= WorkspaceGeometry.MAX_WIDGETS_PER_PAGE
    val textPlaced = remember(currentPage) { currentPage.widgets.any { it is Action && it.trigger == null } }

    Dialog(onDismissRequest = onDismiss) {
        Surface(
            shape = RoundedCornerShape(16.dp),
            color = MaterialTheme.colorScheme.surface,
            modifier = Modifier.testTag(WIDGET_ADD_PICKER_TAG),
        ) {
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .heightIn(max = 480.dp)
                    .verticalScroll(rememberScrollState())
                    .padding(16.dp),
                verticalArrangement = Arrangement.spacedBy(4.dp),
            ) {
                Text("添加组件", style = MaterialTheme.typography.titleMedium)

                // ---- 点按按键区：预置 chips + 自定义 chips + 新建入口 ----
                Text("点按按键", style = MaterialTheme.typography.titleSmall, modifier = Modifier.padding(top = 4.dp))
                PresetChipGrid(
                    placedKeys = placedKeys,
                    caps = caps,
                    atLimit = atLimit,
                    onPick = { presetId -> onAdd(WidgetFactory.action(scheme, pageIndex, HotkeyBinding.Preset(presetId))) },
                )
                if (!caps.customKeys) {
                    Text(
                        "PC Agent 版本较低（<0.7.0），自定义快捷键不可用——升级 PC 端并重连后启用",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                } else {
                    CustomChipRow(
                        customHotkeys = customHotkeys,
                        placedKeys = placedKeys,
                        atLimit = atLimit,
                        onPick = { customId -> onAdd(WidgetFactory.action(scheme, pageIndex, HotkeyBinding.Custom(customId))) },
                        onCreateCustom = onCreateCustom,
                    )
                }

                // ---- 手柄按键区：GAMEPAD_TAP 直传（caps bit6=ViGEmBus 就绪） ----
                Text("手柄按键", style = MaterialTheme.typography.titleSmall, modifier = Modifier.padding(top = 8.dp))
                if (!caps.gamepad) {
                    Text(
                        "PC 端虚拟手柄不可用（未安装 ViGEmBus 驱动）——安装驱动并重连后启用",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                    )
                } else {
                    GamepadChipGrid(
                        placedKeys = placedKeys,
                        atLimit = atLimit,
                        onPick = { buttonId -> onAdd(WidgetFactory.action(scheme, pageIndex, HotkeyBinding.Gamepad(buttonId))) },
                    )
                }

                // ---- 功能组件区：迷你预览卡（与画布渲染同源） ----
                Text("功能组件", style = MaterialTheme.typography.titleSmall, modifier = Modifier.padding(top = 8.dp))
                // 触摸板（可移除）：未放置时提供恢复入口，每页至多一个
                val touchpadPlaced = currentPage.touchpad != null
                val textStatus = when {
                    atLimit -> "已达上限"
                    textPlaced -> "已放置"
                    !caps.textInject -> "PC 不支持"
                    else -> null
                }
                val knobCapOk = WidgetCapabilities.isEnabled(
                    Knob(id = PREVIEW_WIDGET_ID, rect = LayoutRect(0f, 0f, 0.1f, 0.1f), config = KnobConfig.DEFAULT),
                    caps,
                    customHotkeys,
                )
                val wheelCapOk = WidgetCapabilities.isEnabled(
                    Wheel(id = PREVIEW_WIDGET_ID, rect = LayoutRect(0f, 0f, 0.1f, 0.1f), config = WheelConfig.DEFAULT),
                    caps,
                    customHotkeys,
                )
                val joystickCapOk = WidgetCapabilities.isEnabled(
                    Joystick(id = PREVIEW_WIDGET_ID, rect = LayoutRect(0f, 0f, 0.1f, 0.1f), config = JoystickConfig.DEFAULT),
                    caps,
                    customHotkeys,
                )
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    PreviewCard(
                        tag = PICKER_TOUCHPAD_ROW_TAG,
                        name = "触摸板",
                        desc = "手势控制区",
                        status = if (touchpadPlaced) "已放置" else null,
                        enabled = !touchpadPlaced,
                        onClick = onAddTouchpad,
                        modifier = Modifier.weight(1f),
                    ) {
                        TouchpadPreviewVisual(
                            modifier = Modifier
                                .fillMaxWidth()
                                .height(30.dp),
                        )
                    }
                    PreviewCard(
                        tag = PICKER_TEXT_ROW_TAG,
                        name = "文本输入",
                        desc = "TEXT 直注",
                        status = textStatus,
                        enabled = textStatus == null,
                        onClick = { onAdd(WidgetFactory.textWidget(scheme, pageIndex)) },
                        modifier = Modifier.weight(1f),
                    ) {
                        ButtonPreviewVisual(
                            label = "文本",
                            modifier = Modifier.fillMaxWidth().height(30.dp),
                        )
                    }
                    PreviewCard(
                        tag = PICKER_KNOB_ROW_TAG,
                        name = "旋钮",
                        desc = "旋转触发",
                        status = when {
                            atLimit -> "已达上限"
                            !knobCapOk -> "PC 不支持"
                            else -> null
                        },
                        enabled = !atLimit && knobCapOk,
                        onClick = onAddKnob,
                        modifier = Modifier.weight(1f),
                    ) {
                        KnobPreviewVisual(modifier = Modifier.size(WIDGET_PREVIEW_SIZE))
                    }
                    PreviewCard(
                        tag = PICKER_WHEEL_ROW_TAG,
                        name = "滚轮",
                        desc = "拖动触发",
                        status = when {
                            atLimit -> "已达上限"
                            !wheelCapOk -> "PC 不支持"
                            else -> null
                        },
                        enabled = !atLimit && wheelCapOk,
                        onClick = onAddWheel,
                        modifier = Modifier.weight(1f),
                    ) {
                        WheelPreviewVisual(
                            modifier = Modifier
                                .size(width = WIDGET_PREVIEW_WHEEL_WIDTH, height = WIDGET_PREVIEW_SIZE),
                        )
                    }
                }
                // 任务栏（0.24.0）/ 剪贴板（0.35.0）：每页至多一个（dedupKey 哨兵）+ caps 门控
                val taskbarPlaced = (CanvasWidget.TYPE_TASKBAR to 0L) in placedKeys
                val taskbarStatus = when {
                    atLimit -> "已达上限"
                    taskbarPlaced -> "已放置"
                    !caps.taskbar -> "PC 不支持"
                    else -> null
                }
                val clipboardPlaced = (CanvasWidget.TYPE_CLIPBOARD to 0L) in placedKeys
                val clipboardStatus = when {
                    atLimit -> "已达上限"
                    clipboardPlaced -> "已放置"
                    !caps.clipboardTables -> "PC 不支持"
                    else -> null
                }
                val folderStatus = when {
                    atLimit -> "已达上限"
                    !caps.folder -> "PC 不支持"
                    else -> null
                }
                val tileBoardStatus = when {
                    atLimit -> "已达上限"
                    !caps.tiles -> "PC 不支持"
                    else -> null
                }
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    PreviewCard(
                        tag = PICKER_JOYSTICK_ROW_TAG,
                        name = "摇杆",
                        desc = "按住触发",
                        status = when {
                            atLimit -> "已达上限"
                            !joystickCapOk -> "PC 不支持"
                            else -> null
                        },
                        enabled = !atLimit && joystickCapOk,
                        onClick = onAddJoystick,
                        modifier = Modifier.weight(1f),
                    ) {
                        JoystickPreviewVisual(modifier = Modifier.size(WIDGET_PREVIEW_SIZE))
                    }
                    PreviewCard(
                        tag = PICKER_TASKBAR_ROW_TAG,
                        name = "任务栏",
                        desc = "PC 任务栏镜像",
                        status = taskbarStatus,
                        enabled = taskbarStatus == null,
                        onClick = onAddTaskbar,
                        modifier = Modifier.weight(1f),
                    ) {
                        TaskbarPreviewVisual(
                            modifier = Modifier
                                .fillMaxWidth()
                                .height(30.dp),
                        )
                    }
                    PreviewCard(
                        tag = PICKER_CLIPBOARD_ROW_TAG,
                        name = "剪贴板",
                        desc = "历史列表·点按粘贴",
                        status = clipboardStatus,
                        enabled = clipboardStatus == null,
                        onClick = onAddClipboard,
                        modifier = Modifier.weight(1f),
                    ) {
                        ClipboardPreviewVisual(
                            modifier = Modifier
                                .fillMaxWidth()
                                .height(30.dp),
                        )
                    }
                    PreviewCard(
                        tag = PICKER_FOLDER_ROW_TAG,
                        name = "文件夹",
                        desc = "PC 共享文件夹",
                        status = folderStatus,
                        enabled = folderStatus == null,
                        onClick = onAddFolder,
                        modifier = Modifier.weight(1f),
                    ) {
                        FolderPreviewVisual(
                            modifier = Modifier
                                .fillMaxWidth()
                                .height(30.dp),
                        )
                    }
                }
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    PreviewCard(
                        tag = PICKER_TILE_BOARD_ROW_TAG,
                        name = "磁贴板",
                        desc = "PC 开始菜单",
                        status = tileBoardStatus,
                        enabled = tileBoardStatus == null,
                        onClick = onAddTileBoard,
                        modifier = Modifier.weight(1f),
                    ) {
                        TileBoardPreviewVisual(
                            modifier = Modifier
                                .fillMaxWidth()
                                .height(30.dp),
                        )
                    }
                }
            }
        }
    }
}

/** 预置键 chip 网格：已放置/不支持灰显并尾随状态文案，可用键点击即添加（先放置后配置）。 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun PresetChipGrid(
    placedKeys: Set<Any>,
    caps: Capabilities,
    atLimit: Boolean,
    onPick: (Int) -> Unit,
) {
    FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
        WorkspacePresets.ALL.forEach { preset ->
            val placed = HotkeyBinding.Preset(preset.id).dedupKey in placedKeys
            val capOk = if (preset.consumer) caps.consumer else caps.macros
            val status = when {
                placed -> "已放置"
                !capOk -> "不支持"
                else -> null
            }
            FilterChip(
                selected = false,
                onClick = { onPick(preset.id) },
                enabled = !atLimit && status == null,
                label = {
                    if (status != null) {
                        Row(
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.spacedBy(4.dp),
                        ) {
                            Text(preset.label)
                            Text(
                                status,
                                style = MaterialTheme.typography.labelSmall,
                                color = MaterialTheme.colorScheme.onSurfaceVariant,
                            )
                        }
                    } else {
                        Text(preset.label)
                    }
                },
            )
        }
    }
}

/** 自定义键 chips + 新建入口（caps.customKeys 已由调用方守卫）。 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun CustomChipRow(
    customHotkeys: List<CustomHotkey>,
    placedKeys: Set<Any>,
    atLimit: Boolean,
    onPick: (Long) -> Unit,
    onCreateCustom: () -> Unit,
) {
    FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
        customHotkeys.forEach { custom ->
            val placed = HotkeyBinding.Custom(custom.id).dedupKey in placedKeys
            FilterChip(
                selected = false,
                onClick = { onPick(custom.id) },
                enabled = !atLimit && !placed,
                label = {
                    if (placed) {
                        Row(
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.spacedBy(4.dp),
                        ) {
                            Text(custom.label)
                            Text(
                                "已放置",
                                style = MaterialTheme.typography.labelSmall,
                                color = MaterialTheme.colorScheme.onSurfaceVariant,
                            )
                        }
                    } else {
                        Text(custom.label)
                    }
                },
            )
        }
    }
    TextButton(onClick = onCreateCustom) { Text("＋ 新建自定义按键") }
}

/** 手柄按键 chip 网格（caps.gamepad 已由调用方守卫）：已放置灰显，点击即添加（先放置后配置）。 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun GamepadChipGrid(
    placedKeys: Set<Any>,
    atLimit: Boolean,
    onPick: (Int) -> Unit,
) {
    FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
        GamepadButtons.ALL.forEach { button ->
            val placed = HotkeyBinding.Gamepad(button.id).dedupKey in placedKeys
            FilterChip(
                selected = false,
                onClick = { onPick(button.id) },
                enabled = !atLimit && !placed,
                modifier = Modifier.testTag(PICKER_GAMEPAD_CHIP_PREFIX + button.label),
                label = {
                    if (placed) {
                        Row(
                            verticalAlignment = Alignment.CenterVertically,
                            horizontalArrangement = Arrangement.spacedBy(4.dp),
                        ) {
                            Text(button.label)
                            Text(
                                "已放置",
                                style = MaterialTheme.typography.labelSmall,
                                color = MaterialTheme.colorScheme.onSurfaceVariant,
                            )
                        }
                    } else {
                        Text(button.label)
                    }
                },
            )
        }
    }
}

/** 功能组件预览卡：迷你预览视觉（与画布同源）+ 名称 + 说明/状态角标；禁用整体半透明。 */
@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun PreviewCard(
    tag: String,
    name: String,
    desc: String,
    status: String?,
    enabled: Boolean,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
    visual: @Composable () -> Unit,
) {
    Column(
        modifier = modifier
            .clip(RoundedCornerShape(10.dp))
            .background(MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.5f))
            .combinedClickable(enabled = enabled, onClick = onClick)
            .testTag(tag)
            .padding(vertical = 10.dp, horizontal = 6.dp)
            .alpha(if (enabled) 1f else 0.5f),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(6.dp),
    ) {
        Box(
            modifier = Modifier.fillMaxWidth().height(WIDGET_PREVIEW_SIZE + 4.dp),
            contentAlignment = Alignment.Center,
        ) {
            visual()
        }
        Text(
            name,
            style = MaterialTheme.typography.bodySmall,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
            textAlign = TextAlign.Center,
        )
        Text(
            status ?: desc,
            style = MaterialTheme.typography.labelSmall,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
            textAlign = TextAlign.Center,
        )
    }
}

/**
 * 预置+自定义两分组的选键列表（不含文本行）：统一属性面板选键 pane 用（picker 已改
 * chip 网格）。caps 门控灰显、「PC 不支持」文案、[placedKeys] 已放置去重（方向绑定传空集）。
 * 点击经 [onPick] 回传绑定。
 */
@Composable
internal fun KeyPickList(
    caps: Capabilities,
    customHotkeys: List<CustomHotkey>,
    onPick: (binding: HotkeyBinding) -> Unit,
    placedKeys: Set<Any> = emptySet(),
    onCreateCustom: (() -> Unit)? = null,
) {
    Text("预置（HOTKEY → PC 映射表）", style = MaterialTheme.typography.titleSmall)
    WorkspacePresets.ALL.forEach { preset ->
        val placed = HotkeyBinding.Preset(preset.id).dedupKey in placedKeys
        val capOk = if (preset.consumer) caps.consumer else caps.macros
        PickerRow(
            label = preset.label + if (capOk) "" else "（PC 不支持）",
            trailing = if (placed) "已放置" else null,
            enabled = !placed && capOk,
            onClick = { onPick(HotkeyBinding.Preset(preset.id)) },
        )
    }
    Text("自定义（键序直传）", style = MaterialTheme.typography.titleSmall, modifier = Modifier.padding(top = 8.dp))
    if (!caps.customKeys) {
        Text(
            "PC Agent 版本较低（<0.7.0），自定义快捷键不可用——升级 PC 端并重连后启用",
            style = MaterialTheme.typography.bodySmall,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
        )
    } else {
        customHotkeys.forEach { custom ->
            val placed = HotkeyBinding.Custom(custom.id).dedupKey in placedKeys
            PickerRow(
                label = custom.label,
                trailing = if (placed) "已放置" else null,
                enabled = !placed,
                onClick = { onPick(HotkeyBinding.Custom(custom.id)) },
            )
        }
        onCreateCustom?.let { create -> TextButton(onClick = create) { Text("＋ 新建自定义按键") } }
    }
    Text("手柄按键（ViGEm 虚拟手柄）", style = MaterialTheme.typography.titleSmall, modifier = Modifier.padding(top = 8.dp))
    if (!caps.gamepad) {
        Text(
            "PC 端虚拟手柄不可用（未安装 ViGEmBus 驱动）——安装驱动并重连后启用",
            style = MaterialTheme.typography.bodySmall,
            color = MaterialTheme.colorScheme.onSurfaceVariant,
        )
    } else {
        GamepadButtons.ALL.forEach { button ->
            val placed = HotkeyBinding.Gamepad(button.id).dedupKey in placedKeys
            PickerRow(
                label = button.label,
                trailing = if (placed) "已放置" else null,
                enabled = !placed,
                onClick = { onPick(HotkeyBinding.Gamepad(button.id)) },
            )
        }
    }
}

/** picker/选键面板选项行（KeyPickList 用）：左标签右状态角标，禁用灰显。 */
@OptIn(ExperimentalFoundationApi::class)
@Composable
internal fun PickerRow(
    label: String,
    trailing: String?,
    enabled: Boolean,
    onClick: () -> Unit,
    modifier: Modifier = Modifier,
) {
    Row(
        modifier = modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(8.dp))
            .background(MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.5f))
            .combinedClickable(enabled = enabled, onClick = onClick)
            .padding(horizontal = 12.dp, vertical = 10.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Text(
            label,
            style = MaterialTheme.typography.bodyMedium,
            color = if (enabled) MaterialTheme.colorScheme.onSurface else MaterialTheme.colorScheme.onSurfaceVariant,
            modifier = Modifier.alpha(if (enabled) 1f else 0.5f),
            maxLines = 1,
            overflow = TextOverflow.Ellipsis,
        )
        Spacer(modifier = Modifier.weight(1f))
        if (trailing != null) {
            Text(trailing, style = MaterialTheme.typography.labelSmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
        }
    }
}

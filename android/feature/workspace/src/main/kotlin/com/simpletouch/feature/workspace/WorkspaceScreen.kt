package com.simpletouch.feature.workspace

import android.app.Activity
import android.net.Uri
import android.view.WindowManager
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.border
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import com.simpletouch.protocol.Capabilities
import com.simpletouch.protocol.CustomHotkey
import com.simpletouch.protocol.InputChannel
import com.simpletouch.protocol.InputEvent
import kotlin.math.abs
import kotlin.math.roundToInt

/**
 * 自定义工作台画布（0.10.0；0.18.0 瘦身为编排层）：触摸板与快捷键组件都是画布组件，
 * 按方案几何（比例坐标）摆放；王者式编辑态支持拖动/尺寸滑杆/形状切换/增删组件/另存为。
 * 渲染（WorkspaceButton/三手势 Widget）、编辑工具栏、picker、弹层挂载（WidgetSheetHost）、
 * 文本输入（TextInputSheet）各自独立文件——本文件只管状态编排与触发接线。
 *
 * - 运行态：触摸板槽位（app 注入 [com.simpletouch.feature.touchpad.TouchpadGestureArea]）
 *   承载手势语义；点按组件经 [TriggerSender.sendBinding] 发 HOTKEY/HOTKEY_KEYS，文本组件
 *   （trigger=null 的 Action）点按唤出 [TextInputSheet] 实时同步输入，z 序=组件列表顺序
 * - 编辑态（[editing]=true，草稿由 app 层 SettingsStore.draftScheme 托管）：运行态手势停用，
 *   画布铺网格，组件可拖动/选中；保存/取消/另存为回调 app
 * - 按钮覆盖在触摸板上时（z 序在上）点按优先命中按钮——触摸板手势层 awaitFirstDown
 *   requireUnconsumed=true 保证被消费的按下不再触发指针事件（经验 #33）
 * - 触发反馈统一为一个 [onTriggerFeedback] 回调（app 装配层按 soundEnabled/vibrationEnabled
 *   分发到两播放器），单事件一次粒度由 [TriggerSender] 保证
 */
@OptIn(ExperimentalFoundationApi::class)
@Composable
fun WorkspaceScreen(
    channel: InputChannel,
    caps: Capabilities,
    scheme: LayoutScheme,
    editing: Boolean,
    customHotkeys: List<CustomHotkey>,
    touchpad: @Composable (Modifier) -> Unit,
    onDraftChange: (LayoutScheme) -> Unit,
    onSave: () -> Unit,
    onCancel: () -> Unit,
    onSaveAsNew: (String) -> Boolean,
    onEditCustom: (CustomHotkey) -> Unit,
    onCreateCustom: () -> Unit,
    // 触发反馈（0.18.0 统一）：触发发送成功后回调组件反馈（音效+震动两通道一并）
    onTriggerFeedback: (TriggerFeedback) -> Unit = { _ -> },
    // 音效弹层（0.15.0）：列表/试听/导入/删除由 app 层 SoundEffectPlayer 装配（触摸板槽位注入同款解耦）
    sounds: List<ResourceItem> = emptyList(),
    globalSoundVolume: Float = 1f,
    onPreviewSound: (String, Float?) -> Unit = { _, _ -> },
    onDeleteSound: (String) -> Unit = {},
    /** null=音效弹层隐藏导入入口（SAF 导入能力在 app 层装配时才提供）。 */
    onImportSound: ((Uri) -> String?)? = null,
    // 自定义图标（0.16.0）：列表/位图解析/导入/删除由 app 层 IconStore 装配
    icons: List<ResourceItem> = emptyList(),
    /** 自定义图标位图解析（`file:` 域文件名；null=弹层自定义组显示占位框）。 */
    resolveCustomIcon: ((String) -> ImageBitmap?)? = null,
    onDeleteIcon: (String) -> Unit = {},
    /** null=图标弹层隐藏导入入口（SAF 导入能力在 app 层装配时才提供）。 */
    onImportIcon: ((Uri) -> String?)? = null,
    // 触发震动（0.17.0）：列表/试震/编辑器保存/删除由 app 层 VibrationPlayer 装配
    patterns: List<ResourceItem> = emptyList(),
    globalVibeIntensity: Float = 1f,
    onPreviewVibration: (String, Float?) -> Unit = { _, _ -> },
    /** 编辑器草稿试震（未保存段序列，app 层 playSegments 同源缩放）。 */
    onPreviewVibeDraft: (List<VibeSegment>, Float) -> Unit = { _, _ -> },
    onDeleteVibe: (String) -> Unit = {},
    /** 编辑器保存自定义模式（同步 IO，弹层内切线程）；返回实际标识（重名避让），失败 null。 */
    onSaveVibe: (String, List<VibeSegment>) -> String? = { _, _ -> null },
    /** 设备是否支持振幅调节（false=编辑面板提示强度将被忽略，仅节奏生效）。 */
    supportsAmplitudeControl: Boolean = true,
) {
    // 屏幕常亮（沿袭原 TouchpadScreen 惯例）
    val view = LocalView.current
    LaunchedEffect(Unit) {
        (view.context as? Activity)?.window?.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
    }
    DisposableEffect(Unit) {
        onDispose {
            (view.context as? Activity)?.window?.clearFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        }
    }

    val latestScheme by rememberUpdatedState(scheme)
    val latestCustomHotkeys by rememberUpdatedState(customHotkeys)

    // 编辑态选中组件（TOUCHPAD_WIDGET_ID=触摸板，其余=组件 id）
    var selectedId by remember { mutableStateOf<Long?>(null) }
    LaunchedEffect(editing) { selectedId = null }

    var showAddPicker by remember { mutableStateOf(false) }
    var showSaveAs by remember { mutableStateOf(false) }
    var showTextInput by remember { mutableStateOf(false) }
    // 编辑态组件弹层（0.18.0 统一状态，替代旧六个独立弹层变量）
    var sheet by remember { mutableStateOf<WidgetSheet?>(null) }

    // 摇杆按住键跨组件计数（0.14.0）：Screen 级共享，防多摇杆绑同一键时 down/up 竞态
    val joystickHoldTracker = remember { JoystickHoldTracker() }

    // 孤儿组件渲染过滤（custom 引用无定义）
    val visibleWidgets = remember(scheme.widgets, customHotkeys) {
        WorkspaceGeometry.filterOrphans(scheme.widgets, customHotkeys)
    }

    Column(modifier = Modifier.fillMaxSize()) {
        BoxWithConstraints(
            modifier = Modifier
                .fillMaxSize()
                .weight(1f)
                .testTag(WORKSPACE_CANVAS_TAG)
                .then(
                    if (editing) {
                        Modifier.drawBehind {
                            val line = Color.White.copy(alpha = 0.08f)
                            val stepX = size.width / 10f
                            val stepY = size.height / 10f
                            for (i in 1..9) {
                                drawLine(line, Offset(i * stepX, 0f), Offset(i * stepX, size.height))
                                drawLine(line, Offset(0f, i * stepY), Offset(size.width, i * stepY))
                            }
                        }
                    } else {
                        Modifier
                    }
                ),
        ) {
            val canvasW = constraints.maxWidth.toFloat()
            val canvasH = constraints.maxHeight.toFloat()

            val tp = scheme.touchpad
            val tpOffset = Modifier.offset {
                IntOffset((tp.x * canvasW).roundToInt(), (tp.y * canvasH).roundToInt())
            }
            val tpSize = Modifier.size(
                with(LocalDensity.current) { (tp.w * canvasW).toDp() },
                with(LocalDensity.current) { (tp.h * canvasH).toDp() },
            )

            // 触摸板槽位（app 注入手势表面；编辑态由 app 以 enabled=false 注入）
            touchpad(tpOffset.then(tpSize))

            if (editing) {
                TouchpadEditOverlay(
                    tpOffset = tpOffset,
                    tpSize = tpSize,
                    selected = selectedId == WorkspaceGeometry.TOUCHPAD_WIDGET_ID,
                    onSelect = { selectedId = WorkspaceGeometry.TOUCHPAD_WIDGET_ID },
                    onDrag = { amount ->
                        onDraftChange(
                            latestScheme.moveWidget(
                                WorkspaceGeometry.TOUCHPAD_WIDGET_ID,
                                amount.x / canvasW,
                                amount.y / canvasH,
                            )
                        )
                    },
                )
            } else {
                // 手势提示覆盖（无 pointerInput，不拦截触摸）
                Box(modifier = tpOffset.then(tpSize), contentAlignment = Alignment.BottomCenter) {
                    Text(
                        "单指滑动=移动 · 点按=左键 · 长按=拖拽 · 双指点按=右键 · 双指滑动=滚轮 · 三指点按=中键",
                        style = MaterialTheme.typography.labelSmall,
                        color = MaterialTheme.colorScheme.onSurface.copy(alpha = 0.45f),
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                        modifier = Modifier.padding(bottom = 6.dp),
                    )
                }
            }

            visibleWidgets.forEach { w ->
                CanvasWidgetNode(
                    widget = w,
                    canvasW = canvasW,
                    canvasH = canvasH,
                    editing = editing,
                    selectedId = selectedId,
                    caps = caps,
                    customHotkeys = latestCustomHotkeys,
                    resolveCustomIcon = resolveCustomIcon,
                    onSelect = { selectedId = w.id },
                    onDrag = { amount ->
                        onDraftChange(
                            latestScheme.moveWidget(w.id, amount.x / canvasW, amount.y / canvasH)
                        )
                    },
                    channel = channel,
                    holdTracker = joystickHoldTracker,
                    onTriggerFeedback = onTriggerFeedback,
                    onEditText = { showTextInput = true },
                    onEditCustom = onEditCustom,
                )
            }
        }

        if (editing) {
            val selected = selectedId?.let { scheme.findWidget(it) }
            EditToolbar(
                scheme = scheme,
                selectedId = selectedId,
                entries = buildList {
                    when (selected) {
                        is Knob -> add(ToolbarEntry("旋钮设置") { sheet = WidgetSheet.Knob(selected.id, selected.config) })
                        is Wheel -> add(ToolbarEntry("滚轮设置") { sheet = WidgetSheet.Wheel(selected.id, selected.config) })
                        is Joystick -> add(ToolbarEntry("摇杆设置") { sheet = WidgetSheet.Joystick(selected.id, selected.config) })
                        else -> Unit
                    }
                    if (selected is Action) {
                        add(ToolbarEntry("图标") { sheet = WidgetSheet.Icon(selected.id, selected.icon?.toTag()) })
                    }
                    if (selected?.feedbackOrNull != null) {
                        val feedback = selected.feedbackOrNull
                        add(
                            ToolbarEntry("音效") {
                                sheet = WidgetSheet.Sound(selected.id, feedback?.sound?.toTag(), feedback?.soundGain)
                            },
                        )
                        add(
                            ToolbarEntry("震动") {
                                sheet = WidgetSheet.Vibe(selected.id, feedback?.vibration?.toTag(), feedback?.vibeGain)
                            },
                        )
                    }
                },
                onResizeW = { newW -> selectedId?.let { onDraftChange(latestScheme.resizeWidget(it, newW = newW, newH = null)) } },
                onResizeH = { newH -> selectedId?.let { onDraftChange(latestScheme.resizeWidget(it, newW = null, newH = newH)) } },
                onSelectShape = { shape -> selectedId?.let { onDraftChange(latestScheme.withShape(it, shape)) } },
                onAddClick = { showAddPicker = true },
                onDeleteClick = {
                    selectedId?.takeIf { it != WorkspaceGeometry.TOUCHPAD_WIDGET_ID }?.let {
                        onDraftChange(latestScheme.withoutWidget(it))
                        selectedId = null
                    }
                },
                onSave = onSave,
                onCancel = onCancel,
                onSaveAs = { showSaveAs = true },
            )
        }
    }

    if (showAddPicker) {
        AddWidgetPicker(
            scheme = scheme,
            caps = caps,
            customHotkeys = customHotkeys,
            onAdd = { widget ->
                onDraftChange(latestScheme.withAddedWidget(widget))
                showAddPicker = false
            },
            onAddKnob = {
                showAddPicker = false
                sheet = WidgetSheet.Knob(editingId = null, config = KnobConfig.DEFAULT)
            },
            onAddWheel = {
                showAddPicker = false
                sheet = WidgetSheet.Wheel(editingId = null, config = WheelConfig.DEFAULT)
            },
            onAddJoystick = {
                showAddPicker = false
                sheet = WidgetSheet.Joystick(editingId = null, config = JoystickConfig.DEFAULT)
            },
            onCreateCustom = {
                showAddPicker = false
                onCreateCustom()
            },
            onDismiss = { showAddPicker = false },
        )
    }

    if (showSaveAs) {
        SaveAsDialog(
            onConfirm = { name ->
                if (onSaveAsNew(name)) showSaveAs = false
            },
            onDismiss = { showSaveAs = false },
        )
    }

    if (showTextInput) {
        TextInputSheet(
            onInput = { inserted, deleted ->
                // 回删先发（KEY 退格 down/up 对，与自研 IME 触摸条同模式），插入后发（TEXT 直注）
                repeat(deleted) {
                    channel.send(InputEvent.KeyPress(HID_BACKSPACE_USAGE, down = true, mods = 0))
                    channel.send(InputEvent.KeyPress(HID_BACKSPACE_USAGE, down = false, mods = 0))
                }
                if (inserted.isNotEmpty()) channel.send(InputEvent.TextInput(inserted))
            },
            onDismiss = { showTextInput = false },
        )
    }

    WidgetSheetHost(
        sheet = sheet,
        caps = caps,
        customHotkeys = customHotkeys,
        sounds = sounds,
        globalSoundVolume = globalSoundVolume,
        onPreviewSound = onPreviewSound,
        onDeleteSound = onDeleteSound,
        onImportSound = onImportSound,
        icons = icons,
        resolveCustomIcon = resolveCustomIcon,
        onDeleteIcon = onDeleteIcon,
        onImportIcon = onImportIcon,
        patterns = patterns,
        globalVibeIntensity = globalVibeIntensity,
        supportsAmplitudeControl = supportsAmplitudeControl,
        onPreviewVibration = onPreviewVibration,
        onPreviewVibeDraft = onPreviewVibeDraft,
        onDeleteVibe = onDeleteVibe,
        onSaveVibe = onSaveVibe,
        scheme = latestScheme,
        onDraftChange = onDraftChange,
        onDismiss = { sheet = null },
    )
}

/** 编辑态触摸板覆盖层（点选+拖动，位于触摸板之上、组件之下）。 */
@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun TouchpadEditOverlay(
    tpOffset: Modifier,
    tpSize: Modifier,
    selected: Boolean,
    onSelect: () -> Unit,
    onDrag: (Offset) -> Unit,
) {
    Box(
        modifier = tpOffset
            .then(tpSize)
            .border(
                width = 2.dp,
                color = if (selected) MaterialTheme.colorScheme.primary else MaterialTheme.colorScheme.outline.copy(alpha = 0.5f),
                shape = RoundedCornerShape(16.dp),
            )
            .combinedClickable(onClick = onSelect)
            .pointerInput(Unit) {
                detectDragGestures(
                    onDragStart = { onSelect() },
                    onDrag = { change, amount ->
                        change.consume()
                        onDrag(amount)
                    },
                )
            },
    )
}

/** 单个画布组件渲染与触发接线（按 sealed 类型分发；0.18.0 替代旧四分支 if-else 链）。 */
@Composable
private fun CanvasWidgetNode(
    widget: CanvasWidget,
    canvasW: Float,
    canvasH: Float,
    editing: Boolean,
    selectedId: Long?,
    caps: Capabilities,
    customHotkeys: List<CustomHotkey>,
    resolveCustomIcon: ((String) -> ImageBitmap?)?,
    onSelect: () -> Unit,
    onDrag: (Offset) -> Unit,
    channel: InputChannel,
    holdTracker: JoystickHoldTracker,
    onTriggerFeedback: (TriggerFeedback) -> Unit,
    onEditText: () -> Unit,
    onEditCustom: (CustomHotkey) -> Unit,
) {
    val selected = selectedId == widget.id
    val enabled = WidgetCapabilities.isEnabled(widget, caps, customHotkeys)
    when (widget) {
        is Action -> WorkspaceButton(
            widget = widget,
            canvasW = canvasW,
            canvasH = canvasH,
            label = WidgetCapabilities.label(widget, customHotkeys),
            editing = editing,
            selected = selected,
            enabled = enabled,
            resolveCustomIcon = resolveCustomIcon,
            onSelect = onSelect,
            onClick = {
                if (widget.trigger == null) {
                    onEditText()
                } else {
                    TriggerSender.sendBinding(
                        channel = channel,
                        binding = widget.trigger,
                        times = 1,
                        customKeys = customHotkeys,
                        feedback = widget.feedback,
                        onFeedback = onTriggerFeedback,
                    )
                }
            },
            onLongClick = if (!editing && widget.trigger is HotkeyBinding.Custom) {
                { customHotkeys.firstOrNull { it.id == widget.trigger.hotkeyId }?.let(onEditCustom) }
            } else {
                null
            },
            onDrag = onDrag,
        )
        is Knob -> KnobWidget(
            widget = widget,
            canvasW = canvasW,
            canvasH = canvasH,
            editing = editing,
            selected = selected,
            enabled = enabled,
            onSelect = onSelect,
            onDrag = onDrag,
            onRotate = { triggers ->
                TriggerSender.sendBinding(
                    channel = channel,
                    binding = if (triggers > 0) widget.config.cw else widget.config.ccw,
                    times = abs(triggers),
                    customKeys = customHotkeys,
                    feedback = widget.feedback,
                    onFeedback = onTriggerFeedback,
                )
            },
        )
        is Wheel -> WheelWidget(
            widget = widget,
            canvasW = canvasW,
            canvasH = canvasH,
            editing = editing,
            selected = selected,
            enabled = enabled,
            onSelect = onSelect,
            onDrag = onDrag,
            onWheel = { triggers ->
                TriggerSender.sendBinding(
                    channel = channel,
                    binding = if (triggers > 0) widget.config.positive else widget.config.negative,
                    times = abs(triggers),
                    customKeys = customHotkeys,
                    feedback = widget.feedback,
                    onFeedback = onTriggerFeedback,
                )
            },
        )
        is Joystick -> JoystickWidget(
            widget = widget,
            canvasW = canvasW,
            canvasH = canvasH,
            editing = editing,
            selected = selected,
            enabled = enabled,
            onSelect = onSelect,
            onDrag = onDrag,
            onHeldKeys = { keys ->
                TriggerSender.sendHeldKeys(channel, holdTracker, widget.id, keys)
            },
        )
    }
}

/** 画布 testTag（androidTest 定位）。 */
const val WORKSPACE_CANVAS_TAG = "workspace_canvas"

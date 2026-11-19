package com.simpletouch.feature.workspace

import android.app.Activity
import android.net.Uri
import android.view.WindowManager
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.imePadding
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.FilterChip
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Slider
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.painter.BitmapPainter
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.text.input.TextFieldValue
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Dialog
import com.simpletouch.protocol.Capabilities
import com.simpletouch.protocol.CustomHotkey
import com.simpletouch.protocol.InputChannel
import com.simpletouch.protocol.InputEvent
import kotlin.math.abs
import kotlin.math.roundToInt

/**
 * 自定义工作台画布（0.10.0）：触摸板与快捷键按钮都是画布组件，按方案几何（比例坐标）
 * 摆放；王者式编辑态支持拖动/尺寸滑杆/形状切换/增删按键/另存为。
 *
 * - 运行态：触摸板槽位（app 注入 [com.simpletouch.feature.touchpad.TouchpadGestureArea]）
 *   承载手势语义；快捷键按钮点按发 HOTKEY/HOTKEY_KEYS，文本组件（0.11.0）点按唤出底部输入层
 *   实时同步输入到 PC（0.11.1：提交逐段 TEXT+回删 KEY 退格，caps.textInject 门控灰显）；z 序=按钮列表顺序
 * - 编辑态（[editing]=true，草稿由 app 层 SettingsStore.draftScheme 托管）：运行态手势停用
 *   （触摸板槽位以 enabled=false 注入），画布铺网格，组件可拖动/选中；保存/取消/另存为回调 app
 * - 按钮覆盖在触摸板上时（z 序在上）点按优先命中按钮——触摸板手势层 awaitFirstDown
 *   requireUnconsumed=true 保证被消费的按下不再触发指针事件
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
    // 触发音效（0.15.0）：全部带默认值（既有测试/调用点零改动）；播放/试听/导入由 app 层装配
    // （SoundEffectPlayer 在 app 模块，workspace 只回传音效标识——触摸板槽位注入同款解耦）
    // 0.15.4：回调第二参=组件音量（null=跟随全局，见 ButtonWidget.soundVolume）
    sounds: List<SoundItem> = emptyList(),
    globalSoundVolume: Float = 1f,
    onTriggerSound: (String?, Float?) -> Unit = { _, _ -> },
    onPreviewSound: (String, Float?) -> Unit = { _, _ -> },
    onDeleteSound: (String) -> Unit = {},
    /** null=音效弹层隐藏导入入口（SAF 导入能力在 app 层装配时才提供）。 */
    onImportSound: ((Uri) -> String?)? = null,
    // 自定义图标（0.16.0）：内置目录 + 自定义导入；渲染/回写在 workspace，能力在 app 层装配
    // （IconStore 在 app 模块；组合期 resolveIcon 纯缓存查询——预解码在启动/刷新时后台完成）
    icons: List<IconItem> = emptyList(),
    /** 自定义图标位图解析（`file:` 域；null=弹层自定义组显示占位框）。 */
    resolveCustomIcon: ((String) -> ImageBitmap?)? = null,
    onDeleteIcon: (String) -> Unit = {},
    /** null=图标弹层隐藏导入入口（SAF 导入能力在 app 层装配时才提供）。 */
    onImportIcon: ((Uri) -> String?)? = null,
    // 触发震动（0.17.0）：独立于音效的第二反馈通道；模式目录/编辑器保存/删除/试震由 app 层
    // VibrationPlayer 装配（workspace 只回传模式标识与段序列——触摸板槽位注入同款解耦）
    // 0.17.0：回调第二参=组件强度（null=跟随全局，见 ButtonWidget.vibrationIntensity）
    patterns: List<VibeItem> = emptyList(),
    globalVibeIntensity: Float = 1f,
    onTriggerVibration: (String?, Float?) -> Unit = { _, _ -> },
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

    // 编辑态选中组件（TOUCHPAD_WIDGET_ID=触摸板，其余=按钮 id）
    var selectedId by remember { mutableStateOf<Long?>(null) }
    LaunchedEffect(editing) { selectedId = null }

    var showAddPicker by remember { mutableStateOf(false) }
    var showSaveAs by remember { mutableStateOf(false) }
    var showTextInput by remember { mutableStateOf(false) }

    // 旋钮配置弹层（0.12.0）：null=关闭；editingId=null=picker 新建流程，否则=编辑既有组件
    var knobSheet by remember { mutableStateOf<KnobSheetRequest?>(null) }

    // 滚轮配置弹层（0.13.0）：同旋钮双层语义
    var wheelSheet by remember { mutableStateOf<WheelSheetRequest?>(null) }

    // 摇杆配置弹层（0.14.0）：同旋钮双层语义
    var joystickSheet by remember { mutableStateOf<JoystickSheetRequest?>(null) }

    // 音效选择弹层（0.15.0）：仅编辑态、preset/custom 按钮；initial=当前音效标识（null=静音）
    var soundSheet by remember { mutableStateOf<SoundSheetRequest?>(null) }

    // 图标选择弹层（0.16.0）：仅编辑态、preset/custom/text 点按语义按钮；initial=当前图标标识（null=文字标签）
    var iconSheet by remember { mutableStateOf<IconSheetRequest?>(null) }

    // 震动模式选择弹层（0.17.0）：仅编辑态、preset/custom/knob/wheel；initial=当前模式标识（null=不震）
    var vibeSheet by remember { mutableStateOf<VibeSheetRequest?>(null) }

    // 摇杆按住键跨组件计数（0.14.0）：Screen 级共享，防多摇杆绑同一键时 down/up 竞态
    val joystickHoldTracker = remember { JoystickHoldTracker() }

    // 孤儿按钮渲染过滤（custom refId 无定义）
    val visibleButtons = remember(scheme.buttons, customHotkeys) {
        WorkspaceGeometry.filterOrphans(scheme.buttons, customHotkeys)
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
            val density = LocalDensity.current
            val canvasW = constraints.maxWidth.toFloat()
            val canvasH = constraints.maxHeight.toFloat()

            val tp = scheme.touchpad
            val tpOffset = Modifier.offset {
                IntOffset((tp.x * canvasW).roundToInt(), (tp.y * canvasH).roundToInt())
            }
            val tpSize = Modifier.size(
                with(density) { (tp.w * canvasW).toDp() },
                with(density) { (tp.h * canvasH).toDp() },
            )

            // 触摸板槽位（app 注入手势表面；编辑态由 app 以 enabled=false 注入）
            touchpad(tpOffset.then(tpSize))

            if (editing) {
                // 触摸板编辑覆盖层：点选+拖动（位于触摸板之上、按钮之下）
                Box(
                    modifier = tpOffset
                        .then(tpSize)
                        .border(
                            width = 2.dp,
                            color = if (selectedId == WorkspaceGeometry.TOUCHPAD_WIDGET_ID) {
                                MaterialTheme.colorScheme.primary
                            } else {
                                MaterialTheme.colorScheme.outline.copy(alpha = 0.5f)
                            },
                            shape = RoundedCornerShape(16.dp),
                        )
                        .combinedClickable(onClick = { selectedId = WorkspaceGeometry.TOUCHPAD_WIDGET_ID })
                        .pointerInput(editing) {
                            if (!editing) return@pointerInput
                            detectDragGestures(
                                onDragStart = { selectedId = WorkspaceGeometry.TOUCHPAD_WIDGET_ID },
                                onDrag = { change, amount ->
                                    change.consume()
                                    onDraftChange(
                                        latestScheme.moveWidget(
                                            WorkspaceGeometry.TOUCHPAD_WIDGET_ID,
                                            amount.x / canvasW,
                                            amount.y / canvasH,
                                        )
                                    )
                                },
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

            visibleButtons.forEach { b ->
                if (b.kind == ButtonKind.KNOB) {
                    // 旋钮组件（0.12.0）：运行态旋转手势按方向触发，不走点按发送
                    KnobWidget(
                        widget = b,
                        canvasW = canvasW,
                        canvasH = canvasH,
                        editing = editing,
                        selected = selectedId == b.id,
                        enabled = widgetEnabled(b, caps, latestCustomHotkeys),
                        onSelect = { selectedId = b.id },
                        onDrag = { amount ->
                            onDraftChange(
                                latestScheme.moveWidget(b.id, amount.x / canvasW, amount.y / canvasH)
                            )
                        },
                        onRotate = { triggers ->
                            sendKnobTriggers(channel, b, triggers, latestCustomHotkeys, onTriggerSound, onTriggerVibration)
                        },
                    )
                } else if (b.kind == ButtonKind.WHEEL) {
                    // 滚轮组件（0.13.0）：运行态轴向拖动按方向触发，不走点按发送
                    WheelWidget(
                        widget = b,
                        canvasW = canvasW,
                        canvasH = canvasH,
                        editing = editing,
                        selected = selectedId == b.id,
                        enabled = widgetEnabled(b, caps, latestCustomHotkeys),
                        onSelect = { selectedId = b.id },
                        onDrag = { amount ->
                            onDraftChange(
                                latestScheme.moveWidget(b.id, amount.x / canvasW, amount.y / canvasH)
                            )
                        },
                        onWheel = { triggers ->
                            sendWheelTriggers(channel, b, triggers, latestCustomHotkeys, onTriggerSound, onTriggerVibration)
                        },
                    )
                } else if (b.kind == ButtonKind.JOYSTICK) {
                    // 摇杆组件（0.14.0）：运行态推向按住触发（KEY down/up 按住语义），不走点按发送
                    JoystickWidget(
                        widget = b,
                        canvasW = canvasW,
                        canvasH = canvasH,
                        editing = editing,
                        selected = selectedId == b.id,
                        enabled = widgetEnabled(b, caps, latestCustomHotkeys),
                        onSelect = { selectedId = b.id },
                        onDrag = { amount ->
                            onDraftChange(
                                latestScheme.moveWidget(b.id, amount.x / canvasW, amount.y / canvasH)
                            )
                        },
                        onHeldKeys = { keys ->
                            sendJoystickKeys(channel, joystickHoldTracker, b.id, keys)
                        },
                    )
                } else {
                    WorkspaceButton(
                        widget = b,
                        canvasW = canvasW,
                        canvasH = canvasH,
                        label = buttonLabel(b, latestCustomHotkeys),
                        editing = editing,
                        selected = selectedId == b.id,
                        enabled = widgetEnabled(b, caps, latestCustomHotkeys),
                        resolveCustomIcon = resolveCustomIcon,
                        onSelect = { selectedId = b.id },
                        onClick = {
                            if (b.kind == ButtonKind.TEXT) {
                                showTextInput = true
                            } else {
                                sendClick(channel, b, latestCustomHotkeys, onTriggerSound, onTriggerVibration)
                            }
                        },
                        onLongClick = if (!editing && b.kind == ButtonKind.CUSTOM) {
                            { latestCustomHotkeys.firstOrNull { it.id == b.refId }?.let(onEditCustom) }
                        } else {
                            null
                        },
                        onDrag = { amount ->
                            onDraftChange(
                                latestScheme.moveWidget(b.id, amount.x / canvasW, amount.y / canvasH)
                            )
                        },
                    )
                }
            }
        }

        if (editing) {
            EditToolbar(
                scheme = scheme,
                selectedId = selectedId,
                onResizeW = { newW -> selectedId?.let { onDraftChange(latestScheme.resizeWidget(it, newW = newW, newH = null)) } },
                onResizeH = { newH -> selectedId?.let { onDraftChange(latestScheme.resizeWidget(it, newW = null, newH = newH)) } },
                onSelectShape = { shape -> selectedId?.let { onDraftChange(latestScheme.withButtonShape(it, shape)) } },
                onKnobSettings = selectedId
                    ?.takeIf { it != WorkspaceGeometry.TOUCHPAD_WIDGET_ID }
                    ?.takeIf { scheme.findButton(it)?.kind == ButtonKind.KNOB }
                    ?.let { id ->
                        {
                            knobSheet = KnobSheetRequest(
                                editingId = id,
                                initial = scheme.findButton(id)?.knob ?: KnobConfig.DEFAULT,
                            )
                        }
                    },
                onWheelSettings = selectedId
                    ?.takeIf { it != WorkspaceGeometry.TOUCHPAD_WIDGET_ID }
                    ?.takeIf { scheme.findButton(it)?.kind == ButtonKind.WHEEL }
                    ?.let { id ->
                        {
                            wheelSheet = WheelSheetRequest(
                                editingId = id,
                                initial = scheme.findButton(id)?.wheel ?: WheelConfig.DEFAULT,
                            )
                        }
                    },
                onJoystickSettings = selectedId
                    ?.takeIf { it != WorkspaceGeometry.TOUCHPAD_WIDGET_ID }
                    ?.takeIf { scheme.findButton(it)?.kind == ButtonKind.JOYSTICK }
                    ?.let { id ->
                        {
                            joystickSheet = JoystickSheetRequest(
                                editingId = id,
                                initial = scheme.findButton(id)?.joystick ?: JoystickConfig.DEFAULT,
                            )
                        }
                    },
                onSoundSettings = selectedId
                    ?.takeIf { it != WorkspaceGeometry.TOUCHPAD_WIDGET_ID }
                    ?.takeIf {
                        // 音效入口组件域（0.15.2 起）：preset/custom 点按 + knob/wheel 手势（单事件一次）
                        scheme.findButton(it)?.kind in SOUND_WIDGET_KINDS
                    }
                    ?.let { id ->
                        {
                            soundSheet = SoundSheetRequest(
                                editingId = id,
                                initial = scheme.findButton(id)?.sound,
                                initialVolume = scheme.findButton(id)?.soundVolume,
                            )
                        }
                    },
                onIconSettings = selectedId
                    ?.takeIf { it != WorkspaceGeometry.TOUCHPAD_WIDGET_ID }
                    ?.takeIf {
                        // 图标入口组件域（0.16.0）：preset/custom/text 点按语义按钮
                        scheme.findButton(it)?.kind in ICON_WIDGET_KINDS
                    }
                    ?.let { id ->
                        {
                            iconSheet = IconSheetRequest(
                                editingId = id,
                                initial = scheme.findButton(id)?.icon,
                            )
                        }
                    },
                onVibeSettings = selectedId
                    ?.takeIf { it != WorkspaceGeometry.TOUCHPAD_WIDGET_ID }
                    ?.takeIf {
                        // 震动入口组件域（0.17.0）：与音效域一致——preset/custom 点按 + knob/wheel 手势
                        scheme.findButton(it)?.kind in VIBE_WIDGET_KINDS
                    }
                    ?.let { id ->
                        {
                            vibeSheet = VibeSheetRequest(
                                editingId = id,
                                initial = scheme.findButton(id)?.vibration,
                                initialIntensity = scheme.findButton(id)?.vibrationIntensity,
                            )
                        }
                    },
                onAddClick = { showAddPicker = true },
                onDeleteClick = {
                    selectedId?.takeIf { it != WorkspaceGeometry.TOUCHPAD_WIDGET_ID }?.let {
                        onDraftChange(latestScheme.withoutButton(it))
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
        AddButtonPicker(
            scheme = scheme,
            caps = caps,
            customHotkeys = customHotkeys,
            onAdd = { widget ->
                onDraftChange(latestScheme.withAddedButton(widget))
                showAddPicker = false
            },
            onAddKnob = {
                showAddPicker = false
                knobSheet = KnobSheetRequest(editingId = null, initial = KnobConfig.DEFAULT)
            },
            onAddWheel = {
                showAddPicker = false
                wheelSheet = WheelSheetRequest(editingId = null, initial = WheelConfig.DEFAULT)
            },
            onAddJoystick = {
                showAddPicker = false
                joystickSheet = JoystickSheetRequest(editingId = null, initial = JoystickConfig.DEFAULT)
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

    knobSheet?.let { request ->
        KnobConfigSheet(
            initial = request.initial,
            caps = caps,
            customHotkeys = customHotkeys,
            isCreate = request.editingId == null,
            onConfirm = { config ->
                val target = request.editingId
                if (target == null) {
                    // 新建旋钮：refId=创建时的 widget id（方案内唯一、无外部语义，去重不塌缩）
                    val newId = WorkspaceGeometry.newWidgetId(latestScheme.buttons)
                    onDraftChange(
                        latestScheme.withAddedButton(
                            ButtonWidget(
                                id = newId,
                                kind = ButtonKind.KNOB,
                                refId = newId,
                                shape = ButtonShape.PILL,
                                x = defaultX(latestScheme.buttons.size),
                                y = defaultY(latestScheme.buttons.size),
                                w = WorkspaceGeometry.DEFAULT_BUTTON_RECT.w,
                                h = WorkspaceGeometry.DEFAULT_BUTTON_RECT.h,
                                knob = config,
                            )
                        )
                    )
                } else {
                    onDraftChange(latestScheme.withKnobConfig(target, config))
                }
                knobSheet = null
            },
            onDismiss = { knobSheet = null },
        )
    }

    wheelSheet?.let { request ->
        WheelConfigSheet(
            initial = request.initial,
            caps = caps,
            customHotkeys = customHotkeys,
            isCreate = request.editingId == null,
            onConfirm = { config ->
                val target = request.editingId
                if (target == null) {
                    // 新建滚轮：refId=创建时的 widget id（同旋钮，方案内唯一、去重不塌缩）；
                    // 默认尺寸=纵向长条（横向由宽/高滑杆自行调整）
                    val newId = WorkspaceGeometry.newWidgetId(latestScheme.buttons)
                    onDraftChange(
                        latestScheme.withAddedButton(
                            ButtonWidget(
                                id = newId,
                                kind = ButtonKind.WHEEL,
                                refId = newId,
                                shape = ButtonShape.PILL,
                                x = defaultX(latestScheme.buttons.size),
                                y = defaultY(latestScheme.buttons.size),
                                w = WHEEL_DEFAULT_W,
                                h = WHEEL_DEFAULT_H,
                                wheel = config,
                            )
                        )
                    )
                } else {
                    onDraftChange(latestScheme.withWheelConfig(target, config))
                }
                wheelSheet = null
            },
            onDismiss = { wheelSheet = null },
        )
    }

    joystickSheet?.let { request ->
        JoystickConfigSheet(
            initial = request.initial,
            isCreate = request.editingId == null,
            onConfirm = { config ->
                val target = request.editingId
                if (target == null) {
                    // 新建摇杆：refId=创建时的 widget id（同旋钮，方案内唯一、去重不塌缩）；
                    // 默认尺寸=近似方形圆盘（宽/高滑杆自行调整）
                    val newId = WorkspaceGeometry.newWidgetId(latestScheme.buttons)
                    onDraftChange(
                        latestScheme.withAddedButton(
                            ButtonWidget(
                                id = newId,
                                kind = ButtonKind.JOYSTICK,
                                refId = newId,
                                shape = ButtonShape.PILL,
                                x = defaultX(latestScheme.buttons.size),
                                y = defaultY(latestScheme.buttons.size),
                                w = JOYSTICK_DEFAULT_W,
                                h = JOYSTICK_DEFAULT_H,
                                joystick = config,
                            )
                        )
                    )
                } else {
                    onDraftChange(latestScheme.withJoystickConfig(target, config))
                }
                joystickSheet = null
            },
            onDismiss = { joystickSheet = null },
        )
    }

    soundSheet?.let { request ->
        SoundPickSheet(
            request = request,
            sounds = sounds,
            globalVolume = globalSoundVolume,
            onPreview = onPreviewSound,
            onDelete = onDeleteSound,
            onImport = onImportSound,
            onSave = { sound, volume ->
                onDraftChange(latestScheme.withWidgetSound(request.editingId, sound, volume))
            },
            onDismiss = { soundSheet = null },
        )
    }

    iconSheet?.let { request ->
        IconPickSheet(
            request = request,
            icons = icons,
            resolveCustom = resolveCustomIcon,
            onDelete = onDeleteIcon,
            onImport = onImportIcon,
            onSave = { icon ->
                onDraftChange(latestScheme.withWidgetIcon(request.editingId, icon))
            },
            onDismiss = { iconSheet = null },
        )
    }

    vibeSheet?.let { request ->
        VibePickSheet(
            request = request,
            patterns = patterns,
            globalIntensity = globalVibeIntensity,
            supportsAmplitudeControl = supportsAmplitudeControl,
            onPreview = onPreviewVibration,
            onPreviewDraft = onPreviewVibeDraft,
            onDelete = onDeleteVibe,
            onSaveCustom = onSaveVibe,
            onSave = { vibe, intensity ->
                onDraftChange(latestScheme.withWidgetVibration(request.editingId, vibe, intensity))
            },
            onDismiss = { vibeSheet = null },
        )
    }
}

/** 旋钮配置弹层打开状态（0.12.0）：[editingId]=null 表示 picker 新建流程，否则为编辑既有组件 id。 */
private data class KnobSheetRequest(val editingId: Long?, val initial: KnobConfig)

/** 滚轮配置弹层打开状态（0.13.0）：语义同 [KnobSheetRequest]。 */
private data class WheelSheetRequest(val editingId: Long?, val initial: WheelConfig)

/** 摇杆配置弹层打开状态（0.14.0）：语义同 [KnobSheetRequest]。 */
private data class JoystickSheetRequest(val editingId: Long?, val initial: JoystickConfig)

// ---------- 按钮 ----------

/** 支持触发音效的组件域（0.15.2）：preset/custom 点按 + knob/wheel 手势（单事件一次）；joystick/text 不播。 */
private val SOUND_WIDGET_KINDS = setOf(ButtonKind.PRESET, ButtonKind.CUSTOM, ButtonKind.KNOB, ButtonKind.WHEEL)

/** 支持自定义图标的组件域（0.16.0）：preset/custom/text 点按语义按钮；knob/wheel/joystick 专属视觉不参与。 */
private val ICON_WIDGET_KINDS = setOf(ButtonKind.PRESET, ButtonKind.CUSTOM, ButtonKind.TEXT)

/** 支持触发震动的组件域（0.17.0）：与音效域一致——preset/custom 点按 + knob/wheel 手势（单事件一次）；joystick/text 不震。 */
private val VIBE_WIDGET_KINDS = setOf(ButtonKind.PRESET, ButtonKind.CUSTOM, ButtonKind.KNOB, ButtonKind.WHEEL)

/** 图标占按钮短边的比例（0.16.0：图标替代文字标签的渲染尺寸）。 */
private const val ICON_SIZE_FRACTION = 0.6f

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun WorkspaceButton(
    widget: ButtonWidget,
    canvasW: Float,
    canvasH: Float,
    label: String,
    editing: Boolean,
    selected: Boolean,
    enabled: Boolean,
    resolveCustomIcon: ((String) -> ImageBitmap?)?,
    onSelect: () -> Unit,
    onClick: () -> Unit,
    onLongClick: (() -> Unit)?,
    onDrag: (Offset) -> Unit,
) {
    val shape = if (widget.shape == ButtonShape.RECT) {
        RoundedCornerShape(10.dp)
    } else {
        RoundedCornerShape(percent = 50)
    }
    val colors = if (editing || enabled) {
        MaterialTheme.colorScheme.primary to MaterialTheme.colorScheme.onPrimary
    } else {
        MaterialTheme.colorScheme.surfaceVariant to MaterialTheme.colorScheme.onSurfaceVariant
    }
    val density = LocalDensity.current
    val widthDp = with(density) { (widget.w * canvasW).toDp() }
    val heightDp = with(density) { (widget.h * canvasH).toDp() }
    Box(
        modifier = Modifier
            .offset { IntOffset((widget.x * canvasW).roundToInt(), (widget.y * canvasH).roundToInt()) }
            .size(widthDp, heightDp)
            .testTag(buttonTag(widget.kind, widget.refId))
            .clip(shape)
            .background(colors.first)
            .border(
                width = 2.dp,
                color = if (selected) MaterialTheme.colorScheme.tertiary else Color.Transparent,
                shape = shape,
            )
            .combinedClickable(
                enabled = editing || enabled,
                onClick = { if (editing) onSelect() else onClick() },
                onLongClick = onLongClick,
            )
            .pointerInput(editing, widget.id) {
                if (!editing) return@pointerInput
                detectDragGestures(
                    onDragStart = { onSelect() },
                    onDrag = { change, amount ->
                        change.consume()
                        onDrag(amount)
                    },
                )
            },
        contentAlignment = Alignment.Center,
    ) {
        val labelText: @Composable () -> Unit = {
            Text(
                label,
                style = MaterialTheme.typography.bodyMedium,
                color = colors.second,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
            )
        }
        when (val iconId = widget.icon) {
            null -> labelText()
            else -> {
                // 图标替代文字标签（0.16.0）：内置矢量随主题色着色（灰显自动跟随）、导入图片
                // 原样显示（灰显半透明）；尺寸=短边×0.6；标识无效/位图未就绪回退文字标签
                val iconSize = minOf(widthDp, heightDp) * ICON_SIZE_FRACTION
                val builtinDef = BuiltinIcons.byId(iconId)
                val bitmap = if (builtinDef == null && iconId.startsWith(FILE_ICON_PREFIX)) {
                    resolveCustomIcon?.invoke(iconId)
                } else {
                    null
                }
                when {
                    builtinDef != null -> Icon(
                        painter = painterResource(builtinDef.res),
                        contentDescription = null,
                        tint = colors.second,
                        modifier = Modifier.size(iconSize),
                    )
                    bitmap != null -> Image(
                        painter = BitmapPainter(bitmap),
                        contentDescription = null,
                        modifier = Modifier
                            .size(iconSize)
                            .alpha(if (editing || enabled) 1f else 0.5f),
                    )
                    else -> labelText()
                }
            }
        }
    }
}

private fun buttonLabel(widget: ButtonWidget, customHotkeys: List<CustomHotkey>): String =
    when (widget.kind) {
        ButtonKind.PRESET -> WorkspacePresets.byId(widget.refId)?.label ?: "未知键"
        ButtonKind.CUSTOM -> customHotkeys.firstOrNull { it.id == widget.refId }?.label ?: "已失效"
        ButtonKind.TEXT -> "文本"
        ButtonKind.KNOB -> "旋钮"
        ButtonKind.WHEEL -> "滚轮"
        ButtonKind.JOYSTICK -> "摇杆"
        else -> "未知键"
    }

private fun widgetEnabled(widget: ButtonWidget, caps: Capabilities, customHotkeys: List<CustomHotkey>): Boolean =
    when (widget.kind) {
        ButtonKind.PRESET -> WorkspacePresets.byId(widget.refId)?.let {
            if (it.consumer) caps.consumer else caps.macros
        } ?: false
        ButtonKind.CUSTOM -> caps.customKeys && customHotkeys.any { it.id == widget.refId }
        ButtonKind.TEXT -> caps.textInject
        ButtonKind.KNOB -> knobEnabled(widget.knob, caps, customHotkeys)
        ButtonKind.WHEEL -> wheelEnabled(widget.wheel, caps, customHotkeys)
        ButtonKind.JOYSTICK -> joystickEnabled(widget.joystick)
        else -> false
    }

/**
 * 快捷键按钮点按发送：PRESET→HOTKEY(0x22) / CUSTOM→HOTKEY_KEYS(0x23)，发送成功后回调
 * [onTriggerSound]（0.15.0 触发音效：组件音效标识 null=静音；0.15.4 第二参=组件音量
 * null=跟随全局——app 层播放器静默兜底）与 [onTriggerVibration]（0.17.0 触发震动：
 * 组件模式标识 null=不震，第二参=组件强度 null=跟随全局，与音效独立互不影响）。
 * 灰显按钮（caps 门控/快捷键已删）combinedClickable enabled=false 不进本函数，天然不响。
 */
private fun sendClick(
    channel: InputChannel,
    widget: ButtonWidget,
    customHotkeys: List<CustomHotkey>,
    onTriggerSound: (String?, Float?) -> Unit,
    onTriggerVibration: (String?, Float?) -> Unit,
) {
    when (widget.kind) {
        ButtonKind.PRESET -> {
            channel.send(InputEvent.HotkeyTrigger(widget.refId.toInt()))
            onTriggerSound(widget.sound, widget.soundVolume)
            onTriggerVibration(widget.vibration, widget.vibrationIntensity)
        }
        ButtonKind.CUSTOM ->
            customHotkeys.firstOrNull { it.id == widget.refId }?.let {
                channel.send(InputEvent.HotkeyKeys(it.steps))
                onTriggerSound(widget.sound, widget.soundVolume)
                onTriggerVibration(widget.vibration, widget.vibrationIntensity)
            }
        else -> {}
    }
}

/** 旋钮可用=任一方向绑定可解析且 caps 允许（0.12.0）；单侧失效只影响该向，另一向照常触发。 */
private fun knobEnabled(knob: KnobConfig?, caps: Capabilities, customHotkeys: List<CustomHotkey>): Boolean {
    if (knob == null) return false
    return listOf(knob.cw, knob.ccw).any { bindingEnabled(it, caps, customHotkeys) }
}

/** 滚轮可用=任一方向绑定可解析且 caps 允许（0.13.0，语义同 [knobEnabled]）。 */
private fun wheelEnabled(wheel: WheelConfig?, caps: Capabilities, customHotkeys: List<CustomHotkey>): Boolean {
    if (wheel == null) return false
    return listOf(wheel.positive, wheel.negative).any { bindingEnabled(it, caps, customHotkeys) }
}

/** 方向绑定是否可触发（预置查 consumer/macros、自定义查 customKeys；语义同画布按钮）。 */
private fun bindingEnabled(binding: KnobBinding?, caps: Capabilities, customHotkeys: List<CustomHotkey>): Boolean =
    when (binding?.kind) {
        ButtonKind.PRESET -> WorkspacePresets.byId(binding.refId)?.let {
            if (it.consumer) caps.consumer else caps.macros
        } ?: false
        ButtonKind.CUSTOM -> caps.customKeys && customHotkeys.any { it.id == binding.refId }
        else -> false
    }

/**
 * 摇杆可用=任一方向/中心绑定有效单键（0.14.0）。KEY(0x20) 是协议 v1 核心能力
 * （自研 IME 直通模式同路径），PC 端恒支持——**无 caps 门控**，与旋钮/滚轮的
 * 预置/自定义键路径不同。
 */
private fun joystickEnabled(joystick: JoystickConfig?): Boolean {
    if (joystick == null) return false
    return listOf(joystick.up, joystick.down, joystick.left, joystick.right, joystick.center)
        .any { it != null && JoystickKeys.isValid(it) }
}

/**
 * 旋钮触发发送（0.12.0）：方向绑定解析为 HOTKEY/HOTKEY_KEYS 逐格发送（与按钮点按同路径，
 * 零协议变更）；[triggers] 带符号（正=顺时针、负=逆时针），单事件多格连发一次算清。
 * 绑定可解析且发送成功后回调 [onTriggerSound]（0.15.2：旋钮手势音效，**单事件一次**——
 * 多格连发只播一声防刷屏；绑定无效/零格静默不播）与 [onTriggerVibration]（0.17.0：旋钮
 * 手势震动，同单事件一次粒度，与音效独立）。
 */
private fun sendKnobTriggers(
    channel: InputChannel,
    widget: ButtonWidget,
    triggers: Int,
    customHotkeys: List<CustomHotkey>,
    onTriggerSound: (String?, Float?) -> Unit,
    onTriggerVibration: (String?, Float?) -> Unit,
) {
    if (triggers == 0) return
    val knob = widget.knob ?: return
    val binding = if (triggers > 0) knob.cw else knob.ccw
    val event = when (binding?.kind) {
        ButtonKind.PRESET -> WorkspacePresets.byId(binding.refId)?.let { InputEvent.HotkeyTrigger(it.id) }
        ButtonKind.CUSTOM -> customHotkeys.firstOrNull { it.id == binding.refId }?.let { InputEvent.HotkeyKeys(it.steps) }
        else -> null
    } ?: return
    repeat(abs(triggers)) { channel.send(event) }
    onTriggerSound(widget.sound, widget.soundVolume)
    onTriggerVibration(widget.vibration, widget.vibrationIntensity)
}

/**
 * 滚轮触发发送（0.13.0）：方向绑定解析为 HOTKEY/HOTKEY_KEYS 逐格发送（与按钮点按同路径，
 * 零协议变更）；[triggers] 带符号（正=正方向[纵向上/横左]、负=负方向[纵向下/横右]），
 * 单事件多格连发一次算清。发送成功后回调 [onTriggerSound]（0.15.2：滚轮手势音效，
 * 语义同旋钮——单事件一次）与 [onTriggerVibration]（0.17.0：滚轮手势震动，同粒度）。
 */
private fun sendWheelTriggers(
    channel: InputChannel,
    widget: ButtonWidget,
    triggers: Int,
    customHotkeys: List<CustomHotkey>,
    onTriggerSound: (String?, Float?) -> Unit,
    onTriggerVibration: (String?, Float?) -> Unit,
) {
    if (triggers == 0) return
    val wheel = widget.wheel ?: return
    val binding = if (triggers > 0) wheel.positive else wheel.negative
    val event = when (binding?.kind) {
        ButtonKind.PRESET -> WorkspacePresets.byId(binding.refId)?.let { InputEvent.HotkeyTrigger(it.id) }
        ButtonKind.CUSTOM -> customHotkeys.firstOrNull { it.id == binding.refId }?.let { InputEvent.HotkeyKeys(it.steps) }
        else -> null
    } ?: return
    repeat(abs(triggers)) { channel.send(event) }
    onTriggerSound(widget.sound, widget.soundVolume)
    onTriggerVibration(widget.vibration, widget.vibrationIntensity)
}

/**
 * 摇杆触发发送（0.14.0）：按住式语义——目标键集经 [JoystickHoldTracker] 跨组件计数差分，
 * 抬起先于按下逐键发 KEY(0x20) down/up（协议 v1 核心能力，与自研 IME 直通模式同路径，
 * 零协议变更）；目标集未变化时 tracker 返回空差分、零发送。
 */
private fun sendJoystickKeys(
    channel: InputChannel,
    tracker: JoystickHoldTracker,
    widgetId: Long,
    targetKeys: Set<Int>,
) {
    val (ups, downs) = tracker.update(widgetId, targetKeys)
    ups.forEach { channel.send(InputEvent.KeyPress(it, down = false, mods = 0)) }
    downs.forEach { channel.send(InputEvent.KeyPress(it, down = true, mods = 0)) }
}

// ---------- 编辑工具栏 ----------

@Composable
private fun EditToolbar(
    scheme: LayoutScheme,
    selectedId: Long?,
    onResizeW: (Float) -> Unit,
    onResizeH: (Float) -> Unit,
    onSelectShape: (String) -> Unit,
    onKnobSettings: (() -> Unit)?,
    onWheelSettings: (() -> Unit)?,
    onJoystickSettings: (() -> Unit)?,
    onSoundSettings: (() -> Unit)?,
    onIconSettings: (() -> Unit)?,
    onVibeSettings: (() -> Unit)?,
    onAddClick: () -> Unit,
    onDeleteClick: () -> Unit,
    onSave: () -> Unit,
    onCancel: () -> Unit,
    onSaveAs: () -> Unit,
) {
    val isButton = selectedId != null && selectedId != WorkspaceGeometry.TOUCHPAD_WIDGET_ID
    val selectedKind = selectedId?.takeIf { isButton }?.let { scheme.findButton(it)?.kind }
    // 旋钮/滚轮/摇杆组件：形状恒定（隐藏形状 chips），配置入口走各自的「设置」弹层
    val isKnob = selectedKind == ButtonKind.KNOB
    val isWheel = selectedKind == ButtonKind.WHEEL
    val isJoystick = selectedKind == ButtonKind.JOYSTICK
    val selectedW = when (selectedId) {
        null -> 0f
        WorkspaceGeometry.TOUCHPAD_WIDGET_ID -> scheme.touchpad.w
        else -> scheme.findButton(selectedId)?.w ?: 0f
    }
    val selectedH = when (selectedId) {
        null -> 0f
        WorkspaceGeometry.TOUCHPAD_WIDGET_ID -> scheme.touchpad.h
        else -> scheme.findButton(selectedId)?.h ?: 0f
    }
    // 宽/高独立范围（0.10.1：长宽单独配置）
    val wRange = if (isButton) {
        WorkspaceGeometry.BUTTON_MIN..WorkspaceGeometry.BUTTON_MAX
    } else {
        WorkspaceGeometry.TOUCHPAD_MIN_W..1f
    }
    val hRange = if (isButton) {
        WorkspaceGeometry.BUTTON_MIN..WorkspaceGeometry.BUTTON_MAX
    } else {
        WorkspaceGeometry.TOUCHPAD_MIN_H..1f
    }
    Surface(tonalElevation = 2.dp) {
        Column(modifier = Modifier.fillMaxWidth().padding(horizontal = 8.dp, vertical = 4.dp)) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                TextButton(onClick = onAddClick) { Text("＋ 添加按键") }
                if (isButton) TextButton(onClick = onDeleteClick) { Text("删除") }
                onKnobSettings?.let { settings -> TextButton(onClick = settings) { Text("旋钮设置") } }
                onWheelSettings?.let { settings -> TextButton(onClick = settings) { Text("滚轮设置") } }
                onJoystickSettings?.let { settings -> TextButton(onClick = settings) { Text("摇杆设置") } }
                onIconSettings?.let { settings -> TextButton(onClick = settings) { Text("图标") } }
                onSoundSettings?.let { settings -> TextButton(onClick = settings) { Text("音效") } }
                onVibeSettings?.let { settings -> TextButton(onClick = settings) { Text("震动") } }
                Spacer(modifier = Modifier.weight(1f))
                TextButton(onClick = onSaveAs) { Text("另存为") }
                TextButton(onClick = onCancel) { Text("取消") }
                Button(onClick = onSave) { Text("保存") }
            }
            if (selectedId != null) {
                Row(
                    modifier = Modifier.fillMaxWidth(),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(8.dp),
                ) {
                    if (isButton && !isKnob && !isWheel && !isJoystick) {
                        Text("形状", style = MaterialTheme.typography.labelMedium)
                        FilterChip(
                            selected = scheme.findButton(selectedId)?.shape == ButtonShape.PILL,
                            onClick = { onSelectShape(ButtonShape.PILL) },
                            label = { Text("胶囊") },
                        )
                        FilterChip(
                            selected = scheme.findButton(selectedId)?.shape == ButtonShape.RECT,
                            onClick = { onSelectShape(ButtonShape.RECT) },
                            label = { Text("方角") },
                        )
                        Spacer(modifier = Modifier.width(8.dp))
                    }
                    Text("宽", style = MaterialTheme.typography.labelMedium)
                    Slider(
                        value = selectedW.coerceIn(wRange.start, wRange.endInclusive),
                        onValueChange = onResizeW,
                        valueRange = wRange.start..wRange.endInclusive,
                        modifier = Modifier.weight(1f),
                    )
                    Text("高", style = MaterialTheme.typography.labelMedium)
                    Slider(
                        value = selectedH.coerceIn(hRange.start, hRange.endInclusive),
                        onValueChange = onResizeH,
                        valueRange = hRange.start..hRange.endInclusive,
                        modifier = Modifier.weight(1f),
                    )
                }
            }
        }
    }
}

// ---------- 添加按键 picker ----------

@Composable
private fun AddButtonPicker(
    scheme: LayoutScheme,
    caps: Capabilities,
    customHotkeys: List<CustomHotkey>,
    onAdd: (ButtonWidget) -> Unit,
    onAddKnob: () -> Unit,
    onAddWheel: () -> Unit,
    onAddJoystick: () -> Unit,
    onCreateCustom: () -> Unit,
    onDismiss: () -> Unit,
) {
    val placedRefs = remember(scheme) {
        scheme.buttons.map { it.kind to it.refId }.toSet()
    }
    Dialog(onDismissRequest = onDismiss) {
        Surface(shape = RoundedCornerShape(16.dp), color = MaterialTheme.colorScheme.surface) {
            Column(
                modifier = Modifier
                    .fillMaxWidth()
                    .heightIn(max = 420.dp)
                    .verticalScroll(rememberScrollState())
                    .padding(16.dp),
                verticalArrangement = Arrangement.spacedBy(4.dp),
            ) {
                Text("添加按键", style = MaterialTheme.typography.titleMedium)
                KeyPickList(
                    caps = caps,
                    customHotkeys = customHotkeys,
                    placedRefs = placedRefs,
                    onPick = { kind, refId ->
                        onAdd(
                            ButtonWidget(
                                id = WorkspaceGeometry.newWidgetId(scheme.buttons),
                                kind = kind,
                                refId = refId,
                                shape = ButtonShape.PILL,
                                x = defaultX(scheme.buttons.size),
                                y = defaultY(scheme.buttons.size),
                                w = WorkspaceGeometry.DEFAULT_BUTTON_RECT.w,
                                h = WorkspaceGeometry.DEFAULT_BUTTON_RECT.h,
                            )
                        )
                    },
                    onCreateCustom = onCreateCustom,
                )

                Text("文本输入（TEXT 直注）", style = MaterialTheme.typography.titleSmall, modifier = Modifier.padding(top = 8.dp))
                val textPlaced = (ButtonKind.TEXT to WorkspaceGeometry.TEXT_WIDGET_REF_ID) in placedRefs
                PickerRow(
                    label = "文本输入" + if (caps.textInject) "" else "（PC 不支持）",
                    trailing = if (textPlaced) "已放置" else null,
                    enabled = !textPlaced && caps.textInject,
                    modifier = Modifier.testTag(PICKER_TEXT_ROW_TAG),
                    onClick = {
                        onAdd(
                            ButtonWidget(
                                id = WorkspaceGeometry.newWidgetId(scheme.buttons),
                                kind = ButtonKind.TEXT,
                                refId = WorkspaceGeometry.TEXT_WIDGET_REF_ID,
                                shape = ButtonShape.PILL,
                                x = defaultX(scheme.buttons.size),
                                y = defaultY(scheme.buttons.size),
                                w = WorkspaceGeometry.DEFAULT_BUTTON_RECT.w,
                                h = WorkspaceGeometry.DEFAULT_BUTTON_RECT.h,
                            )
                        )
                    },
                )

                Text("旋钮（旋转触发，可设灵敏度）", style = MaterialTheme.typography.titleSmall, modifier = Modifier.padding(top = 8.dp))
                PickerRow(
                    label = "旋钮",
                    trailing = null,
                    enabled = true,
                    modifier = Modifier.testTag(PICKER_KNOB_ROW_TAG),
                    onClick = onAddKnob,
                )

                Text("滚轮（拖动触发，可设灵敏度与横竖向）", style = MaterialTheme.typography.titleSmall, modifier = Modifier.padding(top = 8.dp))
                PickerRow(
                    label = "滚轮",
                    trailing = null,
                    enabled = true,
                    modifier = Modifier.testTag(PICKER_WHEEL_ROW_TAG),
                    onClick = onAddWheel,
                )

                Text("摇杆（按方向按住触发，类似 WASD）", style = MaterialTheme.typography.titleSmall, modifier = Modifier.padding(top = 8.dp))
                PickerRow(
                    label = "摇杆",
                    trailing = null,
                    enabled = true,
                    modifier = Modifier.testTag(PICKER_JOYSTICK_ROW_TAG),
                    onClick = onAddJoystick,
                )
            }
        }
    }
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
private fun PickerRow(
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

/** 新增按钮默认落位：按已有数量错开，避免堆叠（normalizeScheme 会钳制）。 */
private fun defaultX(count: Int): Float = 0.45f + (count % 4) * 0.11f
private fun defaultY(count: Int): Float = 0.08f + (count % 3) * 0.22f

// ---------- 选键列表（0.12.0 从添加按键 picker 抽出共用） ----------

/**
 * 预置+自定义两分组的选键列表（不含文本行）：caps 门控灰显、「PC 不支持」文案、
 * [placedRefs] 已放置去重（旋钮方向绑定弹层传空集）。点击经 [onPick] 回传 (kind, refId)。
 */
@Composable
internal fun KeyPickList(
    caps: Capabilities,
    customHotkeys: List<CustomHotkey>,
    onPick: (kind: String, refId: Long) -> Unit,
    placedRefs: Set<Pair<String, Long>> = emptySet(),
    onCreateCustom: (() -> Unit)? = null,
) {
    Text("预置（HOTKEY → PC 映射表）", style = MaterialTheme.typography.titleSmall)
    WorkspacePresets.ALL.forEach { preset ->
        val placed = (ButtonKind.PRESET to preset.id.toLong()) in placedRefs
        val capOk = if (preset.consumer) caps.consumer else caps.macros
        PickerRow(
            label = preset.label + if (capOk) "" else "（PC 不支持）",
            trailing = if (placed) "已放置" else null,
            enabled = !placed && capOk,
            onClick = { onPick(ButtonKind.PRESET, preset.id.toLong()) },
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
            val placed = (ButtonKind.CUSTOM to custom.id) in placedRefs
            PickerRow(
                label = custom.label,
                trailing = if (placed) "已放置" else null,
                enabled = !placed,
                onClick = { onPick(ButtonKind.CUSTOM, custom.id) },
            )
        }
        onCreateCustom?.let { create -> TextButton(onClick = create) { Text("＋ 新建自定义按键") } }
    }
}

// ---------- 另存为 ----------

@Composable
private fun SaveAsDialog(onConfirm: (String) -> Unit, onDismiss: () -> Unit) {
    var name by remember { mutableStateOf("") }
    var limitHit by remember { mutableStateOf(false) }
    Dialog(onDismissRequest = onDismiss) {
        Surface(shape = RoundedCornerShape(16.dp), color = MaterialTheme.colorScheme.surface) {
            Column(modifier = Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Text("另存为新方案", style = MaterialTheme.typography.titleMedium)
                OutlinedTextField(
                    value = name,
                    onValueChange = { name = it.take(WorkspaceGeometry.MAX_NAME_LENGTH) },
                    label = { Text("方案名") },
                    singleLine = true,
                )
                if (limitHit) {
                    Text(
                        "方案数已达上限（${WorkspaceGeometry.MAX_SCHEMES}）",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.error,
                    )
                }
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp), modifier = Modifier.align(Alignment.End)) {
                    TextButton(onClick = onDismiss) { Text("取消") }
                    Button(
                        onClick = {
                            if (name.isNotBlank()) onConfirm(name.trim())
                        },
                        enabled = name.isNotBlank(),
                    ) { Text("保存") }
                }
            }
        }
    }
}

// ---------- 文本输入弹层（0.11.0；0.11.1 实时同步） ----------

/** KEY 退格的 HID 用法码（与 SimpleTouchIme 触摸条 ⌫ 同值）。 */
private const val HID_BACKSPACE_USAGE = 0x2A

/**
 * 文本输入底部弹层（运行态点按文本组件唤出）：输入**实时同步**到 PC 焦点窗口——
 * IME 候选上屏即逐段 TEXT 直注、回删逐码点 KEY 退格（差分见 [TextSyncDiff]），
 * 手机输入框与 PC 端保持镜像，无发送按钮（一次性直注由「文本」页承担）。
 * 底部锚定 + imePadding：规避横屏 IME 弹起把居中对话框顶出上半屏（任务继承.md 经验 #35）。
 */
@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun TextInputSheet(
    onInput: (inserted: String, deletedCount: Int) -> Unit,
    onDismiss: () -> Unit,
) {
    var value by remember { mutableStateOf(TextFieldValue("")) }
    // 本轮弹层内已同步到 PC 的提交文本（弹层关闭即重置，重开从空镜像开始）
    var synced by remember { mutableStateOf("") }
    ModalBottomSheet(onDismissRequest = onDismiss) {
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .imePadding()
                .padding(16.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp),
        ) {
            Text("实时输入到 PC 焦点窗口", style = MaterialTheme.typography.titleMedium)
            OutlinedTextField(
                value = value,
                onValueChange = { v ->
                    // 提交文本=剔除 IME 组词区：组词中的拼音不上屏 PC，候选上屏才参与同步
                    val committed = v.composition?.takeIf { it.length > 0 }
                        ?.let { v.text.removeRange(it.start, it.end) }
                        ?: v.text
                    val (deleted, inserted) = TextSyncDiff.diff(synced, committed)
                    if (deleted > 0 || inserted.isNotEmpty()) {
                        synced = committed
                        onInput(inserted, deleted)
                    }
                    value = v
                },
                modifier = Modifier
                    .fillMaxWidth()
                    .height(120.dp)
                    .testTag(TEXT_INPUT_FIELD_TAG),
                placeholder = { Text("在此打字，逐字同步到 PC（含中文）…") },
            )
            Text(
                "输入/回删实时镜像到 PC；组词中的拼音不同步",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
            )
            Row(
                horizontalArrangement = Arrangement.spacedBy(8.dp),
                modifier = Modifier.align(Alignment.End),
            ) {
                TextButton(onClick = onDismiss) { Text("关闭") }
            }
            Spacer(modifier = Modifier.size(8.dp))
        }
    }
}

/** 画布 testTag（androidTest 定位）。 */
const val WORKSPACE_CANVAS_TAG = "workspace_canvas"

/** 文本输入弹层 testTag（androidTest 定位）。 */
const val TEXT_INPUT_FIELD_TAG = "workspace_text_input_field"

/** 添加按键 picker 的文本输入行 testTag（androidTest 定位）。 */
const val PICKER_TEXT_ROW_TAG = "workspace_picker_text_row"

/** 添加按键 picker 的旋钮行 testTag（androidTest 定位）。 */
const val PICKER_KNOB_ROW_TAG = "workspace_picker_knob_row"

/** 添加按键 picker 的滚轮行 testTag（androidTest 定位）。 */
const val PICKER_WHEEL_ROW_TAG = "workspace_picker_wheel_row"

/** 添加按键 picker 的摇杆行 testTag（androidTest 定位）。 */
const val PICKER_JOYSTICK_ROW_TAG = "workspace_picker_joystick_row"

/** 滚轮新建默认尺寸（画布比例）：纵向长条，横向由宽/高滑杆自行调整。 */
private const val WHEEL_DEFAULT_W = 0.10f
private const val WHEEL_DEFAULT_H = 0.30f

/** 摇杆新建默认尺寸（画布比例）：近似方形圆盘，宽/高滑杆自行调整。 */
private const val JOYSTICK_DEFAULT_W = 0.12f
private const val JOYSTICK_DEFAULT_H = 0.20f

package com.simpletouch.feature.workspace

import android.app.Activity
import android.net.Uri
import android.view.WindowManager
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.background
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
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.derivedStateOf
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import com.simpletouch.designsystem.LocalCanvasColors
import com.simpletouch.designsystem.MiCanvasTheme
import com.simpletouch.protocol.Capabilities
import com.simpletouch.protocol.CustomHotkey
import com.simpletouch.protocol.InputChannel
import com.simpletouch.protocol.InputEvent
import kotlinx.coroutines.launch
import kotlin.math.abs
import kotlin.math.ceil
import kotlin.math.floor
import kotlin.math.roundToInt

/** 文件夹浏览弹层请求（0.36.0）：起点 root + 该组件的文件点按动作语义。 */
private data class FolderSheetRequest(val rootId: String, val tapAction: String)

/**
 * 自定义工作台画布（0.10.0；0.18.0 瘦身为编排层；0.27.0 多页化）：触摸板与快捷键组件
 * 都是画布组件，按方案几何（比例坐标）摆放；方案含 1..N 页（[CanvasPage]），运行态/
 * 编辑态像安卓桌面一样横向翻页（页点直达 + 空白区横滑跟手）。渲染（WorkspaceButton/三手势
 * Widget）、编辑工具栏、picker、弹层挂载（WidgetSheetHost）、文本输入（TextInputSheet）
 * 各自独立文件——本文件只管状态编排与触发接线。
 *
 * - 多页（0.27.0）：编辑/组件操作恒作用当前页（[CanvasPagerState.pageIndex]，方案切换
 *   重置第 1 页）；翻页手势只接管画布空白区（命中测试排除当前页触摸板/可见组件矩形，
 *   触摸板与组件手势零冲突——与经验 #33 同一消费链语义）；页点指示器运行态仅多页显示
 *   （存量单页用户零变化）；组件 id 全方案唯一，编辑寻址/摇杆按住计数跨页不歧义
 * - 运行态：触摸板槽位（app 注入 [com.simpletouch.feature.touchpad.TouchpadGestureArea]）
 *   承载手势语义；点按组件经 [TriggerSender.sendBinding] 发 HOTKEY/HOTKEY_KEYS，文本组件
 *   （trigger=null 的 Action）点按唤出 [TextInputSheet] 实时同步输入，剪贴板组件
 *   （0.35.0）点按/长按按配置打开 [ClipboardHistorySheet] 或直接粘贴最新一条，z 序=组件列表顺序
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
    // 装配端口（0.18.0）：workspace 定义、app 实现（见 [WorkspacePorts]）——草稿编辑/
    // 自定义键/音效/图标/震动/任务栏/剪贴板七域收拢，替代旧 18 个散装 lambda（30 参→13 参）
    editor: SchemeEditorPort,
    customKeys: CustomKeyPort,
    sound: SoundPort,
    icon: IconPort,
    vibe: VibePort,
    taskbar: TaskbarPort,
    clipboard: ClipboardPort,
    folder: FolderPort,
    // 触发反馈（0.18.0 统一）：触发发送成功后回调组件反馈（音效+震动两通道一并；
    // 总开关判断由 app 装配点在此回调内完成）
    onTriggerFeedback: (TriggerFeedback) -> Unit = { _ -> },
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

    // ---- 多页状态（0.27.0）：编辑态恒作用当前页；切换方案重置第 1 页 ----
    val pagerState = remember(scheme.id) { CanvasPagerState(0) }
    val pageCount = scheme.pages.size
    // 页数变化（加/删页）钳制当前页下标（删当前页→钳到新末页）
    LaunchedEffect(pageCount) {
        if (pagerState.pageIndex > pageCount - 1) pagerState.resetTo(pageCount - 1)
    }
    val settledIndex = pagerState.pageIndex.coerceIn(0, pageCount - 1)

    // 编辑态选中组件（TOUCHPAD_WIDGET_ID=触摸板，其余=组件 id）；切页/切模式清空
    var selectedId by remember { mutableStateOf<Long?>(null) }
    LaunchedEffect(editing) {
        selectedId = null
    }
    LaunchedEffect(settledIndex) { selectedId = null }

    var showAddPicker by remember { mutableStateOf(false) }
    var showSaveAs by remember { mutableStateOf(false) }
    var showTextInput by remember { mutableStateOf(false) }
    // 剪贴板历史弹层（0.35.0）：组件点按/长按打开，仅运行态可达
    var showClipboardSheet by remember { mutableStateOf(false) }
    LaunchedEffect(editing) { if (editing) showClipboardSheet = false }
    // 文件夹浏览弹层（0.36.0）：dock/card 组件点按打开；携带该组件的点按动作语义
    var folderSheet by remember { mutableStateOf<FolderSheetRequest?>(null) }
    LaunchedEffect(editing) { if (editing) folderSheet = null }
    // 编辑态组件弹层（0.18.0 统一状态，替代旧六个独立弹层变量）
    var sheet by remember { mutableStateOf<WidgetSheet?>(null) }
    // 待删页下标（0.27.0：编辑态长按页点 → 二次确认）
    var pendingDeletePage by remember { mutableStateOf<Int?>(null) }

    // 摇杆按住键跨组件计数（0.14.0）：Screen 级共享，防多摇杆绑同一键时 down/up 竞态
    val joystickHoldTracker = remember { JoystickHoldTracker() }
    val scope = rememberCoroutineScope()

    // 草稿变换入口：以最新草稿为基准应用页内变换（pointerInput 陈旧闭包只捕获
    // rememberUpdatedState 的 State 实例，读到的恒为最新值——经验 #51）
    val onDraft: ((LayoutScheme) -> LayoutScheme) -> Unit = { transform ->
        editor.onDraftChange(transform(latestScheme))
    }

    // 0.32.0 P5.5 画布局部色板 provider（不改 MaterialTheme，弹层/其他页面保持 MIUI 主题）；
    // 0.34.0 起 MiCanvasTheme 随应用外观提供深/浅两套画布色板
    MiCanvasTheme {
        val canvas = LocalCanvasColors.current
        Column(
            modifier = Modifier
                .fillMaxSize()
                .background(canvas.bg),
        ) {
        BoxWithConstraints(
            modifier = Modifier
                .fillMaxSize()
                .weight(1f)
                .testTag(WORKSPACE_CANVAS_TAG)
                .then(
                    if (editing) {
                        Modifier.drawBehind {
                            // 编辑网格：深色=白 5% / 浅色=黑 5%（色板 grid）
                            val line = canvas.grid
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

            // 页容器：背景横滑翻页手势（运行态+编辑态同开；空白区命中测试排除触摸板/组件）
            Box(
                modifier = Modifier
                    .fillMaxSize()
                    .canvasPageDragGesture(
                        state = pagerState,
                        pageCount = pageCount,
                        canvasW = canvasW,
                        canvasH = canvasH,
                        excludedRects = {
                            val s = latestScheme
                            val idx = settledIndex.coerceIn(0, s.pages.size - 1)
                            val page = s.pages[idx]
                            WorkspaceGeometry.filterOrphans(page.widgets, latestCustomHotkeys)
                                .map { it.rect } + page.touchpad
                        },
                    ),
            ) {
                // 相邻页渲染（floor/ceil）：position 仅在 graphicsLayer 内逐帧读取
                // （重组只在页对变化时发生，拖动帧零重组）
                val pagePair by remember(pageCount) {
                    derivedStateOf {
                        val pos = pagerState.position
                        val lo = floor(pos).toInt().coerceIn(0, pageCount - 1)
                        val hi = ceil(pos).toInt().coerceIn(0, pageCount - 1)
                        lo to hi
                    }
                }
                for (i in pagePair.first..pagePair.second) {
                    key(i) {
                        Box(
                            modifier = Modifier
                                .fillMaxSize()
                                .graphicsLayer { translationX = (i - pagerState.position) * canvasW },
                        ) {
                            CanvasPageContent(
                                page = scheme.pages[i],
                                pageIndex = i,
                                canvasW = canvasW,
                                canvasH = canvasH,
                                editing = editing,
                                selectedId = selectedId,
                                caps = caps,
                                customHotkeys = latestCustomHotkeys,
                                channel = channel,
                                holdTracker = joystickHoldTracker,
                                icon = icon,
                                taskbar = taskbar,
                                clipboard = clipboard,
                                folder = folder,
                                onOpenClipboard = { showClipboardSheet = true },
                                onOpenFolderSheet = { rootId, tapAction ->
                                    folderSheet = FolderSheetRequest(rootId, tapAction)
                                },
                                onTriggerFeedback = onTriggerFeedback,
                                onEditText = { showTextInput = true },
                                onEditCustom = customKeys::edit,
                                touchpad = touchpad,
                                onSelect = { selectedId = it },
                                onDraft = onDraft,
                            )
                        }
                    }
                }

                // 页点指示器（运行态仅多页显示=存量单页零变化；编辑态恒显+「＋」加页）
                PageIndicator(
                    pageCount = pageCount,
                    currentPage = settledIndex,
                    editing = editing,
                    onSelectPage = { target -> scope.launch { pagerState.animateToPage(target) } },
                    onAddPage = {
                        onDraft { it.withPageAdded(settledIndex) }
                        scope.launch { pagerState.animateToPage(settledIndex + 1) }
                    },
                    onRequestDeletePage = { pendingDeletePage = it },
                    modifier = Modifier
                        .align(Alignment.BottomEnd)
                        .padding(end = 16.dp, bottom = 14.dp),
                )
            }
        }

        if (editing) {
            EditToolbar(
                selectedId = selectedId,
                onAddClick = { showAddPicker = true },
                onDeleteClick = {
                    selectedId?.takeIf { it != WorkspaceGeometry.TOUCHPAD_WIDGET_ID }?.let {
                        editor.onDraftChange(latestScheme.withoutWidget(settledIndex, it))
                        selectedId = null
                    }
                },
                // 属性单入口（0.19.0）：统一属性面板，绑定/形状/图标/音效/震动/灵敏度按类型分组
                onPropertiesClick = {
                    selectedId?.takeIf { latestScheme.findWidget(it) != null }?.let { sheet = WidgetSheet.Property(it) }
                },
                onSave = editor::save,
                onCancel = editor::cancel,
                onSaveAs = { showSaveAs = true },
            )
        }
    }

    if (showAddPicker) {
        // 统一创建流（0.19.0 先放置后配置）：点选即以默认配置落位（智能空位）+ 自动选中；
        // 手势组件（旋钮/滚轮/摇杆）随即自动打开属性面板（预填默认值），点按/文本落位即用
        val addCreated: (CanvasWidget) -> Unit = { widget ->
            editor.onDraftChange(latestScheme.withAddedWidget(settledIndex, widget))
            selectedId = widget.id
            showAddPicker = false
            if (widget !is Action) sheet = WidgetSheet.Property(widget.id)
        }
        AddWidgetPicker(
            scheme = scheme,
            pageIndex = settledIndex,
            caps = caps,
            customHotkeys = customHotkeys,
            onAdd = addCreated,
            onAddKnob = { addCreated(WidgetFactory.knob(latestScheme, settledIndex)) },
            onAddWheel = { addCreated(WidgetFactory.wheel(latestScheme, settledIndex)) },
            onAddJoystick = { addCreated(WidgetFactory.joystick(latestScheme, settledIndex)) },
            onAddTaskbar = { addCreated(WidgetFactory.taskbar(latestScheme, settledIndex)) },
            onAddClipboard = { addCreated(WidgetFactory.clipboard(latestScheme, settledIndex)) },
            onAddFolder = { addCreated(WidgetFactory.folder(latestScheme, settledIndex)) },
            onCreateCustom = {
                showAddPicker = false
                customKeys.create()
            },
            onDismiss = { showAddPicker = false },
        )
    }

    if (showSaveAs) {
        SaveAsDialog(
            onConfirm = { name ->
                if (editor.saveAsNew(name)) showSaveAs = false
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

    pendingDeletePage?.let { target ->
        AlertDialog(
            onDismissRequest = { pendingDeletePage = null },
            shape = MaterialTheme.shapes.large,
            title = { Text("删除页面") },
            text = { Text("删除第 ${target + 1} 页？该页上的组件将一并删除。") },
            confirmButton = {
                TextButton(onClick = {
                    onDraft { it.withPageRemoved(target) }
                    pendingDeletePage = null
                    selectedId = null
                }) { Text("删除") }
            },
            dismissButton = {
                TextButton(onClick = { pendingDeletePage = null }) { Text("取消") }
            },
            modifier = Modifier.testTag(WORKSPACE_PAGE_DELETE_CONFIRM_TAG),
        )
    }

    WidgetSheetHost(
        sheet = sheet,
        caps = caps,
        customHotkeys = customHotkeys,
        sound = sound,
        icon = icon,
        vibe = vibe,
        folderRoots = folder.roots,
        scheme = latestScheme,
        pageIndex = settledIndex,
        onDraftChange = editor::onDraftChange,
        onDismiss = { sheet = null },
    )

    // 剪贴板历史弹层（0.35.0）：运行态组件点按/长按打开；点按条目=粘贴并关闭，
    // 进度/ACK/结果全由 ClipboardController 既有链路承担（结果 Toast 由 app 装配）
    if (showClipboardSheet) {
        ClipboardHistorySheet(
            entries = clipboard.items,
            pasting = clipboard.pasting,
            pasteEnabled = caps.clipboardPaste,
            thumbnail = clipboard::thumbnail,
            onPaste = { id ->
                clipboard.paste(id)
                showClipboardSheet = false
            },
            onCancelPaste = clipboard::cancelPaste,
            onCopyText = clipboard::copyTextToPhone,
            onSaveImage = clipboard::saveImageToGallery,
            onDelete = clipboard::delete,
            onDismiss = { showClipboardSheet = false },
        )
    }

    // 文件夹浏览弹层（0.36.0）：dock/card 点按打开；内嵌列表模式不走此弹层
    folderSheet?.let { request ->
        FolderBrowserSheet(
            roots = folder.roots,
            initialRootId = request.rootId,
            tapAction = request.tapAction,
            port = folder,
            onDismiss = { folderSheet = null },
        )
    }
    }
}

/**
 * 单页画布内容（0.27.0 自 WorkspaceScreen 内联块抽取）：触摸板槽位 + 手势提示/编辑
 * 覆盖层 + 组件循环 + 缩放手柄，全部以 [page] 为几何源。[pageIndex] 绑定该页下标
 * （组件 id 全方案唯一、组件不跨页迁移，pointerInput 陈旧闭包持有的 pageIndex 恒正确）。
 * 草稿变换统一走 [onDraft]（以最新草稿为基准，见 WorkspaceScreen 内注释）。
 */
@Composable
private fun CanvasPageContent(
    page: CanvasPage,
    pageIndex: Int,
    canvasW: Float,
    canvasH: Float,
    editing: Boolean,
    selectedId: Long?,
    caps: Capabilities,
    customHotkeys: List<CustomHotkey>,
    channel: InputChannel,
    holdTracker: JoystickHoldTracker,
    icon: IconPort,
    taskbar: TaskbarPort,
    clipboard: ClipboardPort,
    folder: FolderPort,
    onOpenClipboard: () -> Unit,
    onOpenFolderSheet: (String, String) -> Unit,
    onTriggerFeedback: (TriggerFeedback) -> Unit,
    onEditText: () -> Unit,
    onEditCustom: (CustomHotkey) -> Unit,
    touchpad: @Composable (Modifier) -> Unit,
    onSelect: (Long) -> Unit,
    onDraft: ((LayoutScheme) -> LayoutScheme) -> Unit,
) {
    val canvas = LocalCanvasColors.current
    val tp = page.touchpad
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
            onSelect = { onSelect(WorkspaceGeometry.TOUCHPAD_WIDGET_ID) },
            onDrag = { amount ->
                onDraft {
                    it.moveWidget(
                        pageIndex,
                        WorkspaceGeometry.TOUCHPAD_WIDGET_ID,
                        amount.x / canvasW,
                        amount.y / canvasH,
                    )
                }
            },
        )
    } else {
        // 手势提示覆盖（无 pointerInput，不拦截触摸；0.34.0 起提示色随画布色板：
        // 深色画布=白 45%，浅色画布=黑 45%）；页点已移至画布右下角
        //（0.32.0 P5.6 对齐参考稿），提示文字不再需要上抬避让
        Box(modifier = tpOffset.then(tpSize), contentAlignment = Alignment.BottomCenter) {
            Text(
                "单指滑动=移动 · 点按=左键 · 长按=拖拽 · 双指点按=右键 · 双指滑动=滚轮 · 三指点按=中键",
                style = MaterialTheme.typography.labelSmall,
                color = canvas.textDim,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis,
                modifier = Modifier.padding(bottom = 6.dp),
            )
        }
    }

    // 孤儿组件渲染过滤（custom 引用无定义）——按页
    val visibleWidgets = remember(page.widgets, customHotkeys) {
        WorkspaceGeometry.filterOrphans(page.widgets, customHotkeys)
    }
    visibleWidgets.forEach { w ->
        CanvasWidgetNode(
            widget = w,
            canvasW = canvasW,
            canvasH = canvasH,
            editing = editing,
            selectedId = selectedId,
            caps = caps,
            customHotkeys = customHotkeys,
            resolveCustomIcon = icon::resolve,
            onSelect = { onSelect(w.id) },
            onDrag = { amount ->
                onDraft { it.moveWidget(pageIndex, w.id, amount.x / canvasW, amount.y / canvasH) }
            },
            channel = channel,
            holdTracker = holdTracker,
            onTriggerFeedback = onTriggerFeedback,
            onEditText = onEditText,
            onEditCustom = onEditCustom,
            taskbar = taskbar,
            clipboard = clipboard,
            folder = folder,
            onOpenClipboard = onOpenClipboard,
            onOpenFolderSheet = onOpenFolderSheet,
        )
    }

    // 选中对象缩放手柄（0.19.0 直接操纵尺寸；组件之上，触摸板与画布组件统一）
    if (editing) {
        val selId = selectedId
        val selRect = when (selId) {
            null -> null
            WorkspaceGeometry.TOUCHPAD_WIDGET_ID -> page.touchpad
            else -> page.findWidget(selId)?.rect
        }
        if (selId != null && selRect != null) {
            ResizeHandleOverlay(
                rect = selRect,
                canvasW = canvasW,
                canvasH = canvasH,
                onResize = { dxF, dyF ->
                    val current = if (selId == WorkspaceGeometry.TOUCHPAD_WIDGET_ID) {
                        page.touchpad
                    } else {
                        page.findWidget(selId)?.rect
                    }
                    if (current != null) {
                        onDraft {
                            it.resizeWidget(
                                pageIndex,
                                selId,
                                newW = current.w + dxF,
                                newH = current.h + dyF,
                            )
                        }
                    }
                },
            )
        }
    }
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
    val canvas = LocalCanvasColors.current
    val shape = RoundedCornerShape(16.dp)
    Box(
        modifier = tpOffset
            .then(tpSize)
            .border(
                width = 2.dp,
                color = if (selected) canvas.accent else canvas.lineStrong,
                shape = shape,
            )
            // 选中态：与组件同一虚线外框语言（触摸板无 clip，外框完整可见）
            .then(
                if (selected) {
                    Modifier.canvasSelectionFrame(shape = shape, inset = 3.dp)
                } else {
                    Modifier
                }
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
    taskbar: TaskbarPort,
    clipboard: ClipboardPort,
    folder: FolderPort,
    onOpenClipboard: () -> Unit,
    onOpenFolderSheet: (String, String) -> Unit,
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
            onHeldKeys = { bindings ->
                TriggerSender.sendHeld(channel, holdTracker, widget.id, bindings, caps)
            },
            onGamepadAxis = { x, y ->
                TriggerSender.sendGamepadAxis(channel, x, y, caps)
            },
        )
        is Taskbar -> TaskbarWidget(
            widget = widget,
            canvasW = canvasW,
            canvasH = canvasH,
            editing = editing,
            selected = selected,
            enabled = enabled,
            items = taskbar.items,
            supported = taskbar.supported,
            resolveIcon = taskbar::resolveIcon,
            onSelect = onSelect,
            onDrag = onDrag,
            onAction = taskbar::sendAction,
        )
        // 剪贴板（0.35.0）：点按/长按按配置执行「打开历史 / 直接粘贴最新」；无历史时一律开弹层
        is Clipboard -> ClipboardWidget(
            widget = widget,
            canvasW = canvasW,
            canvasH = canvasH,
            editing = editing,
            selected = selected,
            enabled = enabled,
            items = clipboard.items,
            pasting = clipboard.pasting != null,
            onSelect = onSelect,
            onDrag = onDrag,
            onClick = {
                if (widget.config.tapAction == ClipboardConfig.TAP_PASTE_LATEST &&
                    clipboard.items.isNotEmpty()
                ) {
                    clipboard.paste(clipboard.items.first().id)
                } else {
                    onOpenClipboard()
                }
            },
            onLongClick = {
                if (widget.config.tapAction == ClipboardConfig.TAP_OPEN_SHEET &&
                    clipboard.items.isNotEmpty()
                ) {
                    clipboard.paste(clipboard.items.first().id)
                } else {
                    onOpenClipboard()
                }
            },
        )
        // 文件夹（0.36.0）：四种呈现方式；dock/card 点按打开浏览弹层（携带点按动作语义）
        is Folder -> FolderWidget(
            widget = widget,
            canvasW = canvasW,
            canvasH = canvasH,
            editing = editing,
            selected = selected,
            enabled = enabled,
            supported = folder.supported,
            roots = folder.roots,
            port = folder,
            onSelect = onSelect,
            onDrag = onDrag,
            onOpenSheet = { rootId -> onOpenFolderSheet(rootId, widget.config.tapAction) },
        )
    }
}

/** 画布 testTag（androidTest 定位）。 */
const val WORKSPACE_CANVAS_TAG = "workspace_canvas"

/** 删页二次确认弹层 testTag（androidTest 定位）。 */
const val WORKSPACE_PAGE_DELETE_CONFIRM_TAG = "workspace_page_delete_confirm"

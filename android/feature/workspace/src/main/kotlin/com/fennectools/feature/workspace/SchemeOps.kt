package com.fennectools.feature.workspace

/**
 * 方案组件操作（0.10.0；0.18.0 适配 sealed 组件模型；0.27.0 多页化）：
 * 编辑态画布对方案做的不可变变换，全部经 [WorkspaceGeometry] 钳制；纯 Kotlin，JVM 可测。
 *
 * 分层（0.27.0）：
 * - 组件操作本体下沉为 [CanvasPage] 扩展（触摸板+组件恰好都是页级二元结构，机械搬家）
 * - [LayoutScheme] 层同名包装首参 [pageIndex]（编辑态恒作用当前页）；触摸板在编辑器
 *   选择态的哨兵 id=[WorkspaceGeometry.TOUCHPAD_WIDGET_ID]
 * - 页级操作：withPageAdded/withPageRemoved（页数守卫在 [WorkspaceGeometry.MAX_PAGES]）
 * - 类型相关变换（withKnobConfig 等）以 `is 子类` 守卫——新组件类型接入时按需扩展，
 *   不再有与 kind 常量联动的镜像分支
 */

// ---------- 页级组件操作（操作本体：触摸板 + 组件列表） ----------

/** 平移组件（触摸板或画布组件）：位移为画布比例增量，钳制收回画布内；触摸板已移除时原样返回。 */
fun CanvasPage.moveWidget(id: Long, dxFrac: Float, dyFrac: Float): CanvasPage {
    if (id == WorkspaceGeometry.TOUCHPAD_WIDGET_ID) {
        val t = touchpad ?: return this
        return copy(
            touchpad = WorkspaceGeometry.clampTouchpad(
                t.copy(x = t.x + dxFrac, y = t.y + dyFrac)
            )
        )
    }
    val target = widgets.firstOrNull { it.id == id } ?: return this
    val moved = target.withRect(
        target.rect.copy(x = target.rect.x + dxFrac, y = target.rect.y + dyFrac)
    )
    return copy(widgets = widgets.map { if (it.id == id) WorkspaceGeometry.clampWidget(moved) else it })
}

/**
 * 调整组件尺寸（宽/高可独立配置，0.10.1）：[newW]/[newH] 传 null 表示保持原值，
 * 位置保持左上角，钳制收回画布内；触摸板已移除时原样返回。
 */
fun CanvasPage.resizeWidget(id: Long, newW: Float?, newH: Float?): CanvasPage {
    if (id == WorkspaceGeometry.TOUCHPAD_WIDGET_ID) {
        val t = touchpad ?: return this
        val w = (newW ?: t.w).coerceIn(WorkspaceGeometry.TOUCHPAD_MIN_W, 1f)
        val h = (newH ?: t.h).coerceIn(WorkspaceGeometry.TOUCHPAD_MIN_H, 1f)
        return copy(touchpad = WorkspaceGeometry.clampTouchpad(LayoutRect(t.x, t.y, w, h)))
    }
    val target = widgets.firstOrNull { it.id == id } ?: return this
    val (minW, minH) = WorkspaceGeometry.minSizeFor(target)
    val (maxW, maxH) = WorkspaceGeometry.maxSizeFor(target)
    val w = (newW ?: target.rect.w).coerceIn(minW, maxW)
    val h = (newH ?: target.rect.h).coerceIn(minH, maxH)
    val resized = target.withRect(target.rect.copy(w = w, h = h))
    return copy(
        widgets = widgets.map {
            if (it.id == id) WorkspaceGeometry.clampWidget(resized) else it
        }
    )
}

/** 接口无 copy：按具体类型换矩形（exhaustive when，新增组件类型编译器强制同步）。 */
private fun CanvasWidget.withRect(rect: LayoutRect): CanvasWidget = when (this) {
    is Action -> copy(rect = rect)
    is Knob -> copy(rect = rect)
    is Wheel -> copy(rect = rect)
    is Joystick -> copy(rect = rect)
    is Taskbar -> copy(rect = rect)
    is Clipboard -> copy(rect = rect)
    is Folder -> copy(rect = rect)
    is TileBoard -> copy(rect = rect)
}

/** 切换组件形状（点按语义组件、任务栏条与剪贴板卡；手势组件视觉自带形状、触摸板无形状概念）。 */
fun CanvasPage.withShape(id: Long, shape: String): CanvasPage = copy(
    widgets = widgets.map {
        when {
            it.id == id && it is Action -> it.copy(shape = shape)
            it.id == id && it is Taskbar -> it.copy(shape = shape)
            it.id == id && it is Clipboard -> it.copy(shape = shape)
            it.id == id && it is Folder -> it.copy(shape = shape)
            it.id == id && it is TileBoard -> it.copy(shape = shape)
            else -> it
        }
    }
)

/** 切换剪贴板组件初始表（0=PC / 1=安卓）。 */
fun CanvasPage.withClipboardTable(id: Long, table: Int): CanvasPage = copy(
    widgets = widgets.map {
        if (it.id == id && it is Clipboard) it.copy(table = table.coerceIn(0, 1)) else it
    },
)

/**
 * 更换点按组件绑定（0.19.0 统一属性面板）：仅对已有绑定的 Action 生效（文本组件无绑定
 * 语义、不转换）；调用方以 placedKeys 排除自身后过滤已放置键防重复（normalizePage 去重兜底）。
 */
fun CanvasPage.withTrigger(id: Long, trigger: HotkeyBinding): CanvasPage = copy(
    widgets = widgets.map {
        if (it.id == id && it is Action && it.trigger != null) it.copy(trigger = trigger) else it
    }
)

/** 更新旋钮组件配置（0.12.0：灵敏度/方向绑定；仅对 Knob 生效，经 [KnobConfig.normalized] 钳制）。 */
fun CanvasPage.withKnobConfig(id: Long, knob: KnobConfig): CanvasPage = copy(
    widgets = widgets.map {
        if (it.id == id && it is Knob) it.copy(config = knob.normalized()) else it
    }
)

/** 更新滚轮组件配置（0.13.0：朝向/灵敏度/方向绑定；仅对 Wheel 生效，经 [WheelConfig.normalized] 钳制）。 */
fun CanvasPage.withWheelConfig(id: Long, wheel: WheelConfig): CanvasPage = copy(
    widgets = widgets.map {
        if (it.id == id && it is Wheel) it.copy(config = wheel.normalized()) else it
    }
)

/** 更新摇杆组件配置（0.14.0：死区/方向单键绑定；仅对 Joystick 生效，经 [JoystickConfig.normalized] 钳制）。 */
fun CanvasPage.withJoystickConfig(id: Long, joystick: JoystickConfig): CanvasPage = copy(
    widgets = widgets.map {
        if (it.id == id && it is Joystick) it.copy(config = joystick.normalized()) else it
    }
)

/** 更新任务栏组件配置（0.25.0：图标大小/堆叠开关；仅对 Taskbar 生效，经 [TaskbarConfig.normalized] 钳制）。 */
fun CanvasPage.withTaskbarConfig(id: Long, taskbar: TaskbarConfig): CanvasPage = copy(
    widgets = widgets.map {
        if (it.id == id && it is Taskbar) it.copy(config = taskbar.normalized()) else it
    }
)

/** 更新文件夹组件配置（0.36.0：模式/绑定/点按动作；仅对 Folder 生效，经 [FolderConfig.normalized] 钳制）。 */
fun CanvasPage.withFolderConfig(id: Long, folder: FolderConfig): CanvasPage = copy(
    widgets = widgets.map {
        if (it.id == id && it is Folder) it.copy(config = folder.normalized()) else it
    }
)

/** 更新磁贴板绑定（0.42.0：仅改 boardId；板内容/布局由 PC 下发，归一化非法 hex 为 null）。 */
fun CanvasPage.withTileBoardConfig(id: Long, tileBoard: TileBoardConfig): CanvasPage = copy(
    widgets = widgets.map {
        if (it.id == id && it is TileBoard) it.copy(config = tileBoard.normalized()) else it
    }
)

/**
 * 设置组件触发反馈（音效/震动通道统一入口，0.18.0 收敛替代 withWidgetSound/withWidgetVibration
 * 与三张域表双写）：对支持反馈的组件（Action/Knob/Wheel——[CanvasWidget.feedbackOrNull] 域）
 * 生效，Joystick/触摸板原样返回。[transform] 只改目标通道、原样返回其余通道（两通道独立）。
 */
fun CanvasPage.withFeedback(id: Long, transform: (TriggerFeedback) -> TriggerFeedback): CanvasPage = copy(
    widgets = widgets.map {
        if (it.id == id && it.feedbackOrNull != null) {
            when (it) {
                is Action -> it.copy(feedback = transform(it.feedback).normalized())
                is Knob -> it.copy(feedback = transform(it.feedback).normalized())
                is Wheel -> it.copy(feedback = transform(it.feedback).normalized())
                is Joystick -> it
                is Taskbar -> it
                is Clipboard -> it
                is Folder -> it
                is TileBoard -> it
            }
        } else {
            it
        }
    }
)

/** 设置组件音效（0.15.0 语义）：[sound] null=静音；[soundGain] null=跟随全局，不触碰震动通道。 */
fun CanvasPage.withSound(id: Long, sound: ResourceRef?, soundGain: Float? = null): CanvasPage =
    withFeedback(id) { it.copy(sound = sound, soundGain = soundGain?.coerceIn(0f, 1f)) }

/** 设置组件震动（0.17.0 语义）：[vibration] null=不震；[vibeGain] null=跟随全局，不触碰音效通道。 */
fun CanvasPage.withVibration(id: Long, vibration: ResourceRef?, vibeGain: Float? = null): CanvasPage =
    withFeedback(id) { it.copy(vibration = vibration, vibeGain = vibeGain?.coerceIn(0f, 1f)) }

/**
 * 设置组件自定义图标（0.16.0 语义）：[icon] null=清除（回退文字标签）。
 * 仅对 Action（点按语义组件）生效——图标域由类型表达；触摸板与其余组件原样返回。
 */
fun CanvasPage.withIcon(id: Long, icon: ResourceRef?): CanvasPage = copy(
    widgets = widgets.map { if (it.id == id && it is Action) it.copy(icon = icon) else it }
)

/**
 * 删除组件；[WorkspaceGeometry.TOUCHPAD_WIDGET_ID] = 移除该页触摸板（touchpad=null，
 * 之后可经 [withTouchpad] 恢复），其余 id 过滤组件列表。
 */
fun CanvasPage.withoutWidget(id: Long): CanvasPage =
    if (id == WorkspaceGeometry.TOUCHPAD_WIDGET_ID) {
        copy(touchpad = null)
    } else {
        copy(widgets = widgets.filterNot { it.id == id })
    }

/**
 * 放置/恢复触摸板（触摸板可移除后的反向操作）：仅在当前页无触摸板时生效，已存在则
 * 原样返回（防误改既有矩形）；几何经 [WorkspaceGeometry.clampTouchpad] 钳制。
 */
fun CanvasPage.withTouchpad(rect: LayoutRect): CanvasPage =
    if (touchpad != null) this else copy(touchpad = WorkspaceGeometry.clampTouchpad(rect))

/** 添加组件（追加到列表尾=最上层）。 */
fun CanvasPage.withAddedWidget(widget: CanvasWidget): CanvasPage = copy(
    widgets = widgets + widget
)

fun CanvasPage.findWidget(id: Long): CanvasWidget? = widgets.firstOrNull { it.id == id }

// ---------- 方案级包装（编辑态恒作用当前页） + 页级操作 ----------

/**
 * 方案级页内更新：越界页原样返回（解析/编辑路径均有守卫，此处兜底）。
 */
private inline fun LayoutScheme.updatePage(
    pageIndex: Int,
    transform: (CanvasPage) -> CanvasPage,
): LayoutScheme {
    if (pages.getOrNull(pageIndex) == null) return this
    return copy(pages = pages.mapIndexed { i, p -> if (i == pageIndex) transform(p) else p })
}

/** 平移组件（页内触摸板或画布组件）。 */
fun LayoutScheme.moveWidget(pageIndex: Int, id: Long, dxFrac: Float, dyFrac: Float): LayoutScheme =
    updatePage(pageIndex) { it.moveWidget(id, dxFrac, dyFrac) }

/** 调整组件尺寸（页内）。 */
fun LayoutScheme.resizeWidget(pageIndex: Int, id: Long, newW: Float?, newH: Float?): LayoutScheme =
    updatePage(pageIndex) { it.resizeWidget(id, newW, newH) }

/** 放置/恢复触摸板（页内；已存在则原样保留）。 */
fun LayoutScheme.withTouchpad(pageIndex: Int, rect: LayoutRect): LayoutScheme =
    updatePage(pageIndex) { it.withTouchpad(rect) }

/** 切换组件形状（页内）。 */
fun LayoutScheme.withShape(pageIndex: Int, id: Long, shape: String): LayoutScheme =
    updatePage(pageIndex) { it.withShape(id, shape) }

/** 切换剪贴板组件初始表（页内）。 */
fun LayoutScheme.withClipboardTable(pageIndex: Int, id: Long, table: Int): LayoutScheme =
    updatePage(pageIndex) { it.withClipboardTable(id, table) }

/** 更换点按组件绑定（页内）。 */
fun LayoutScheme.withTrigger(pageIndex: Int, id: Long, trigger: HotkeyBinding): LayoutScheme =
    updatePage(pageIndex) { it.withTrigger(id, trigger) }

/** 更新旋钮组件配置（页内）。 */
fun LayoutScheme.withKnobConfig(pageIndex: Int, id: Long, knob: KnobConfig): LayoutScheme =
    updatePage(pageIndex) { it.withKnobConfig(id, knob) }

/** 更新滚轮组件配置（页内）。 */
fun LayoutScheme.withWheelConfig(pageIndex: Int, id: Long, wheel: WheelConfig): LayoutScheme =
    updatePage(pageIndex) { it.withWheelConfig(id, wheel) }

/** 更新摇杆组件配置（页内）。 */
fun LayoutScheme.withJoystickConfig(pageIndex: Int, id: Long, joystick: JoystickConfig): LayoutScheme =
    updatePage(pageIndex) { it.withJoystickConfig(id, joystick) }

/** 更新任务栏组件配置（页内）。 */
fun LayoutScheme.withTaskbarConfig(pageIndex: Int, id: Long, taskbar: TaskbarConfig): LayoutScheme =
    updatePage(pageIndex) { it.withTaskbarConfig(id, taskbar) }

/** 更新文件夹组件配置（页内）。 */
fun LayoutScheme.withFolderConfig(pageIndex: Int, id: Long, folder: FolderConfig): LayoutScheme =
    updatePage(pageIndex) { it.withFolderConfig(id, folder) }

/** 更新磁贴板绑定（页内，0.42.0）。 */
fun LayoutScheme.withTileBoardConfig(
    pageIndex: Int,
    id: Long,
    tileBoard: TileBoardConfig,
): LayoutScheme = updatePage(pageIndex) { it.withTileBoardConfig(id, tileBoard) }

/** 设置组件触发反馈（页内）。 */
fun LayoutScheme.withFeedback(
    pageIndex: Int,
    id: Long,
    transform: (TriggerFeedback) -> TriggerFeedback,
): LayoutScheme = updatePage(pageIndex) { it.withFeedback(id, transform) }

/** 设置组件音效（页内）。 */
fun LayoutScheme.withSound(pageIndex: Int, id: Long, sound: ResourceRef?, soundGain: Float? = null): LayoutScheme =
    updatePage(pageIndex) { it.withSound(id, sound, soundGain) }

/** 设置组件震动（页内）。 */
fun LayoutScheme.withVibration(pageIndex: Int, id: Long, vibration: ResourceRef?, vibeGain: Float? = null): LayoutScheme =
    updatePage(pageIndex) { it.withVibration(id, vibration, vibeGain) }

/** 设置组件自定义图标（页内）。 */
fun LayoutScheme.withIcon(pageIndex: Int, id: Long, icon: ResourceRef?): LayoutScheme =
    updatePage(pageIndex) { it.withIcon(id, icon) }

/** 删除组件（页内；触摸板 id=移除该页触摸板，其余=过滤组件列表）。 */
fun LayoutScheme.withoutWidget(pageIndex: Int, id: Long): LayoutScheme =
    updatePage(pageIndex) { it.withoutWidget(id) }

/** 添加组件（页内追加尾=最上层）。 */
fun LayoutScheme.withAddedWidget(pageIndex: Int, widget: CanvasWidget): LayoutScheme =
    updatePage(pageIndex) { it.withAddedWidget(widget) }

/** 跨页查找组件（组件 id 全方案唯一）。 */
fun LayoutScheme.findWidget(id: Long): CanvasWidget? = pages.firstNotNullOfOrNull { it.findWidget(id) }

/** 组件所在页下标（跨页查找；未找到返回 -1）。 */
fun LayoutScheme.indexOfWidget(id: Long): Int = pages.indexOfFirst { it.findWidget(id) != null }

/**
 * 添加页（0.27.0）：在 [at] 下标后插入新页，新页触摸板原样复制 pages[at] 的矩形
 * （跨页触摸板位置连续性；已移除=新页同样无触摸板）+空组件；到
 * [WorkspaceGeometry.MAX_PAGES] 上限返回原方案。
 */
fun LayoutScheme.withPageAdded(at: Int): LayoutScheme {
    if (pages.size >= WorkspaceGeometry.MAX_PAGES) return this
    val source = pages.getOrNull(at) ?: pages.last()
    val newPage = CanvasPage(touchpad = source.touchpad)
    val insertIndex = (at + 1).coerceIn(0, pages.size)
    return copy(pages = pages.toMutableList().apply { add(insertIndex, newPage) })
}

/**
 * 删除页（0.27.0）：仅剩 1 页不可删（方案恒有画布）；下标越界返回原方案。
 */
fun LayoutScheme.withPageRemoved(index: Int): LayoutScheme {
    if (pages.size <= 1) return this
    if (index !in pages.indices) return this
    return copy(pages = pages.filterIndexed { i, _ -> i != index })
}

/** 文本组件 testTag 的 id 段（历史值：旧 TEXT_WIDGET_REF_ID 哨兵，保持标签不变）。 */
private const val TEXT_TAG_ID = 1L

/** 组件 testTag（androidTest 与运行时共用；值与 0.17.0 及之前保持一致）。 */
fun widgetTag(widget: CanvasWidget): String = when (widget) {
    is Action -> "workspace_btn_${widget.trigger?.dedupKey?.first ?: "text"}_${widget.trigger?.dedupKey?.second ?: TEXT_TAG_ID}"
    is Knob -> "workspace_btn_${CanvasWidget.TYPE_KNOB}_${widget.id}"
    is Wheel -> "workspace_btn_${CanvasWidget.TYPE_WHEEL}_${widget.id}"
    is Joystick -> "workspace_btn_${CanvasWidget.TYPE_JOYSTICK}_${widget.id}"
    is Taskbar -> "workspace_btn_${CanvasWidget.TYPE_TASKBAR}_${widget.id}"
    is Clipboard -> "workspace_btn_${CanvasWidget.TYPE_CLIPBOARD}_${widget.id}"
    is Folder -> "workspace_btn_${CanvasWidget.TYPE_FOLDER}_${widget.id}"
    is TileBoard -> "workspace_btn_${CanvasWidget.TYPE_TILE_BOARD}_${widget.id}"
}

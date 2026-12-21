package com.fennectools.feature.workspace

import com.fennectools.core.protocol.CustomHotkey

/**
 * 工作台几何约束（0.10.0；0.18.0 适配 sealed 组件模型）：比例坐标的钳制、组件上限与方案规整。
 * 纯 Kotlin 无 Android 依赖，JVM 单测覆盖（WorkspaceGeometryTest）。
 *
 * 所有几何量均为画布比例（x/w 相对宽度、y/h 相对高度）；方案绑定朝向后画布形状稳定，
 * 钳制无需感知像素宽高比。
 */
object WorkspaceGeometry {

    /** 组件最小宽/高（画布比例；2560px 宽 ≈ 154px ≈ 60dp 可点区）。 */
    const val WIDGET_MIN = 0.06f

    /** 组件最大宽/高。 */
    const val WIDGET_MAX = 0.5f

    /** 磁贴板最小宽/高（0.42.0：板内网格需要基本可读区）。 */
    const val TILE_BOARD_MIN_W = 0.18f
    const val TILE_BOARD_MIN_H = 0.12f

    /** 磁贴板最大宽/高（可全屏，便于 4–6 列磁贴；其余组件仍受 [WIDGET_MAX] 约束）。 */
    const val TILE_BOARD_MAX = 1.0f

    /** 触摸板最小宽（保可用手势区）。 */
    const val TOUCHPAD_MIN_W = 0.3f

    /** 触摸板最小高（双指滚动/长按拖拽需要纵向空间）。 */
    const val TOUCHPAD_MIN_H = 0.15f

    /** 新建点按组件默认尺寸（画布比例）。 */
    val DEFAULT_WIDGET_RECT = LayoutRect(x = 0.45f, y = 0.1f, w = 0.1f, h = 0.14f)

    /** 每页组件数上限（0.27.0 语义改为每页；预置+自定义+文本+手势组件的自然上限）。 */
    const val MAX_WIDGETS_PER_PAGE = 27

    /** 每方案页数上限（0.27.0 多页画布）。 */
    const val MAX_PAGES = 4

    /** 方案总数上限。 */
    const val MAX_SCHEMES = 20

    /** 方案名长度上限。 */
    const val MAX_NAME_LENGTH = 20

    /** 触摸板组件在编辑器选择状态中的哨兵 id（组件 id 恒为正，不会冲突）。 */
    const val TOUCHPAD_WIDGET_ID = 0L

    /** 生成方案内未使用的新组件 id（0.27.0 起跨全部页取最大 id + 1，保证组件 id 全方案唯一）。 */
    fun newWidgetId(scheme: LayoutScheme): Long =
        (scheme.pages.maxOfOrNull { page -> page.widgets.maxOfOrNull { it.id } ?: 0L } ?: 0L) + 1

    /** 智能落位候选扫描步进（画布比例）。 */
    private const val DROP_SCAN_STEP = 0.04f

    /** 落位与既有矩形的预留间隙（画布比例；避免新组件贴靠堆叠）。 */
    private const val DROP_MARGIN = 0.01f

    /**
     * 智能落位（0.19.0 统一创建时序）：候选网格（[DROP_SCAN_STEP] 步进）按「候选中心距
     * 画布中心距离」由近到远扫描，取首个与全部 [occupied]（既有组件+触摸板）无重叠的位置；
     * 画布无空位时回退按 [existingCount] 错开的默认落位（0.10.0 错位公式）。
     * 纯函数无 Android 依赖，JVM 单测覆盖。
     */
    fun findDropPosition(
        occupied: List<LayoutRect>,
        w: Float,
        h: Float,
        existingCount: Int,
        maxW: Float = WIDGET_MAX,
        maxH: Float = WIDGET_MAX,
    ): LayoutRect {
        val width = w.coerceIn(WIDGET_MIN, maxW)
        val height = h.coerceIn(WIDGET_MIN, maxH)
        val maxIx = ((1f - width) / DROP_SCAN_STEP).toInt()
        val maxIy = ((1f - height) / DROP_SCAN_STEP).toInt()
        val candidates = mutableListOf<Triple<Float, Float, Float>>() // (x, y, 距中心距离平方)
        for (ix in 0..maxIx) {
            for (iy in 0..maxIy) {
                val x = ix * DROP_SCAN_STEP
                val y = iy * DROP_SCAN_STEP
                val dx = x + width / 2f - 0.5f
                val dy = y + height / 2f - 0.5f
                candidates += Triple(x, y, dx * dx + dy * dy)
            }
        }
        candidates.sortBy { it.third }
        for ((x, y, _) in candidates) {
            val rect = LayoutRect(x, y, width, height)
            if (occupied.none { overlapsWithMargin(rect, it) }) return rect
        }
        return staggeredDropRect(existingCount, width, height)
    }

    /** 回退落位（画布无空位时）：按既有组件数量错开防完全堆叠（0.10.0 错位公式）。 */
    private fun staggeredDropRect(count: Int, w: Float, h: Float): LayoutRect = LayoutRect(
        x = (0.45f + (count % 4) * 0.11f).coerceIn(0f, 1f - w),
        y = (0.08f + (count % 3) * 0.22f).coerceIn(0f, 1f - h),
        w = w,
        h = h,
    )

    /** 矩形重叠判定：候选外扩 [DROP_MARGIN] 后与既有矩形相交视为重叠（留出贴靠间隙）。 */
    private fun overlapsWithMargin(a: LayoutRect, b: LayoutRect): Boolean =
        a.x - DROP_MARGIN < b.x + b.w && b.x < a.x + a.w + DROP_MARGIN &&
            a.y - DROP_MARGIN < b.y + b.h && b.y < a.y + a.h + DROP_MARGIN

    /** 矩形钳制：尺寸先夹到 [minW,minH]..1，再整体收回画布内（x+w≤1、y+h≤1）。 */
    fun clampRect(rect: LayoutRect, minW: Float, minH: Float): LayoutRect {
        val w = rect.w.coerceIn(minW, 1f)
        val h = rect.h.coerceIn(minH, 1f)
        val x = rect.x.coerceIn(0f, 1f - w)
        val y = rect.y.coerceIn(0f, 1f - h)
        return LayoutRect(x, y, w, h)
    }

    /** 组件钳制：几何收回画布内 + 各类型配置归一化（旋钮/滚轮灵敏度、摇杆死区、反馈增益）。 */
    fun clampWidget(widget: CanvasWidget): CanvasWidget = when (widget) {
        is Action -> widget.copy(rect = clampWidgetRect(widget.rect), feedback = widget.feedback.normalized())
        is Knob -> widget.copy(rect = clampWidgetRect(widget.rect), config = widget.config.normalized())
        is Wheel -> widget.copy(rect = clampWidgetRect(widget.rect), config = widget.config.normalized())
        is Joystick -> widget.copy(rect = clampWidgetRect(widget.rect), config = widget.config.normalized())
        // 任务栏（0.24.0）：零配置，仅几何钳制
        is Taskbar -> widget.copy(rect = clampWidgetRect(widget.rect))
        // 剪贴板（0.35.0；0.38.0 起零配置）：仅几何钳制
        is Clipboard -> widget.copy(rect = clampWidgetRect(widget.rect))
        // 文件夹（0.36.0）：几何钳制 + 模式/绑定/点按动作归一化
        is Folder -> widget.copy(rect = clampWidgetRect(widget.rect), config = widget.config.normalized())
        // 磁贴板（0.42.0）：per-type 尺寸（可全屏）+ 绑定板归一化
        is TileBoard -> widget.copy(
            rect = clampWidgetRect(widget.rect, TILE_BOARD_MAX, TILE_BOARD_MAX,
                TILE_BOARD_MIN_W, TILE_BOARD_MIN_H),
            config = widget.config.normalized(),
        )
    }

    /** 组件最小宽高（编辑缩放/落位共用；磁贴板可大于全局 0.5 上限）。 */
    fun minSizeFor(widget: CanvasWidget): Pair<Float, Float> = when (widget) {
        is TileBoard -> TILE_BOARD_MIN_W to TILE_BOARD_MIN_H
        else -> WIDGET_MIN to WIDGET_MIN
    }

    /** 组件最大宽高（磁贴板 1.0，其余 0.5）。 */
    fun maxSizeFor(widget: CanvasWidget): Pair<Float, Float> = when (widget) {
        is TileBoard -> TILE_BOARD_MAX to TILE_BOARD_MAX
        else -> WIDGET_MAX to WIDGET_MAX
    }

    private fun clampWidgetRect(
        rect: LayoutRect,
        maxW: Float = WIDGET_MAX,
        maxH: Float = WIDGET_MAX,
        minW: Float = WIDGET_MIN,
        minH: Float = WIDGET_MIN,
    ): LayoutRect =
        clampRect(rect, minW, minH).let {
            LayoutRect(it.x, it.y, it.w.coerceIn(minW, maxW), it.h.coerceIn(minH, maxH))
        }

    fun clampTouchpad(rect: LayoutRect): LayoutRect = clampRect(rect, TOUCHPAD_MIN_W, TOUCHPAD_MIN_H)

    /**
     * 页规整（0.27.0）：触摸板钳制（null=已移除，保持 null）、组件钳制、页内去重
     * （[CanvasWidget.dedupKey]：预置/自定义按绑定值、文本组件每页唯一、手势组件按自身
     * id 永不塌缩）、组件数截断。去重与上限均以页为域——同键组件可分布在不同页。
     */
    fun normalizePage(page: CanvasPage): CanvasPage = page.copy(
        touchpad = page.touchpad?.let { clampTouchpad(it) },
        widgets = page.widgets
            .distinctBy { it.dedupKey }
            .take(MAX_WIDGETS_PER_PAGE)
            .map { clampWidget(it) },
    )

    /**
     * 方案规整：名称截断 + 全部页规整（[normalizePage]）。
     * settings.json 加载与编辑态保存统一走此入口。
     */
    fun normalizeScheme(scheme: LayoutScheme): LayoutScheme = scheme.copy(
        name = scheme.name.trim().take(MAX_NAME_LENGTH).ifEmpty { "未命名" },
        // 防御：pages 恒 ≥1（解析/编辑路径均有守卫，此处兜底空列表=单页出厂触摸板）
        pages = scheme.pages.take(MAX_PAGES).map { normalizePage(it) }
            .ifEmpty { listOf(normalizePage(CanvasPage(LayoutRect(0f, 0.55f, 1f, 0.45f)))) },
    )

    /** 过滤孤儿组件：自定义键引用在 [customHotkeys] 中无定义的 Action（其余组件恒保留）。 */
    fun filterOrphans(widgets: List<CanvasWidget>, customHotkeys: List<CustomHotkey>): List<CanvasWidget> {
        val customIds = customHotkeys.map { it.id }.toSet()
        return widgets.filterNot {
            it is Action && it.trigger is HotkeyBinding.Custom && it.trigger.hotkeyId !in customIds
        }
    }
}

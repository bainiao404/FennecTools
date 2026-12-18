package com.simpletouch.feature.workspace

/**
 * 组件工厂（0.18.0；0.19.0 落位升级）：新建组件的 id 分配/默认几何/默认落位统一入口——
 * 替代旧 WorkspaceScreen 里 5 处 ButtonWidget 构造点。默认落位走
 * [WorkspaceGeometry.findDropPosition] 智能空位优先（避开既有组件与触摸板），
 * 无空位回退按数量错开（normalizeScheme 兜底钳制）。
 */
object WidgetFactory {

    /** 手势组件新建默认尺寸（画布比例；缩放手柄可再调）。 */
    private const val WHEEL_DEFAULT_W = 0.10f
    private const val WHEEL_DEFAULT_H = 0.30f
    private const val JOYSTICK_DEFAULT_W = 0.12f
    private const val JOYSTICK_DEFAULT_H = 0.20f

    /** 任务栏组件新建默认尺寸（横条 dock，画布比例；缩放手柄可再调）。 */
    private const val TASKBAR_DEFAULT_W = 0.72f
    private const val TASKBAR_DEFAULT_H = 0.12f

    /** 剪贴板组件新建默认尺寸（0.38.0 内嵌列表近方形面，画布比例；缩放手柄可再调）。 */
    private const val CLIPBOARD_DEFAULT_W = 0.40f
    private const val CLIPBOARD_DEFAULT_H = 0.40f

    /** 文件夹组件新建默认尺寸（按呈现方式；缩放手柄可再调；画布组件宽高上限 0.5）。 */
    private const val FOLDER_DOCK_W = 0.50f
    private const val FOLDER_DOCK_H = 0.16f
    private const val FOLDER_CARD_W = 0.34f
    private const val FOLDER_CARD_H = 0.12f
    private const val FOLDER_INLINE_W = 0.34f
    private const val FOLDER_INLINE_H = 0.34f
    private const val FOLDER_SHORTCUT_W = 0.50f
    private const val FOLDER_SHORTCUT_H = 0.16f

    /** 磁贴板新建默认尺寸（0.42.0：横向面板，可再放大到全屏）。 */
    private const val TILE_BOARD_DEFAULT_W = 0.62f
    private const val TILE_BOARD_DEFAULT_H = 0.45f

    /** picker 选键（预置/自定义绑定）→ 点按组件（0.27.0：落位/计数按 [pageIndex] 当前页）。 */
    fun action(scheme: LayoutScheme, pageIndex: Int, trigger: HotkeyBinding): Action = Action(
        id = WorkspaceGeometry.newWidgetId(scheme),
        rect = dropRect(scheme, pageIndex, WorkspaceGeometry.DEFAULT_WIDGET_RECT.w, WorkspaceGeometry.DEFAULT_WIDGET_RECT.h),
        trigger = trigger,
    )

    /** picker 文本行 → 文本输入组件（trigger=null，每页至多一个由 normalize 保证）。 */
    fun textWidget(scheme: LayoutScheme, pageIndex: Int): Action = Action(
        id = WorkspaceGeometry.newWidgetId(scheme),
        rect = dropRect(scheme, pageIndex, WorkspaceGeometry.DEFAULT_WIDGET_RECT.w, WorkspaceGeometry.DEFAULT_WIDGET_RECT.h),
        trigger = null,
    )

    /** picker 旋钮行 → 旋钮组件（默认配置=音量+/−，先放置后配置）。 */
    fun knob(scheme: LayoutScheme, pageIndex: Int, config: KnobConfig = KnobConfig.DEFAULT): Knob = Knob(
        id = WorkspaceGeometry.newWidgetId(scheme),
        rect = dropRect(scheme, pageIndex, WorkspaceGeometry.DEFAULT_WIDGET_RECT.w, WorkspaceGeometry.DEFAULT_WIDGET_RECT.h),
        config = config,
    )

    /** picker 滚轮行 → 滚轮组件（默认纵向长条，先放置后配置）。 */
    fun wheel(scheme: LayoutScheme, pageIndex: Int, config: WheelConfig = WheelConfig.DEFAULT): Wheel = Wheel(
        id = WorkspaceGeometry.newWidgetId(scheme),
        rect = dropRect(scheme, pageIndex, WHEEL_DEFAULT_W, WHEEL_DEFAULT_H),
        config = config,
    )

    /** picker 摇杆行 → 摇杆组件（默认近似方形圆盘，先放置后配置）。 */
    fun joystick(scheme: LayoutScheme, pageIndex: Int, config: JoystickConfig = JoystickConfig.DEFAULT): Joystick = Joystick(
        id = WorkspaceGeometry.newWidgetId(scheme),
        rect = dropRect(scheme, pageIndex, JOYSTICK_DEFAULT_W, JOYSTICK_DEFAULT_H),
        config = config,
    )

    /** picker 任务栏行 → 任务栏组件（0.24.0：零配置横条 dock，每方案至多一个由 normalize 保证）。 */
    fun taskbar(scheme: LayoutScheme, pageIndex: Int): Taskbar = Taskbar(
        id = WorkspaceGeometry.newWidgetId(scheme),
        rect = dropRect(scheme, pageIndex, TASKBAR_DEFAULT_W, TASKBAR_DEFAULT_H),
    )

    /** picker 剪贴板行 → 剪贴板组件（0.35.0；0.38.0 内嵌列表方角面，每页至多一个由 normalize 保证）。 */
    fun clipboard(scheme: LayoutScheme, pageIndex: Int): Clipboard = Clipboard(
        id = WorkspaceGeometry.newWidgetId(scheme),
        rect = dropRect(scheme, pageIndex, CLIPBOARD_DEFAULT_W, CLIPBOARD_DEFAULT_H),
        shape = ButtonShape.RECT,
    )

    /** picker 文件夹行 → 文件夹组件（0.36.0：默认 dock 全部文件夹磁贴；属性面板可换模式/绑定）。 */
    fun folder(
        scheme: LayoutScheme,
        pageIndex: Int,
        config: FolderConfig = FolderConfig.DEFAULT,
    ): Folder {
        val normalized = config.normalized()
        val (w, h) = when (normalized.mode) {
            FolderConfig.MODE_CARD -> FOLDER_CARD_W to FOLDER_CARD_H
            FolderConfig.MODE_INLINE -> FOLDER_INLINE_W to FOLDER_INLINE_H
            FolderConfig.MODE_SHORTCUT -> FOLDER_SHORTCUT_W to FOLDER_SHORTCUT_H
            else -> FOLDER_DOCK_W to FOLDER_DOCK_H
        }
        return Folder(
            id = WorkspaceGeometry.newWidgetId(scheme),
            rect = dropRect(scheme, pageIndex, w, h),
            config = normalized,
        )
    }

    /** picker 磁贴板行 → 磁贴板组件（0.42.0：默认 0.62×0.45、可放大到 1.0 全屏）。 */
    fun tileBoard(
        scheme: LayoutScheme,
        pageIndex: Int,
        config: TileBoardConfig = TileBoardConfig.DEFAULT,
    ): TileBoard = TileBoard(
        id = WorkspaceGeometry.newWidgetId(scheme),
        rect = dropRect(
            scheme,
            pageIndex,
            TILE_BOARD_DEFAULT_W,
            TILE_BOARD_DEFAULT_H,
            maxW = WorkspaceGeometry.TILE_BOARD_MAX,
            maxH = WorkspaceGeometry.TILE_BOARD_MAX,
        ),
        shape = ButtonShape.RECT,
        config = config.normalized(),
    )

    /** 默认落位（0.27.0 按当前页）：智能空位优先（占用=该页既有组件矩形+触摸板[可已移除]），画布满时回退数量错开。 */
    private fun dropRect(
        scheme: LayoutScheme,
        pageIndex: Int,
        w: Float,
        h: Float,
        maxW: Float = WorkspaceGeometry.WIDGET_MAX,
        maxH: Float = WorkspaceGeometry.WIDGET_MAX,
    ): LayoutRect {
        val page = scheme.pages.getOrNull(pageIndex) ?: scheme.pages.first()
        return WorkspaceGeometry.findDropPosition(
            occupied = page.widgets.map { it.rect } + listOfNotNull(page.touchpad),
            w = w,
            h = h,
            existingCount = page.widgets.size,
            maxW = maxW,
            maxH = maxH,
        )
    }
}

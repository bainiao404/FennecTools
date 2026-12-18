package com.simpletouch.feature.workspace

/**
* 画布组件（重构 0.18.0）：sealed 多态模型——点按语义（[Action]）、旋钮（[Knob]）、
* 滚轮（[Wheel]）、方向摇杆（[Joystick]）、任务栏（[Taskbar]）、剪贴板（[Clipboard]）、
* PC 文件夹（[Folder]）各自独立类型，替代旧 ButtonWidget 15 字段平铺
 * + ButtonKind 字符串 + refId 三义（协议 id/widget id/哨兵）。
 *
 * 设计要点：
 * - **能力域由类型系统表达**：图标/触发反馈只在支持触发沿的子类上（Action/Knob/Wheel），
 *   Joystick（按住式无触发沿）类型上就不携带 feedback——旧 SOUND/VIBE/ICON_WIDGET_KINDS
 *   三张域表与 SchemeOps 内联 set 的双写随之消失
 * - **文本组件=trigger null 的 [Action]**：TEXT_WIDGET_REF_ID 哨兵消解，文本每方案至多
 *   一个由 normalizeScheme 的 [CanvasWidget.dedupKey] 归并保证
 * - **新增组件类型的必经点编译器可见**：[feedbackOrNull]/[dedupKey]/isEnabled/label/
   WidgetJson.parseWidget 均为 exhaustive when——漏一处即编译错误
 * - 几何统一：比例坐标 [rect] + [shape]（手势组件视觉自带形状约束：旋钮圆盘/滚轮条带/
 *   摇杆圆盘，编辑态不提供形状切换，见 [supportsShapeEditing]）
 */
sealed interface CanvasWidget {
    val id: Long
    val rect: LayoutRect
    val shape: String

    /** 编辑工具栏是否提供形状切换（胶囊/方角）；手势组件视觉自带形状恒 false。 */
    val supportsShapeEditing: Boolean
        get() = this is Action || this is Taskbar || this is Clipboard || this is Folder ||
            this is TileBoard

    /** settings.json v4 的 type 标签值。 */
    val typeTag: String
        get() = when (this) {
            is Action -> TYPE_ACTION
            is Knob -> TYPE_KNOB
            is Wheel -> TYPE_WHEEL
            is Joystick -> TYPE_JOYSTICK
            is Taskbar -> TYPE_TASKBAR
            is Clipboard -> TYPE_CLIPBOARD
            is Folder -> TYPE_FOLDER
            is TileBoard -> TYPE_TILE_BOARD
        }

    companion object {
        const val TYPE_ACTION = "action"
        const val TYPE_KNOB = "knob"
        const val TYPE_WHEEL = "wheel"
        const val TYPE_JOYSTICK = "joystick"
        const val TYPE_TASKBAR = "taskbar"

        /** 0.35.0：剪贴板组件（历史快捷粘贴）。 */
        const val TYPE_CLIPBOARD = "clipboard"

        /** 0.36.0：PC 共享文件夹映射组件（四种呈现方式，用户属性面板自选）。 */
        const val TYPE_FOLDER = "folder"

        /** 0.42.0：PC 磁贴板（Win10 开始菜单式，多板绑定；内容/布局由 PC 编辑）。 */
        const val TYPE_TILE_BOARD = "tileboard"
    }
}

/**
 * 点按语义组件（预置/自定义/文本）：运行态点按发送 [trigger] 解析出的事件
 * （null=文本输入组件，唤出 TextInputSheet 实时同步输入）；支持图标替代文字标签
 * 与触发反馈（音效/震动，发送成功尾部单事件一次）。
 */
data class Action(
    override val id: Long,
    override val rect: LayoutRect,
    override val shape: String = ButtonShape.PILL,
    /** 触发绑定；null=文本输入组件（0.11.0 语义，caps.textInject 门控）。 */
    val trigger: HotkeyBinding? = null,
    /** 自定义图标（0.16.0）：非空=图标替代文字标签，标识无效/未就绪回退文字。 */
    val icon: ResourceRef? = null,
    /** 触发反馈（0.15.0 音效 / 0.17.0 震动）。 */
    val feedback: TriggerFeedback = TriggerFeedback(),
) : CanvasWidget

/**
 * 旋钮组件（0.12.0 语义）：绕中心旋转按方向触发方向绑定（灵敏度 [KnobConfig.stepDegrees]
 * /格，抬手重置段内弧度）；反馈随触发沿单事件一次（0.15.2）。
 */
data class Knob(
    override val id: Long,
    override val rect: LayoutRect,
    override val shape: String = ButtonShape.PILL,
    val config: KnobConfig = KnobConfig.DEFAULT,
    val feedback: TriggerFeedback = TriggerFeedback(),
) : CanvasWidget

/**
 * 滚轮组件（0.13.0 语义）：沿轴向拖动每 [WheelConfig.stepDp] 触发一次方向绑定
 * （纵上/横左=正），抬手丢弃段内余量；反馈随触发沿单事件一次（0.15.2）。
 */
data class Wheel(
    override val id: Long,
    override val rect: LayoutRect,
    override val shape: String = ButtonShape.PILL,
    val config: WheelConfig = WheelConfig.DEFAULT,
    val feedback: TriggerFeedback = TriggerFeedback(),
) : CanvasWidget

/**
 * 方向摇杆组件（0.14.0 语义）：按住式触发——推住方向=绑定单键 KEY down、回中/松手=up
 * （真 WASD 手感）；**无触发反馈字段**（按住式无触发沿，0.15.2/0.17.0 明确排除）。
 */
data class Joystick(
    override val id: Long,
    override val rect: LayoutRect,
    override val shape: String = ButtonShape.PILL,
    val config: JoystickConfig = JoystickConfig.DEFAULT,
) : CanvasWidget

/**
 * 任务栏组件（0.24.0 语义；0.25.0 增显示配置）：镜像 PC 系统任务栏（运行中窗口+固定未运行项）
 * 为图标 dock——点按图标=仿真任务栏单击（未在前台→激活/还原、已在前台→最小化，固定未运行项=
 * 启动）、长按=关闭确认弹层；格子大小 [TaskbarConfig.iconSizeDp] 可配、高度容纳第二行时换行
 * 为网格布局、同应用多窗口按 [TaskbarConfig.stack] 堆叠（合并一格+窗口列表弹层）。内容为运行态
 * 实时数据（[TaskbarPort] 推送，TaskbarSync 全量快照）；**每方案至多一个**（dedupKey 全方案
 * 唯一，同文本哨兵机制）。
 */
data class Taskbar(
    override val id: Long,
    override val rect: LayoutRect,
    override val shape: String = ButtonShape.PILL,
    val config: TaskbarConfig = TaskbarConfig.DEFAULT,
) : CanvasWidget

/**
 * 剪贴板组件（0.35.0；0.38.0 改版内嵌列表）：运行态快速访问 PC → 手机同步的剪贴板历史，
 * 组件面直接渲染历史列表（表头条数/粘贴状态 + 可滚动条目），点按条目复用
 * `CLIPBOARD_PASTE` 把该条粘贴到 PC 光标处、长按条目=复制/存相册/删除菜单。
 * 历史数据由 app 层经 [ClipboardPort] 注入（workspace 不依赖 feature:clipboard）；
 * **每页至多一个**（dedupKey 哨兵，同文本/任务栏机制）。
 */
data class Clipboard(
    override val id: Long,
    override val rect: LayoutRect,
    override val shape: String = ButtonShape.RECT,
    /** 初始展示表：0=PC 表，1=安卓表（0.50.0 可加性；运行态可在组件表头切换）。 */
    val table: Int = 1,
) : CanvasWidget

/**
 * PC 共享文件夹映射组件（0.36.0）：四种呈现方式由 [FolderConfig.mode] 决定——
 * dock=全部文件夹磁贴、card=单文件夹卡片（folderId 绑定）、inline=组件内嵌文件列表、
 * shortcut=仅文件夹磁贴（点按=PC 资源管理器打开）。数据由 app 层经 [FolderPort] 注入；
 * 目录只在 PC 端配置（只读）。**允许多实例**（dedupKey 用自身 id，不同绑定/模式可并存）。
 */
data class Folder(
    override val id: Long,
    override val rect: LayoutRect,
    override val shape: String = ButtonShape.PILL,
    val config: FolderConfig = FolderConfig.DEFAULT,
) : CanvasWidget

/**
 * PC 磁贴板组件（0.42.0）：绑定 PC 端编辑的一块磁贴板（自由画布 + 网格吸附，无分组），
 * 运行态按 PC 下发的绝对坐标渲染、点按回发 boardId+tileId；磁贴内容/动作/动态数据全部由
 * PC 端决定，手机不提供磁贴编辑入口。`config.boardId=null` = 跟随 PC 默认板。
 *
 * **允许多实例**（不同板可并存，dedupKey 用自身 id），每方案/页可出现多个磁贴板。
 * settings.json v4 不 bump：旧 APK 读到 type=tileboard 静默丢弃该组件。
 */
data class TileBoard(
    override val id: Long,
    override val rect: LayoutRect,
    override val shape: String = ButtonShape.RECT,
    val config: TileBoardConfig = TileBoardConfig.DEFAULT,
) : CanvasWidget

// ---------- 能力域查询（唯一事实来源：新增子类时本文件两处 when 编译器强制同步） ----------

/**
 * 组件触发反馈域（唯一事实来源）：Action 点按触发（预置/自定义）+ Knob/Wheel 手势触发
 * 支持，**文本组件（trigger=null）与 Joystick 不参与**（0.15.0/0.17.0 组件域语义——
 * 文本无触发沿语义、Joystick 按住式无触发沿）。新增组件类型时编译器强制同步本 when。
 */
val CanvasWidget.feedbackOrNull: TriggerFeedback?
    get() = when (this) {
        is Action -> feedback.takeIf { trigger != null }
        is Knob -> feedback
        is Wheel -> feedback
        is Joystick -> null
        is Taskbar -> null
        // 剪贴板（0.35.0）：手动粘贴动作无触发沿反馈语义，v1 不参与（后续可加性扩展）
        is Clipboard -> null
        // 文件夹（0.36.0）：远程浏览/打开无触发沿反馈语义
        is Folder -> null
        // 磁贴板（0.42.0）：PC 内容展示/点按无组件级反馈语义
        is TileBoard -> null
    }

/**
 * 去重/已放置判断键：Action 按触发绑定值去重（预置 presetId / 自定义 hotkeyId）、
 * 文本组件（trigger null）全方案共享一键=每方案至多一个；Knob/Wheel/Joystick 用自身
 * id（创建时唯一，去重永不塌缩）。
 */
val CanvasWidget.dedupKey: Pair<String, Long>
    get() = when (this) {
        is Action -> trigger?.dedupKey ?: ("text" to 0L)
        is Knob -> CanvasWidget.TYPE_KNOB to id
        is Wheel -> CanvasWidget.TYPE_WHEEL to id
        is Joystick -> CanvasWidget.TYPE_JOYSTICK to id
        is Taskbar -> CanvasWidget.TYPE_TASKBAR to 0L
        is Clipboard -> CanvasWidget.TYPE_CLIPBOARD to 0L
        // 文件夹（0.36.0）：允许多实例（不同模式/绑定可并存），按自身 id 去重
        is Folder -> CanvasWidget.TYPE_FOLDER to id
        // 磁贴板（0.42.0）：允许多实例（不同板可并存），按自身 id 去重
        is TileBoard -> CanvasWidget.TYPE_TILE_BOARD to id
    }

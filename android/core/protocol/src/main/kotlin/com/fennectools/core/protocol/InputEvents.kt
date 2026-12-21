package com.fennectools.core.protocol

/**
 * 语义输入事件（与传输方式无关）。
 * 特征层（触摸板/IME/快捷面板）只产出这些事件，永不直接依赖 core-bluetooth/core-protocol 传输细节
 * （方案文档 §4 耦合控制）。
 */
sealed class InputEvent {
    data class PointerMove(val dx: Int, val dy: Int) : InputEvent()
    data class PointerButton(val button: Int, val down: Boolean) : InputEvent()
    data class PointerScroll(val dx: Int, val dy: Int) : InputEvent()
    data class KeyPress(val hidUsage: Int, val down: Boolean, val mods: Int) : InputEvent()

    /** 媒体/consumer 动作经 HOTKEY 通道：代理模式由 PC 端映射表转为 VK_MEDIA_*，HID 模式走 Consumer Page。 */
    data class ConsumerAction(val presetId: Int) : InputEvent()
    data class TextInput(val text: String) : InputEvent()

    /** 文本页草稿写 PC 剪贴板（协议 v3 CLIPBOARD_APPLY_CONTENT，不注入 Ctrl+V）。 */
    data class ClipboardApplyContent(val text: String) : InputEvent()
    data class HotkeyTrigger(val presetId: Int) : InputEvent()

    /**
     * 自定义快捷键键序直传（协议 v1.1 HOTKEY_KEYS，0.7.0 起）：[steps] 每步=修饰键组合+主键，
     * PC 端逐步 TapKey 注入。mods 用 [ProtocolConsts.KeyMods]，vk 用 Windows 虚拟键码。
     */
    data class HotkeyKeys(val steps: List<HotkeyStep>) : InputEvent()

    /**
     * 手柄按键单次点按（协议 v1.3 GAMEPAD_TAP，0.21.0 起）：[button] 用 [ProtocolConsts.GamepadButton]
     * 枚举（1..16），PC 端合成 down→保持→up 注入虚拟手柄（ViGEm）。仅 caps.gamepad 为真时触发。
     */
    data class GamepadTap(val buttonId: Int) : InputEvent()

    /**
     * 手柄按键按住式按下/抬起（协议 v1.4 GAMEPAD_BTN，0.22.0 起）：区别于 [GamepadTap] 的合成
     * 单次点按，down/up 由发送端显式成对发出（摇杆按住语义）。仅 caps.gamepadBtn 为真时触发。
     */
    data class GamepadBtn(val buttonId: Int, val down: Boolean) : InputEvent()

    /**
     * 虚拟手柄左摇杆轴（协议 v1.5 GAMEPAD_AXIS，0.23.0 起）：**状态帧**（每帧携带完整当前
     * 状态，可安全合并/丢弃旧值）——x/y 为 XInput sThumbLX/LY 同语义（-32768..32767，0=居中，
     * 上推 y 为正）。仅 caps.gamepadAxis 为真时触发；发送侧 16ms 合并限频。
     */
    data class GamepadAxis(val x: Int, val y: Int) : InputEvent()

    /**
     * 任务栏动作（协议 v1.6 TASKBAR_ACTION，0.24.0 起）：[id] 原样回发快照条目 id（运行窗口
     * HWND / 固定项稳定 id），action 用 [ProtocolConsts.Taskbar.Action]（1=ACTIVATE 2=CLOSE
     * 3=LAUNCH）。仅 caps.taskbar 为真时触发。
     */
    data class TaskbarAction(val id: Long, val action: Int) : InputEvent()

    /**
     * 任务栏图标请求（协议 v1.6 TASKBAR_ICON_REQ，0.24.0 起）：PC 端回 TASKBAR_ICON 分帧 PNG；
     * [iconIdHex] 为 32 位小写 hex（缓存键）。仅 caps.taskbar 为真时触发。
     */
    data class TaskbarIconRequest(val iconIdHex: String) : InputEvent()

    /**
     * 磁贴点按（协议 v2.2 TILE_ACTION，0.42.0 起）：[boardId] 32 位小写 hex、[tileId] 板内 u16；
     * 动作目标与校验全在 PC，手机不传路径/URL/命令。仅 caps.tiles 为真时触发。
     */
    data class TileAction(val boardId: String, val tileId: Int) : InputEvent()

    /**
     * 磁贴图标请求（协议 v2.2 TILE_ICON_REQ，0.42.0 起）：PC 端回 TILE_ICON 分帧 PNG；
     * [iconIdHex] 为 32 位小写 hex（缓存键）。仅 caps.tiles 为真时触发。
     */
    data class TileIconRequest(val iconIdHex: String) : InputEvent()
}

/**
 * 快捷键单步：修饰键位掩码（KeyMods）+ 键码。
 * HOTKEY_KEYS 线上帧使用 Windows 虚拟键码（u8）；0.45.0 起自定义键本地模型另用保留
 * VK `0xE0–0xE4` 表示鼠标/滚轮步骤——发送前由上层拆分为 MOUSE_BUTTON/MOUSE_SCROLL，
 * 保留值不会进入 HOTKEY_KEYS 线上帧。
 */
data class HotkeyStep(val mods: Int, val vk: Int)

/** 能力位集合（HELLO.caps 的结构化表达），UI 按能力渲染禁用/隐藏，避免散落 if(mode==…) 分支。 */
data class Capabilities(
    val textInject: Boolean,
    val clipboard: Boolean,
    val macros: Boolean,
    val consumer: Boolean,
    val customKeys: Boolean = false, // v1.1 bit4：自定义快捷键键序直传（旧 PC 握手无此位 → 置 0）
    val attachment: Boolean = false, // v2.0 bit5：附件传输 MSG_FILE_*（旧 PC 握手无此位 → 置 0）
    val gamepad: Boolean = false, // v1.3 bit6：手柄注入（旧 PC 握手无此位/未装 ViGEmBus → 置 0）
    val gamepadBtn: Boolean = false, // v1.4 bit7：按住式手柄键（旧 PC 握手无此位 → 置 0）
    val gamepadAxis: Boolean = false, // v1.5 bit8：虚拟手柄摇杆轴（旧 PC 握手无此位 → 置 0）
    val taskbar: Boolean = false, // v1.6 bit9：任务栏镜像（静态位，旧 PC 握手无此位 → 置 0）
    val audio: Boolean = false, // v1.7 bit10：音频镜像（动态位，PC 端无 MF AAC 编码器 → 置 0）
    val clipboardImage: Boolean = false, // v1.8 bit11：剪贴板图片同步（静态位，旧 PC 握手无此位 → 置 0）
    val clipboardPaste: Boolean = false, // v1.9 bit12：手机→PC 快捷粘贴（静态位，旧 PC 握手无此位 → 置 0）
    val mic: Boolean = false, // v1.10 bit13：手机麦克风输入（动态位，PC 无 MF 解码器/无虚拟声卡 → 置 0）
    val folder: Boolean = false, // v1.11 bit14：PC 文件夹映射（静态位，旧 PC 握手无此位 → 置 0）
    val lan: Boolean = false, // v1.12 bit15：局域网 TCP 通道（静态位，旧端握手无此位 → 置 0）
    val chat: Boolean = false, // v2.0 bit16：文本消息/送达回执（静态位，旧 PC 握手无此位 → 置 0）
    val folderSync: Boolean = false, // v2.1 bit17：双向文件夹同步（静态位，旧 PC 握手无此位 → 置 0）
    val tiles: Boolean = false, // v2.2 bit18：画布磁贴板（静态位，旧 PC 握手无此位 → 置 0）
    val clipboardTables: Boolean = false, // v3.0 bit20：双剪贴板表（静态位，旧 PC 握手无此位 → 置 0）
) {
    fun toMask(): Int {
        var mask = 0
        if (textInject) mask = mask or ProtocolConsts.CapsBits.TEXT_INJECT
        if (clipboard) mask = mask or ProtocolConsts.CapsBits.CLIPBOARD
        if (macros) mask = mask or ProtocolConsts.CapsBits.MACROS
        if (consumer) mask = mask or ProtocolConsts.CapsBits.CONSUMER
        if (customKeys) mask = mask or ProtocolConsts.CapsBits.CUSTOM_KEYS
        if (attachment) mask = mask or ProtocolConsts.CapsBits.ATTACHMENT
        if (gamepad) mask = mask or ProtocolConsts.CapsBits.GAMEPAD
        if (gamepadBtn) mask = mask or ProtocolConsts.CapsBits.GAMEPAD_BTN
        if (gamepadAxis) mask = mask or ProtocolConsts.CapsBits.GAMEPAD_AXIS
        if (taskbar) mask = mask or ProtocolConsts.CapsBits.TASKBAR
        if (audio) mask = mask or ProtocolConsts.CapsBits.AUDIO
        if (clipboardImage) mask = mask or ProtocolConsts.CapsBits.CLIPBOARD_IMAGE
        if (clipboardPaste) mask = mask or ProtocolConsts.CapsBits.CLIPBOARD_PASTE
        if (mic) mask = mask or ProtocolConsts.CapsBits.MIC
        if (folder) mask = mask or ProtocolConsts.CapsBits.FOLDER
        if (lan) mask = mask or ProtocolConsts.CapsBits.LAN
        if (chat) mask = mask or ProtocolConsts.CapsBits.CHAT
        if (folderSync) mask = mask or ProtocolConsts.CapsBits.FOLDER_SYNC
        if (tiles) mask = mask or ProtocolConsts.CapsBits.TILES
        if (clipboardTables) mask = mask or ProtocolConsts.CapsBits.CLIPBOARD_TABLES
        return mask
    }

    companion object {
        fun fromMask(mask: Int) = Capabilities(
            textInject = mask and ProtocolConsts.CapsBits.TEXT_INJECT != 0,
            clipboard = mask and ProtocolConsts.CapsBits.CLIPBOARD != 0,
            macros = mask and ProtocolConsts.CapsBits.MACROS != 0,
            consumer = mask and ProtocolConsts.CapsBits.CONSUMER != 0,
            customKeys = mask and ProtocolConsts.CapsBits.CUSTOM_KEYS != 0,
            attachment = mask and ProtocolConsts.CapsBits.ATTACHMENT != 0,
            gamepad = mask and ProtocolConsts.CapsBits.GAMEPAD != 0,
            gamepadBtn = mask and ProtocolConsts.CapsBits.GAMEPAD_BTN != 0,
            gamepadAxis = mask and ProtocolConsts.CapsBits.GAMEPAD_AXIS != 0,
            taskbar = mask and ProtocolConsts.CapsBits.TASKBAR != 0,
            audio = mask and ProtocolConsts.CapsBits.AUDIO != 0,
            clipboardImage = mask and ProtocolConsts.CapsBits.CLIPBOARD_IMAGE != 0,
            clipboardPaste = mask and ProtocolConsts.CapsBits.CLIPBOARD_PASTE != 0,
            mic = mask and ProtocolConsts.CapsBits.MIC != 0,
            folder = mask and ProtocolConsts.CapsBits.FOLDER != 0,
            lan = mask and ProtocolConsts.CapsBits.LAN != 0,
            chat = mask and ProtocolConsts.CapsBits.CHAT != 0,
            folderSync = mask and ProtocolConsts.CapsBits.FOLDER_SYNC != 0,
            tiles = mask and ProtocolConsts.CapsBits.TILES != 0,
            clipboardTables = mask and ProtocolConsts.CapsBits.CLIPBOARD_TABLES != 0,
        )
    }
}

/**
 * 特征层唯一依赖的发送通道抽象；LinkInputChannel 与 HidChannel 是同一接口的两个实现。
 * 实现方负责把事件编码为消息（TEXT 按 UTF-8 码点边界分帧）。
 * send 为非阻塞调用（内部排队/合并），可安全在手势回调（受限挂起作用域）与主线程使用。
 */
interface InputChannel {
    val capabilities: Capabilities
    fun send(event: InputEvent)
}

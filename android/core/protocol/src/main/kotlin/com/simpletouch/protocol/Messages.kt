package com.simpletouch.protocol

sealed class StMessage {
    data class Hello(val version: Int, val caps: Int, val name: String) : StMessage()
    data object Ready : StMessage()
    data class MouseMove(val dx: Short, val dy: Short) : StMessage()
    data class MouseButton(val button: Int, val action: Int) : StMessage()
    data class MouseScroll(val dx: Byte, val dy: Byte) : StMessage()
    data class Key(val code: Int, val action: Int, val mods: Int) : StMessage()
    data class Text(val fin: Boolean, val data: ByteArray) : StMessage() {
        override fun equals(other: Any?): Boolean =
            other is Text && other.fin == fin && other.data.contentEquals(data)
        override fun hashCode(): Int = fin.hashCode() * 31 + data.contentHashCode()
    }
    data class Hotkey(val presetId: Int) : StMessage()

    /** 自定义快捷键键序直传（协议 v1.1/0.7.0）：1..8 步，每步 mods+vk。 */
    data class HotkeyKeys(val steps: List<HotkeyStep>) : StMessage()

    /** 手柄按键单次点按（协议 v1.3/0.21.0）：button 用 ProtocolConsts.GamepadButton（1..16）。 */
    data class GamepadTap(val buttonId: Int) : StMessage()

    /**
     * 手柄按键按住式按下/抬起（协议 v1.4/0.22.0）：区别于 GAMEPAD_TAP 的合成单次点按，
     * down/up 由发送端显式成对发出（摇杆按住语义）；button 用 ProtocolConsts.GamepadButton（1..16）。
     */
    data class GamepadBtn(val buttonId: Int, val down: Boolean) : StMessage()

    /**
     * 虚拟手柄左摇杆轴（协议 v1.5/0.23.0）：**状态帧**（每帧携带完整当前状态）——x/y 为
     * XInput sThumbLX/LY 同语义（-32768..32767，0=居中，上推 y 为正）；发送侧 16ms 合并限频。
     */
    data class GamepadAxis(val x: Int, val y: Int) : StMessage()
    data class ClipboardSet(val fin: Boolean, val data: ByteArray) : StMessage() {
        override fun equals(other: Any?): Boolean =
            other is ClipboardSet && other.fin == fin && other.data.contentEquals(data)
        override fun hashCode(): Int = fin.hashCode() * 31 + data.contentHashCode()
    }

    /** 文件互传消息族（协议 v1.2/0.8.0，docs/protocol.md §4 FILE_*）。tid=传输 id，发起方分配。 */
    data class FileOffer(val tid: Int, val name: String, val size: Long, val sha256: ByteArray) : StMessage() {
        override fun equals(other: Any?): Boolean =
            other is FileOffer && other.tid == tid && other.name == name &&
                other.size == size && other.sha256.contentEquals(sha256)
        override fun hashCode(): Int = tid * 31 + name.hashCode() * 31 + size.hashCode() + sha256.contentHashCode()
    }
    data class FileAccept(val tid: Int, val result: Int) : StMessage()
    data class FileData(val tid: Int, val data: ByteArray) : StMessage() {
        override fun equals(other: Any?): Boolean =
            other is FileData && other.tid == tid && other.data.contentEquals(data)
        override fun hashCode(): Int = tid * 31 + data.contentHashCode()
    }
    data class FileCancel(val tid: Int, val reason: Int) : StMessage()
    data class FileResult(val tid: Int, val result: Int) : StMessage()

    /**
     * 任务栏镜像消息族（协议 v1.6/0.24.0，docs/protocol.md §4 TASKBAR_*）。
     * PC→手机快照 + 手机→PC 动作 + 图标拉取（PC 是唯一快照/图标发送方）。
     */

    /** 任务栏条目：[id] 双语义（运行窗口=HWND u64；固定未运行项=PC 端 .lnk 稳定 id），手机原样回发。 */
    data class TaskbarApp(
        val id: Long,
        val state: Int, // ProtocolConsts.Taskbar.ItemState
        val iconId: String, // 32 位小写 hex（16 字节 MD5）
        val title: String,
    )

    /** 任务栏快照（0x27，PC→手机）：**全量快照语义**——接收方整体替换当前列表。 */
    data class TaskbarSync(val items: List<TaskbarApp>) : StMessage()

    /** 任务栏动作（0x28，手机→PC）：action 用 ProtocolConsts.Taskbar.Action（1=ACTIVATE 2=CLOSE 3=LAUNCH）。 */
    data class TaskbarAction(val id: Long, val action: Int) : StMessage()

    /** 图标请求（0x29，手机→PC）：PC 端回 TASKBAR_ICON 分帧 PNG；iconId 32 位小写 hex。 */
    data class TaskbarIconRequest(val iconId: String) : StMessage()

    /** 图标数据（0x2A，PC→手机）：flags bit0=FIN（同 TEXT 风格），按 iconId 分组累积至 FIN。 */
    data class TaskbarIcon(val iconId: String, val fin: Boolean, val data: ByteArray) : StMessage() {
        override fun equals(other: Any?): Boolean =
            other is TaskbarIcon && other.iconId == iconId && other.fin == fin && other.data.contentEquals(data)
        override fun hashCode(): Int = iconId.hashCode() * 31 + fin.hashCode() * 31 + data.contentHashCode()
    }

    /**
     * 音频镜像消息族（协议 v1.7/0.26.0，docs/protocol.md §4 AUDIO_*）。
     * PC→手机 AAC 连续流 + 手机→PC 启停请求与状态回报（PC 是唯一数据发送方，手机以 REQ 控制启停）。
     */

    /** 音频镜像启停请求（0x36，手机→PC）：on=1 开启 / 0 关闭。 */
    data class AudioReq(val on: Boolean) : StMessage()

    /**
     * 音频流参数通告（0x37，PC→手机）：PC 收到 AUDIO_REQ(1) 后先发本帧再持续 AUDIO_DATA。
     * [codec] 用 [ProtocolConsts.Audio]（1=AAC-LC）；[asc] 为 AudioSpecificConfig（≤5B，
     * 作 MediaCodec 解码器 csd-0）；[bitrateKbps] 仅用于展示。
     */
    data class AudioCfg(
        val codec: Int,
        val sampleRate: Int,
        val channels: Int,
        val bitrateKbps: Int,
        val asc: ByteArray,
    ) : StMessage() {
        override fun equals(other: Any?): Boolean =
            other is AudioCfg && other.codec == codec && other.sampleRate == sampleRate &&
                other.channels == channels && other.bitrateKbps == bitrateKbps && other.asc.contentEquals(asc)
        override fun hashCode(): Int =
            codec * 31 + sampleRate * 31 + channels * 31 + bitrateKbps * 31 + asc.contentHashCode()
    }

    /** AAC 音频帧（0x38，PC→手机）：连续流（flags 保留恒 0，无 FIN 语义），一帧=1024 样本。 */
    data class AudioData(val data: ByteArray) : StMessage() {
        override fun equals(other: Any?): Boolean =
            other is AudioData && other.data.contentEquals(data)
        override fun hashCode(): Int = data.contentHashCode()
    }

    /** 播放缓冲状态回报（0x39，手机→PC）：每秒一次，仅诊断（PC 端记日志不参与流控）。 */
    data class AudioStat(val bufferedMs: Int, val underrunCount: Int, val droppedFrames: Int) : StMessage()

    /** 音频流结束（0x3A，PC→手机）：reason 用 ProtocolConsts.Audio.StopReason（1=正常 2=失败 3=挂起）。 */
    data class AudioStop(val reason: Int) : StMessage()

    /** 手机麦克风启停请求（0x3F，手机→PC，协议 v1.10/0.33.0）：on=1 开启 / 0 关闭。 */
    data class MicReq(val on: Boolean) : StMessage()

    /**
     * 麦克风流参数通告（0x42，手机→PC）：手机启动编码器后、首帧 MIC_DATA 前发送。
     * [codec] 用 [ProtocolConsts.Mic]（1=AAC-LC）；[asc] 为编码器产出的 AudioSpecificConfig
     * （≤5B，48k mono=11 88），PC 作 MF 解码器 MF_MT_USER_DATA 尾部；[bitrateKbps] 仅展示。
     */
    data class MicCfg(
        val codec: Int,
        val sampleRate: Int,
        val channels: Int,
        val bitrateKbps: Int,
        val asc: ByteArray,
    ) : StMessage() {
        override fun equals(other: Any?): Boolean =
            other is MicCfg && other.codec == codec && other.sampleRate == sampleRate &&
                other.channels == channels && other.bitrateKbps == bitrateKbps && other.asc.contentEquals(asc)
        override fun hashCode(): Int =
            codec * 31 + sampleRate * 31 + channels * 31 + bitrateKbps * 31 + asc.contentHashCode()
    }

    /** AAC 麦克风帧（0x43，手机→PC）：连续流（flags 保留恒 0），一帧=1024 样本。 */
    data class MicData(val data: ByteArray) : StMessage() {
        override fun equals(other: Any?): Boolean =
            other is MicData && other.data.contentEquals(data)
        override fun hashCode(): Int = data.contentHashCode()
    }

    /** PC 渲染侧状态回报（0x44，PC→手机）：每秒一次，仅诊断（手机 UI 展示，不参与流控）。 */
    data class MicStat(val bufferedMs: Int, val underrunCount: Int, val droppedFrames: Int) : StMessage()

    /** 麦克风流结束（0x45，PC→手机）：reason 用 ProtocolConsts.Mic.StopReason（1=正常 2=失败 3=挂起 4=端点冲突）。 */
    data class MicStop(val reason: Int) : StMessage()

    /**
     * PC 文件夹映射消息族（协议 v1.11/0.36.0，docs/protocol.md §4 FOLDER_*）。
     * PC 端是唯一目录配置/数据源；手机端只读浏览/打开/下载/预览。
     */

    /** 共享文件夹快照条目：[id] 32 位小写 hex（MD5(规范化小写完整路径) 前 16B）；[itemCount] 可见直接子项数。 */
    data class FolderRoot(
        val id: String,
        val available: Boolean,
        val name: String,
        val path: String,
        val itemCount: Int,
    )

    /** 共享文件夹快照（0x46，PC→手机）：**全量替换语义**；空列表也会发送。 */
    data class FolderSync(val roots: List<FolderRoot>) : StMessage()

    /** 目录列表请求（0x47，手机→PC）：path 为 root 内相对路径（"/" 分隔，空=root）。 */
    data class FolderListRequest(
        val reqId: Int,
        val rootId: String,
        val startIndex: Int,
        val path: String,
    ) : StMessage()

    /** 目录条目：[flags] 见 ProtocolConsts.Folder.ENTRY_FLAG_*；[thumbId] 无缩略图时全 0。 */
    data class FolderEntry(
        val name: String,
        val flags: Int,
        val size: Long,
        val mtimeSec: Long,
        val thumbId: String,
    )

    /** 目录列表（0x48，PC→手机）：total 为可显示条目总数（>5000 截断，flags bit0=TRUNCATED）。 */
    data class FolderList(
        val reqId: Int,
        val rootId: String,
        val startIndex: Int,
        val total: Int,
        val result: Int,
        val flags: Int,
        val entries: List<FolderEntry>,
    ) : StMessage()

    /** 文件/文件夹动作（0x49，手机→PC）：action 用 ProtocolConsts.Folder.Action（1..4）。 */
    data class FolderAction(
        val reqId: Int,
        val rootId: String,
        val action: Int,
        val path: String,
    ) : StMessage()

    /** 动作结果回执（0x4A，PC→手机）：result 用 ProtocolConsts.Folder.Result（0..6）。 */
    data class FolderResult(val reqId: Int, val action: Int, val result: Int) : StMessage()

    /** 缩略图请求（0x4B，手机→PC）：thumbId 32 位小写 hex。 */
    data class FolderThumbRequest(val thumbId: String) : StMessage()

    /** 缩略图数据（0x4C，PC→手机）：PNG 分帧，flags bit0=FIN。 */
    data class FolderThumb(val thumbId: String, val fin: Boolean, val data: ByteArray) : StMessage() {
        override fun equals(other: Any?): Boolean =
            other is FolderThumb && other.thumbId == thumbId && other.fin == fin && other.data.contentEquals(data)

        override fun hashCode(): Int = thumbId.hashCode() * 31 + fin.hashCode() * 31 + data.contentHashCode()
    }

    /** 预览请求（0x4D，手机→PC）：kind 用 ProtocolConsts.Folder.PreviewKind（1=IMAGE 2=TEXT）。 */
    data class FolderPreviewRequest(
        val reqId: Int,
        val rootId: String,
        val kind: Int,
        val path: String,
    ) : StMessage()

    /**
     * 预览内容（0x4E，PC→手机）：IMAGE=JPEG、TEXT=UTF-8；total=完整字节数；
     * flags bit0=FIN、bit1=TRUNCATED（仅末帧）。
     */
    data class FolderPreview(
        val reqId: Int,
        val kind: Int,
        val total: Int,
        val fin: Boolean,
        val truncated: Boolean,
        val data: ByteArray,
    ) : StMessage() {
        override fun equals(other: Any?): Boolean =
            other is FolderPreview && other.reqId == reqId && other.kind == kind &&
                other.total == total && other.fin == fin && other.truncated == truncated &&
                other.data.contentEquals(data)

        override fun hashCode(): Int =
            reqId * 31 + kind * 31 + total * 31 + fin.hashCode() * 31 + truncated.hashCode() * 31 +
                data.contentHashCode()
    }

    /**
     * 剪贴板图片（0x3B，PC→手机，协议 v1.8/0.30.0）：[id:u32][total:u32][flags:u8][data]。
     * id 会话内自增；total=PNG 完整字节数（1..4MiB）；flags bit0=FIN。同一 id 的分帧不交错，
     * 新 id 到达即丢弃未完成旧 id（latest-wins）。
     */
    data class ClipboardImage(val id: Int, val total: Int, val fin: Boolean, val data: ByteArray) : StMessage() {
        override fun equals(other: Any?): Boolean =
            other is ClipboardImage && other.id == id && other.total == total &&
                other.fin == fin && other.data.contentEquals(data)
        override fun hashCode(): Int = id * 31 + total * 31 + fin.hashCode() * 31 + data.contentHashCode()
    }

    /** 图片同步结果回报（0x3C，手机→PC）：result 用 ProtocolConsts.ClipboardImage.Result（0..4）。 */
    data class ClipboardImageAck(val id: Int, val result: Int) : StMessage()

    /**
     * 快捷粘贴（0x3D，手机→PC，协议 v1.9/0.31.0）：[id:u32][kind:u8][total:u32][flags:u8][data]。
     * kind 用 ProtocolConsts.ClipboardPaste（1=文本 UTF-8 / 2=图片 PNG）；total=完整字节数；
     * flags bit0=FIN。同一 id 的分帧顺序发送，不与其他 id 交错。
     */
    data class ClipboardPaste(
        val id: Int,
        val kind: Int,
        val total: Int,
        val fin: Boolean,
        val data: ByteArray,
    ) : StMessage() {
        override fun equals(other: Any?): Boolean =
            other is ClipboardPaste && other.id == id && other.kind == kind &&
                other.total == total && other.fin == fin && other.data.contentEquals(data)
        override fun hashCode(): Int =
            id * 31 + kind * 31 + total * 31 + fin.hashCode() * 31 + data.contentHashCode()
    }

    /** 快捷粘贴结果回报（0x3E，PC→手机）：result 用 ProtocolConsts.ClipboardPaste.Result（0..4）。 */
    data class ClipboardPasteAck(val id: Int, val result: Int) : StMessage()

    /**
     * 局域网端点（0x51，PC→手机，协议 v1.12/0.37.0）：[flags][port:u16][pcId:16B][nameLen][name]
     * [addrCount][ipv4 4B × n]。pcId 用 32 位小写 hex；addresses 用点分 IPv4；
     * flags 见 ProtocolConsts.Lan.FLAG_*（LISTENING/PAIRING_ENABLED）。
     */
    data class LanInfo(
        val flags: Int,
        val port: Int,
        val pcId: String,
        val name: String,
        val addresses: List<String>,
    ) : StMessage()

    /** 局域网端点刷新请求（0x52，手机→PC）：空载荷。 */
    data object LanInfoRequest : StMessage()

    data class Ping(val timestamp: Long) : StMessage()
    data class Pong(val timestamp: Long) : StMessage()
    data class Bye(val reason: Int) : StMessage()

    /** 兼容规则：未知 type 解码为 Unknown，由调用方丢弃（保留便于日志）。 */
    data class Unknown(val type: Int, val payload: ByteArray) : StMessage() {
        override fun equals(other: Any?): Boolean =
            other is Unknown && other.type == type && other.payload.contentEquals(payload)
        override fun hashCode(): Int = type * 31 + payload.contentHashCode()
    }
}

data class ParsedFrame(val seq: Int, val message: StMessage)

/** 协议级错误（载荷非法/超限），区别于传输层 IO 异常。 */
class ProtocolException(message: String) : java.io.IOException(message)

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

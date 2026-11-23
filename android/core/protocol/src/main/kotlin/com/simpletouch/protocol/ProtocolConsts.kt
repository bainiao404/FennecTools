package com.simpletouch.protocol

/** 协议常量，与 docs/protocol.md v1（修订至 v1.8）对应。 */
object ProtocolConsts {
    const val PROTOCOL_VERSION = 1
    const val MAX_PAYLOAD = 4096
    const val FRAME_HEADER_SIZE = 4 // len:u16 + type:u8 + seq:u8

    const val RFCOMM_SERVICE_NAME = "SimpleTouch"
    const val RFCOMM_SERVICE_UUID = "8b6d7c1a-2f4e-4c9b-9a3d-5e1f0a2b3c4d"

    object MsgType {
        const val HELLO = 0x01
        const val READY = 0x02
        const val MOUSE_MOVE = 0x10
        const val MOUSE_BUTTON = 0x11
        const val MOUSE_SCROLL = 0x12
        const val KEY = 0x20
        const val TEXT = 0x21
        const val HOTKEY = 0x22
        const val HOTKEY_KEYS = 0x23
        const val GAMEPAD_TAP = 0x24
        const val GAMEPAD_BTN = 0x25
        const val GAMEPAD_AXIS = 0x26
        const val TASKBAR_SYNC = 0x27
        const val TASKBAR_ACTION = 0x28
        const val TASKBAR_ICON_REQ = 0x29
        const val TASKBAR_ICON = 0x2A
        const val CLIPBOARD_SET = 0x30
        const val FILE_OFFER = 0x31
        const val FILE_ACCEPT = 0x32
        const val FILE_DATA = 0x33
        const val FILE_CANCEL = 0x34
        const val FILE_RESULT = 0x35
        const val AUDIO_REQ = 0x36
        const val AUDIO_CFG = 0x37
        const val AUDIO_DATA = 0x38
        const val AUDIO_STAT = 0x39
        const val AUDIO_STOP = 0x3A
        const val CLIPBOARD_IMAGE = 0x3B
        const val CLIPBOARD_IMAGE_ACK = 0x3C
        const val PING = 0x40
        const val PONG = 0x41
        const val BYE = 0x50
    }

    object MouseButton {
        const val LEFT = 0
        const val RIGHT = 1
        const val MIDDLE = 2
    }

    object PressAction {
        const val DOWN = 0
        const val UP = 1
    }

    object KeyMods {
        const val CTRL = 0x01
        const val SHIFT = 0x02
        const val ALT = 0x04
        const val META = 0x08
    }

    object ByeReason {
        const val NORMAL = 0
        const val APP_CLOSING = 1
        const val SESSION_REPLACED = 2
        const val VERSION_MISMATCH = 3
        const val PROTOCOL_ERROR = 4
    }

    object CapsBits {
        const val TEXT_INJECT = 0x01
        const val CLIPBOARD = 0x02
        const val MACROS = 0x04
        const val CONSUMER = 0x08
        const val CUSTOM_KEYS = 0x10
        const val FILE = 0x20
        const val GAMEPAD = 0x40
        const val GAMEPAD_BTN = 0x80
        const val GAMEPAD_AXIS = 0x100
        const val TASKBAR = 0x200
        const val AUDIO = 0x400
        const val CLIPBOARD_IMAGE = 0x800
    }

    /**
     * CLIPBOARD_IMAGE (0x3B) / CLIPBOARD_IMAGE_ACK (0x3C) 剪贴板图片同步常量
     * （协议 v1.8/0.30.0，docs/protocol.md §4）：PNG 单张上限 4 MiB，单帧数据 4087B。
     */
    object ClipboardImage {
        /** PNG 完整字节数上限（total 越界即接收方丢弃该 id 回 ACK 2）。 */
        const val MAX_TOTAL_BYTES = 4 * 1024 * 1024

        /** 单帧 data 上限（payload 4096 − id 4B − total 4B − flags 1B）。 */
        const val MAX_CHUNK_DATA_BYTES = MAX_PAYLOAD - 4 - 4 - 1

        /** ACK 结果码（PC 端映射为推送记录状态）。 */
        object Result {
            const val OK = 0
            const val DECODE_FAILED = 1
            const val DROPPED = 2
            const val SUPERSEDED = 3
            const val DISABLED = 4
        }
    }

    /** FILE_* (0x31–0x35) 文件互传常量（协议 v1.2/0.8.0）。 */
    object FileTransfer {
        /** 文件名 UTF-8 字节数上限（FILE_OFFER nameLen:u8）。 */
        const val MAX_NAME_BYTES = 255

        /** 单帧文件数据上限（payload 4096 − tid 1 字节）。 */
        const val MAX_CHUNK_DATA_BYTES = MAX_PAYLOAD - 1

        /** SHA-256 摘要字节数。 */
        const val SHA256_BYTES = 32

        object AcceptResult {
            const val ACCEPTED = 0
            const val DECLINED = 1
            const val BUSY = 2
        }

        object ResultCode {
            const val OK = 0
            const val HASH_MISMATCH = 1
            const val SIZE_MISMATCH = 2
            const val IO_ERROR = 3
        }

        object CancelReason {
            const val USER_CANCEL = 0
            const val SOURCE_ERROR = 1
            const val RECEIVER_ERROR = 2
            const val TIMEOUT = 3
        }
    }

    /** HOTKEY_KEYS (0x23) 键序步数上限（协议 v1.1；0 或 >MAX_STEPS 为协议错误）。 */
    object HotkeyKeys {
        const val MAX_STEPS = 8
    }

    /**
     * AUDIO_* (0x36–0x3A) 音频镜像常量（协议 v1.7/0.26.0，docs/protocol.md §4）。
     * PC 端 WASAPI loopback 采集→AAC-LC 编码→推送；手机端 MediaCodec 解码→AudioTrack 播放。
     */
    object Audio {
        /** 编码器枚举：AAC-LC（当前唯一；0 与未收录值为协议错误）。 */
        const val CODEC_AAC_LC = 1

        /** 单帧音频数据上限（payload 4096 − flags 1B）。 */
        const val MAX_DATA_BYTES = MAX_PAYLOAD - 1

        /** ASC（AudioSpecificConfig）字节数上限（AAC-LC 立体声典型 2B）。 */
        const val MAX_ASC_BYTES = 5

        object StopReason {
            const val NORMAL = 1
            const val FAILED = 2
            const val SUSPENDED = 3
        }
    }

    /**
     * TASKBAR_* (0x27–0x2A) 任务栏镜像常量（协议 v1.6/0.24.0，docs/protocol.md §4）。
     * iconId = MD5(小写规范化 exe 路径或 AUMID) 16 字节，双端以 32 位小写 hex 作缓存键。
     */
    object Taskbar {
        /** 快照条目数上限（SYNC count >MAX_ITEMS 为协议错误）。 */
        const val MAX_ITEMS = 32

        /** iconId 字节数（16B=MD5）。 */
        const val ICON_ID_BYTES = 16

        /** 标题 UTF-8 字节数上限（发送端按码点边界截断）。 */
        const val TITLE_MAX_BYTES = 60

        /** 单帧图标数据上限（payload 4096 − iconId 16B − flags 1B）。 */
        const val MAX_CHUNK_DATA_BYTES = MAX_PAYLOAD - ICON_ID_BYTES - 1

        object ItemState {
            const val NORMAL = 0
            const val MINIMIZED = 1
            const val FOREGROUND = 2
            const val PINNED_NOT_RUNNING = 3
        }

        object Action {
            const val ACTIVATE = 1
            const val CLOSE = 2
            const val LAUNCH = 3

            /** 值域校验（越界即协议错误）。 */
            fun isValid(action: Int): Boolean = action in ACTIVATE..LAUNCH
        }

        /** 条目状态值域校验。 */
        fun isValidState(state: Int): Boolean = state in ItemState.NORMAL..ItemState.PINNED_NOT_RUNNING
    }

    /**
     * GAMEPAD_TAP (0x24) 手柄按键枚举表（协议 v1.3/0.21.0，docs/protocol.md §4）。
     * 值域 1..16（0x01–0x10）；越界双端解码均按协议错误处理；0x11–0xFF 预留（含 GUIDE）。
     */
    object GamepadButton {
        const val MIN = 0x01
        const val MAX = 0x10

        const val A = 0x01
        const val B = 0x02
        const val X = 0x03
        const val Y = 0x04
        const val LB = 0x05
        const val RB = 0x06
        const val BACK = 0x07
        const val START = 0x08
        const val LS = 0x09
        const val RS = 0x0A
        const val LT = 0x0B
        const val RT = 0x0C
        const val DPAD_UP = 0x0D
        const val DPAD_DOWN = 0x0E
        const val DPAD_LEFT = 0x0F
        const val DPAD_RIGHT = 0x10

        /** 值域校验（编码与解码共用；越界即协议错误）。 */
        fun isValid(button: Int): Boolean = button in MIN..MAX
    }

    /**
     * HOTKEY presetId 枚举表（docs/protocol.md §4 HOTKEY，M2 定稿）。
     * 0x0010–0x00FF 预留给 PC 映射表自定义；未收录值 PC 端忽略（兼容规则）。
     */
    object HotkeyPreset {
        const val VOLUME_UP = 0x0001
        const val VOLUME_DOWN = 0x0002
        const val VOLUME_MUTE = 0x0003
        const val PLAY_PAUSE = 0x0004
        const val MEDIA_PREV = 0x0005
        const val MEDIA_NEXT = 0x0006
        const val PAGE_UP = 0x0007
        const val PAGE_DOWN = 0x0008
        const val F5 = 0x0009
        const val ESC = 0x000A
        const val WIN_D = 0x000B
    }
}

package com.fennectools.core.protocol

/** 协议常量，与 docs/protocol.md v3.0 对应。 */
object ProtocolConsts {
    const val PROTOCOL_VERSION = 3
    const val MAX_PAYLOAD = 4096
    const val FRAME_HEADER_SIZE = 4 // len:u16 + type:u8 + seq:u8

    const val RFCOMM_SERVICE_NAME = "FennecTools"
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
        // 0x31–0x35：v1 FILE_* 退役，永久保留，不得复用。
        const val AUDIO_REQ = 0x36
        const val AUDIO_CFG = 0x37
        const val AUDIO_DATA = 0x38
        const val AUDIO_STAT = 0x39
        const val AUDIO_STOP = 0x3A
        const val CLIPBOARD_IMAGE = 0x3B
        const val CLIPBOARD_IMAGE_ACK = 0x3C
        const val CLIPBOARD_PASTE = 0x3D
        const val CLIPBOARD_PASTE_ACK = 0x3E
        // 0x3F + 0x42–0x45：MIC_*（0x40/0x41 已被 PING/PONG 占用，见协议 §4 修订说明）
        const val MIC_REQ = 0x3F
        const val MIC_CFG = 0x42
        const val MIC_DATA = 0x43
        const val MIC_STAT = 0x44
        const val MIC_STOP = 0x45
        // 0x46–0x4E：FOLDER_* PC 文件夹映射（协议 v1.11/0.36.0）
        const val FOLDER_SYNC = 0x46
        const val FOLDER_LIST_REQ = 0x47
        const val FOLDER_LIST = 0x48
        const val FOLDER_ACTION = 0x49
        const val FOLDER_RESULT = 0x4A
        const val FOLDER_THUMB_REQ = 0x4B
        const val FOLDER_THUMB = 0x4C
        const val FOLDER_PREVIEW_REQ = 0x4D
        const val FOLDER_PREVIEW = 0x4E
        const val PING = 0x40
        const val PONG = 0x41
        const val BYE = 0x50
        const val LAN_INFO = 0x51
        const val LAN_INFO_REQ = 0x52
        // 0x60–0x67：消息中心 MSG_*（协议 v2.0/0.40.0）
        const val MSG_TEXT = 0x60
        const val MSG_DELIVERED = 0x61
        const val MSG_FILE_OFFER = 0x62
        const val MSG_FILE_ACCEPT = 0x63
        const val MSG_FILE_DATA = 0x64
        const val MSG_FILE_CANCEL = 0x65
        const val MSG_FILE_RESULT = 0x66
        const val MSG_TYPING = 0x67
        // 0x68–0x78：双向文件夹同步 SYNC_*（协议 v2.1/0.41.0）
        const val SYNC_CHANGED = 0x68
        const val SYNC_BEGIN = 0x69
        const val SYNC_BEGIN_ACK = 0x6A
        const val SYNC_MANIFEST = 0x6B
        const val SYNC_HASH_REQ = 0x6C
        const val SYNC_HASH = 0x6D
        const val SYNC_MKDIR = 0x6E
        const val SYNC_DELETE = 0x6F
        const val SYNC_OP_RESULT = 0x70
        const val SYNC_PULL_REQ = 0x71
        const val SYNC_PULL_BEGIN = 0x72
        const val SYNC_PUSH_BEGIN = 0x73
        const val SYNC_FILE_ACCEPT = 0x74
        const val SYNC_FILE_DATA = 0x75
        const val SYNC_FILE_RESULT = 0x76
        const val SYNC_END = 0x77
        const val SYNC_CANCEL = 0x78
        // 0x79–0x7D：画布磁贴板 TILE_*（协议 v2.2/0.42.0）
        const val TILE_SYNC = 0x79
        const val TILE_ACTION = 0x7A
        const val TILE_RESULT = 0x7B
        const val TILE_ICON_REQ = 0x7C
        const val TILE_ICON = 0x7D
        // 0x80–0x8E：双剪贴板表 CLIPBOARD_*（协议 v3.0）；0x7E/0x7F 保留，
        // v3 起旧的 CLIPBOARD_SET/IMAGE/PASTE 家族退役。
        const val CLIPBOARD_TABLE_SNAPSHOT = 0x80
        const val CLIPBOARD_TABLE_DELTA = 0x81
        const val CLIPBOARD_TABLE_ITEM_REQ = 0x82
        const val CLIPBOARD_TABLE_ITEM = 0x83
        const val CLIPBOARD_TABLE_ITEM_ACK = 0x84
        const val CLIPBOARD_TABLE_OP = 0x85
        const val CLIPBOARD_TABLE_RESULT = 0x86
        const val CLIPBOARD_PASTE_BY_ENTRY = 0x87
        const val CLIPBOARD_PASTE_RESULT = 0x88
        const val CLIPBOARD_APPLY_ENTRY = 0x89
        const val CLIPBOARD_APPLY_RESULT = 0x8A
        const val CLIPBOARD_APPLY_CONTENT = 0x8B
        const val CLIPBOARD_CONTENT_RESULT = 0x8C
        const val CLIPBOARD_TABLE_IMPORT = 0x8D
        const val CLIPBOARD_TABLE_IMPORT_RESULT = 0x8E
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
        const val TRANSPORT_SWITCH = 5
    }

    object CapsBits {
        const val TEXT_INJECT = 0x01
        const val CLIPBOARD = 0x02
        const val MACROS = 0x04
        const val CONSUMER = 0x08
        const val CUSTOM_KEYS = 0x10
        const val ATTACHMENT = 0x20 // MSG_FILE_*（聊天附件 + 共享文件夹下载）
        const val GAMEPAD = 0x40
        const val GAMEPAD_BTN = 0x80
        const val GAMEPAD_AXIS = 0x100
        const val TASKBAR = 0x200
        const val AUDIO = 0x400
        const val CLIPBOARD_IMAGE = 0x800
        const val CLIPBOARD_PASTE = 0x1000
        const val MIC = 0x2000
        const val FOLDER = 0x4000
        const val LAN = 0x8000
        const val CHAT = 0x10000 // MSG_TEXT / MSG_DELIVERED + 聊天 UI
        const val FOLDER_SYNC = 0x20000 // 双向文件夹同步（SYNC_* 0x68–0x78）
        const val TILES = 0x40000 // 画布磁贴板（TILE_* 0x79–0x7D，静态位）
        const val CLIPBOARD_TABLES = 0x100000 // 双剪贴板表（CLIPBOARD_* 0x80–0x8E，静态位）
    }


    /**
     * 局域网 TCP 通道常量（协议 v1.12/0.37.0，docs/protocol.md §1.1/§1.2/§4）。
     * PC = TCP Server（47821），Android = TCP Client；UDP 主动发现 47820。
     */
    object Lan {
        const val TCP_PORT = 47821
        const val DISCOVERY_PORT = 47820
        const val PC_ID_BYTES = 16
        const val DEVICE_ID_BYTES = 16
        const val MAX_NAME_BYTES = 64
        const val MAX_ADDRESSES = 4
        const val FLAG_LISTENING = 0x01
        const val FLAG_PAIRING_ENABLED = 0x02
        const val FLAG_CLIENT_KNOWN = 0x04
        const val DISCOVERY_FLAGS_MASK = 0x07
        const val DISCOVERY_VERSION = 1

        const val INFO_MAGIC = "STL1"
        const val ERROR_MAGIC = "STL0"
        const val DISCOVERY_MAGIC = "STD1"
        const val PREFACE_VERSION = 1
        const val PAIRING_PBKDF2_ITERATIONS = 120000
        const val MODE_TOKEN = 1
        const val MODE_PAIRING = 2

        object AuthError {
            const val AUTH_FAILED = 1
            const val PAIRING_DISABLED = 2
            const val RATE_LIMITED = 3
            const val BUSY = 4
            const val PROTOCOL = 5
        }

        object DiscoveryType {
            const val QUERY = 1
            const val REPLY = 2
        }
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

    /**
     * CLIPBOARD_PASTE (0x3D) / CLIPBOARD_PASTE_ACK (0x3E) 手机→PC 快捷粘贴常量
     * （协议 v1.9/0.31.0，docs/protocol.md §4）：文本上限 512 KiB、图片 PNG 上限 4 MiB，单帧数据 4086B。
     */
    object ClipboardPaste {
        /** kind：文本（UTF-8，必须按码点边界分帧）。 */
        const val KIND_TEXT = 1

        /** kind：图片（PNG 原始字节）。 */
        const val KIND_IMAGE = 2

        /** 文本完整字节数上限（512 KiB）。 */
        const val MAX_TEXT_BYTES = 512 * 1024

        /** 图片 PNG 完整字节数上限（4 MiB，与 CLIPBOARD_IMAGE 同）。 */
        const val MAX_IMAGE_BYTES = 4 * 1024 * 1024

        /** 单帧 data 上限（payload 4096 − id 4B − kind 1B − total 4B − flags 1B）。 */
        const val MAX_CHUNK_DATA_BYTES = MAX_PAYLOAD - 4 - 1 - 4 - 1

        /** kind 值域校验（编码与解码共用；越界即协议错误）。 */
        fun isValidKind(kind: Int): Boolean = kind in KIND_TEXT..KIND_IMAGE

        /** 按 kind 取 total 上限（调用方须先校验 kind 合法）。 */
        fun maxTotalFor(kind: Int): Int = if (kind == KIND_TEXT) MAX_TEXT_BYTES else MAX_IMAGE_BYTES

        /** ACK 结果码（手机端映射为 Toast/日志）。 */
        object Result {
            const val OK = 0
            const val WRITE_FAILED = 1
            const val DROPPED = 2
            const val DECODE_FAILED = 3
            const val SUPERSEDED = 4

            fun isValid(result: Int): Boolean = result in OK..SUPERSEDED
        }
    }

    /**
     * CLIPBOARD_* 双表常量（协议 v3.0）：PC 表与安卓表互相独立、永不合并；两端各自完整缓存
     * 两张表，源设备拥有唯一写权限。消息族 0x80–0x8E。
     */
    object ClipboardTable {
        const val TABLE_PC = 0
        const val TABLE_ANDROID = 1

        const val KIND_TEXT = 1
        const val KIND_IMAGE = 2

        const val MAX_ENTRIES = 100
        const val MAX_ENTRIES_PER_SNAPSHOT = 16
        const val MAX_PINNED = 20
        const val MAX_PREVIEW_BYTES = 180
        const val MAX_TEXT_BYTES = 512 * 1024
        const val MAX_IMAGE_BYTES = 4 * 1024 * 1024
        const val MAX_TABLE_BYTES = 128 * 1024 * 1024

        const val ENTRY_FLAG_PINNED = 0x01
        const val ITEM_FLAG_FIN = 0x01
        const val ITEM_FLAG_ERROR = 0x02
        const val PASTE_FLAG_COPY_ONLY = 0x01
        const val IMPORT_FLAG_FIN = 0x01

        const val SNAPSHOT_HEADER_BYTES = 1 + 8 + 2 + 2 + 1 // 14
        const val ENTRY_HEADER_BYTES = 8 + 1 + 1 + 8 + 4 + 2 + 2 + 32 + 2 // 60
        const val DELTA_HEADER_BYTES = 1 + 8 + 1 + 8 // 18
        const val ITEM_HEADER_BYTES = 4 + 1 + 8 + 1 + 4 + 32 + 1 // 51
        const val ITEM_CHUNK_DATA_BYTES = MAX_PAYLOAD - ITEM_HEADER_BYTES // 4045
        const val IMPORT_HEADER_BYTES = 4 + 1 + 8 + 4 + 32 + 1 // 50
        const val IMPORT_CHUNK_DATA_BYTES = MAX_PAYLOAD - IMPORT_HEADER_BYTES // 4046
        const val APPLY_HEADER_BYTES = 4 + 1 + 4 + 1 // 10
        const val APPLY_CHUNK_DATA_BYTES = MAX_PAYLOAD - APPLY_HEADER_BYTES // 4086

        fun isValidTable(table: Int): Boolean = table == TABLE_PC || table == TABLE_ANDROID

        fun isValidKind(kind: Int): Boolean = kind in KIND_TEXT..KIND_IMAGE

        fun maxTotalFor(kind: Int): Int =
            if (kind == KIND_TEXT) MAX_TEXT_BYTES else MAX_IMAGE_BYTES

        object DeltaAction {
            const val ADD = 1
            const val UPDATE = 2
            const val PIN = 3
            const val UNPIN = 4
            const val REMOVE = 5
            const val CLEAR = 6
            const val TRIM = 7
            const val RESET = 8

            fun isValid(action: Int): Boolean = action in ADD..RESET

            fun hasMetadata(action: Int): Boolean = action in ADD..UNPIN
        }

        object OpAction {
            const val PIN = 1
            const val UNPIN = 2
            const val REMOVE = 3
            const val CLEAR = 4
            const val SYNC_REQ = 5

            fun isValid(action: Int): Boolean = action in PIN..SYNC_REQ
        }

        object Result {
            const val OK = 0
            const val NOT_FOUND = 1
            const val DENIED = 2
            const val BUSY = 3
            const val TOO_LARGE = 4
            const val STALE_REVISION = 5
            const val UNSUPPORTED = 6
            const val DECODE_FAILED = 7
            const val SUPERSEDED = 8
            const val DISABLED = 9

            fun isValid(result: Int): Boolean = result in OK..DISABLED
        }
    }

    /**
     * FOLDER_* (0x46–0x4E) PC 文件夹映射常量（协议 v1.11/0.36.0，docs/protocol.md §4）。
     * PC 端是唯一目录配置与数据源；手机端只读浏览/打开/下载/预览。
     */
    object Folder {
        const val ROOT_ID_BYTES = 16
        const val THUMB_ID_BYTES = 16
        const val MAX_ROOTS = 8
        const val ROOT_NAME_MAX_BYTES = 64
        const val ROOT_PATH_MAX_BYTES = 400
        const val MAX_ENTRIES = 5000
        const val MAX_ENTRIES_PER_FRAME = 200
        const val ENTRY_NAME_MAX_BYTES = 255
        const val MAX_REL_PATH_BYTES = 1024
        const val MAX_PATH_DEPTH = 16
        const val THUMB_MAX_BYTES = 512 * 1024
        const val THUMB_CHUNK_DATA_BYTES = MAX_PAYLOAD - THUMB_ID_BYTES - 1 // 4079B
        const val MAX_PREVIEW_TEXT_BYTES = 128 * 1024
        const val MAX_PREVIEW_IMAGE_BYTES = 2 * 1024 * 1024
        const val PREVIEW_CHUNK_DATA_BYTES = MAX_PAYLOAD - 2 - 1 - 4 - 1 // 4088B

        const val ROOT_FLAG_AVAILABLE = 0x01
        const val ROOT_FLAG_WRITABLE = 0x02
        const val ROOT_FLAG_SYNC_READY = 0x04

        const val ENTRY_FLAG_DIR = 0x01
        const val ENTRY_FLAG_THUMB = 0x02
        const val ENTRY_FLAG_PREVIEW_IMAGE = 0x04
        const val ENTRY_FLAG_PREVIEW_TEXT = 0x08

        const val LIST_FLAG_TRUNCATED = 0x01
        const val PREVIEW_FLAG_FIN = 0x01
        const val PREVIEW_FLAG_TRUNCATED = 0x02

        object Action {
            const val OPEN = 1
            const val REVEAL = 2
            const val DOWNLOAD = 3
            const val OPEN_FOLDER = 4

            /** 仅用于 FOLDER_RESULT 的预览失败回执，手机不发送。 */
            const val PREVIEW_RESULT = 5

            fun isValidRequest(action: Int): Boolean = action in OPEN..OPEN_FOLDER
            fun isValidResultAction(action: Int): Boolean = action in OPEN..PREVIEW_RESULT
        }

        object Result {
            const val OK = 0
            const val NOT_FOUND = 1
            const val DENIED = 2
            const val FAILED = 3
            const val BUSY = 4
            const val UNSUPPORTED = 5
            const val TOO_LARGE = 6

            fun isValid(result: Int): Boolean = result in OK..TOO_LARGE
        }

        object ListResult {
            const val OK = 0
            const val NOT_FOUND = 1
            const val DENIED = 2
            const val FAILED = 3
            const val TOO_DEEP = 4

            fun isValid(result: Int): Boolean = result in OK..TOO_DEEP
        }

        object PreviewKind {
            const val IMAGE = 1
            const val TEXT = 2

            fun isValid(kind: Int): Boolean = kind in IMAGE..TEXT
            fun maxTotalFor(kind: Int): Int =
                if (kind == IMAGE) MAX_PREVIEW_IMAGE_BYTES else MAX_PREVIEW_TEXT_BYTES
        }
    }

    /**
     * SYNC_*（0x68–0x78）双向文件夹同步常量（协议 v2.1/0.41.0）。
     * 手机计算计划；PC 只提供 inventory/哈希/文件读写原语。
     */
    object Sync {
        const val ROOT_ID_BYTES = 16
        const val SHA256_BYTES = 32
        const val MAX_ENTRIES = 20000
        const val MAX_PATH_BYTES = 1024
        const val MAX_PATH_DEPTH = 32
        const val MAX_FILE_BYTES = 4L * 1024 * 1024 * 1024
        const val MAX_SESSION_BYTES = 100L * 1024 * 1024 * 1024
        const val MANIFEST_HEADER_BYTES = 15
        const val FILE_DATA_HEADER_BYTES = 17
        const val MAX_FILE_CHUNK_BYTES = MAX_PAYLOAD - FILE_DATA_HEADER_BYTES // 4079

        const val MANIFEST_FLAG_FIN = 0x01
        const val MANIFEST_FLAG_TRUNCATED = 0x02
        const val MANIFEST_FLAG_CASE_COLLISION = 0x04
        const val ENTRY_FLAG_DIR = 0x01
        const val FILE_DATA_FLAG_FIN = 0x01
        const val PUSH_FLAG_OVERWRITE = 0x01

        object BeginResult {
            const val OK = 0
            const val DENIED = 1
            const val NOT_FOUND = 2
            const val BUSY = 3
            const val UNSUPPORTED = 4

            fun isValid(value: Int): Boolean = value in OK..UNSUPPORTED
        }

        object Op {
            const val MKDIR = 1
            const val DELETE = 2

            fun isValid(value: Int): Boolean = value in MKDIR..DELETE
        }

        object OpResult {
            const val OK = 0
            const val PARTIAL = 1
            const val DENIED = 2
            const val CHANGED = 3

            fun isValid(value: Int): Boolean = value in OK..CHANGED
        }

        object FileAccept {
            const val OK = 0
            const val DENIED = 1
            const val BUSY = 2
            const val TOO_LARGE = 3
            const val CHANGED = 4

            fun isValid(value: Int): Boolean = value in OK..CHANGED
        }

        object FileResult {
            const val OK = 0
            const val HASH_MISMATCH = 1
            const val IO_ERROR = 2
            const val SIZE_MISMATCH = 3
            const val CHANGED = 4
            const val DENIED = 5
            const val CANCELLED = 6

            fun isValid(value: Int): Boolean = value in OK..CANCELLED
        }

        object EndResult {
            const val DONE = 0
            const val ABORTED = 1
            const val ERROR = 2
            const val CANCELLED = 3

            fun isValid(value: Int): Boolean = value in DONE..CANCELLED
        }
    }

    /** MSG_TEXT / MSG_DELIVERED（0x60–0x61）消息中心文本常量（协议 v2.0/0.40.0）。 */
    object Message {
        /** 单条文本 UTF-8 完整字节数上限。 */
        const val MAX_TEXT_BYTES = 16384

        /** 单帧文本数据上限（payload 4096 − id 8B − sentAt 8B − total 4B − flags 1B，取 4070B）。 */
        const val MAX_TEXT_CHUNK_BYTES = 4070

        /** 单帧送达回执最多 id 数。 */
        const val MAX_DELIVERED_PER_FRAME = 32

        /** MSG_TEXT flags bit0=FIN。 */
        const val FLAG_FIN = 0x01
    }

    /** MSG_FILE_*（0x62–0x66）附件传输常量（协议 v2.0/0.40.0）。 */
    object Attachment {
        /** 文件名 UTF-8 字节数上限（nameLen:u8）。 */
        const val MAX_NAME_BYTES = 255

        /** 说明文字 UTF-8 字节数上限（captionLen:u8）。 */
        const val MAX_CAPTION_BYTES = 255

        /** 单帧文件数据上限（payload 4096 − tid 4 字节）。 */
        const val MAX_CHUNK_DATA_BYTES = MAX_PAYLOAD - 4

        /** SHA-256 摘要字节数。 */
        const val SHA256_BYTES = 32

        /** purpose：聊天附件。 */
        const val PURPOSE_CHAT = 0

        /** purpose：共享文件夹下载（不入聊天，messageId=0）。 */
        const val PURPOSE_FOLDER_DOWNLOAD = 1

        object AcceptResult {
            const val ACCEPTED = 0
            const val DECLINED = 1
            const val BUSY = 2
        }

        object ResultCode {
            const val OK = 0
            const val HASH_MISMATCH = 1
            const val IO_ERROR = 2
            const val CANCELLED = 3
            const val SIZE_MISMATCH = 4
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
     * MIC_* (0x3F/0x42–0x45) 手机麦克风输入常量（协议 v1.10/0.33.0，docs/protocol.md §4）。
     * 手机采集→MediaCodec AAC-LC 编码→推送；PC 端 MF 解码→渲染到虚拟声卡（CABLE Input）。
     * CFG/DATA/STAT 载荷与 AUDIO_* 同布局、方向相反（编码器在手机）。
     */
    object Mic {
        /** 编码器枚举：AAC-LC（当前唯一；0 与未收录值为协议错误）。 */
        const val CODEC_AAC_LC = 1

        /** 默认编码采样率/码率（编码器不支持 48k 时手机端按 48000→44100→32000 回退并在 CFG 通告实际值）。 */
        const val DEFAULT_SAMPLE_RATE = 48000
        const val DEFAULT_BITRATE_KBPS = 48

        /** 单帧音频数据上限（payload 4096 − flags 1B）。 */
        const val MAX_DATA_BYTES = MAX_PAYLOAD - 1

        /** ASC（AudioSpecificConfig）字节数上限（AAC-LC 典型 2B；48k mono = 11 88）。 */
        const val MAX_ASC_BYTES = 5

        /** CFG 等待超时（PC 侧：收到 REQ on 后等待 CFG 建解码器）。 */
        const val CFG_TIMEOUT_MS = 3000

        object StopReason {
            const val NORMAL = 1
            const val FAILED = 2
            const val SUSPENDED = 3 // 预留（当前不发送；大块传输互斥未启用）
            const val CONFLICT = 4 // 端点冲突（与音频镜像/驱动模式共用同一虚拟声卡 → 回环风险）
        }
    }

    /**
     * TILE_* (0x79–0x7D) 画布磁贴板常量（协议 v2.2/0.42.0，docs/protocol.md §4）。
     * PC 端是唯一布局/动作源；手机只绑定/渲染/点按并按 iconId 拉取图标。
     */
    object Tile {
        const val MAX_BOARDS = 8
        const val MAX_TILES_PER_BOARD = 64
        const val MIN_COLUMNS = 2
        const val MAX_COLUMNS = 6
        const val MAX_ROW = 63
        const val MAX_SPAN_W = 3
        const val MAX_SPAN_H = 2
        const val MAX_NAME_BYTES = 64
        const val MAX_LABEL_BYTES = 48

        /** 完整布局文档上限（128KiB）。 */
        const val MAX_SYNC_BYTES = 128 * 1024

        /** TILE_SYNC 单帧 data 上限（payload 4096 − rev 4 − total 4 − offset 2 − flags 1）。 */
        const val SYNC_CHUNK_DATA_BYTES = MAX_PAYLOAD - 4 - 4 - 2 - 1 // 4085

        /** 单张图标 PNG 上限（512KiB）。 */
        const val MAX_ICON_BYTES = 512 * 1024

        /** iconId 字节数（16B=MD5，32 位小写 hex 为缓存键）。 */
        const val ICON_ID_BYTES = 16

        /** TILE_ICON 单帧 data 上限（payload 4096 − iconId 16 − total 4 − flags 1）。 */
        const val ICON_CHUNK_DATA_BYTES = MAX_PAYLOAD - ICON_ID_BYTES - 4 - 1 // 4075

        const val SYNC_FLAG_FIN = 0x01
        const val ICON_FLAG_FIN = 0x01
        const val ICON_FLAG_ERROR = 0x02

        /** 磁贴内容形态（v2.3 起启用非 0 值；v2.2 布局文档中必须为 0）。 */
        object LiveKind {
            const val STATIC = 0
            const val CLOCK = 1
            const val APP_STATUS = 2
            const val STATS = 3
            const val MEDIA = 4
            const val WEATHER = 5

            fun isValid(kind: Int): Boolean = kind in STATIC..WEATHER
        }

        object LiveStyle {
            const val ICON_LABEL = 0
            const val BIG_TEXT = 1
            const val PROGRESS = 2
            const val MEDIA = 3
            const val STATUS_BADGE = 4

            fun isValid(style: Int): Boolean = style in ICON_LABEL..STATUS_BADGE
        }

        object Result {
            const val OK = 0
            const val NOT_FOUND = 1
            const val DENIED = 2
            const val FAILED = 3
            const val BUSY = 4

            fun isValid(result: Int): Boolean = result in OK..BUSY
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

        /**
         * 单个图标分帧累积上限（防御异常对端无界累积；正常 PNG 远小于此值）。
         * 超限丢弃该 iconId 缓冲，等待下一次 REQ 重拉。
         */
        const val MAX_ICON_BYTES = 512 * 1024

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

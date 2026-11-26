namespace SimpleTouch.Core.Protocol;

/// <summary>协议常量，与 docs/protocol.md v1（修订至 v1.12）对应。</summary>
public static class ProtocolConsts
{
    public const int ProtocolVersion = 1;
    public const int MaxPayloadSize = 4096;
    public const int FrameHeaderSize = 4; // len:u16 + type:u8 + seq:u8

    public static readonly Guid RfcommServiceUuid = new("8b6d7c1a-2f4e-4c9b-9a3d-5e1f0a2b3c4d");
    public const string RfcommServiceName = "SimpleTouch";

    public static class MsgType
    {
        public const byte Hello = 0x01;
        public const byte Ready = 0x02;
        public const byte MouseMove = 0x10;
        public const byte MouseButton = 0x11;
        public const byte MouseScroll = 0x12;
        public const byte Key = 0x20;
        public const byte Text = 0x21;
        public const byte Hotkey = 0x22;
        public const byte HotkeyKeys = 0x23;
        public const byte GamepadTap = 0x24;
        public const byte GamepadBtn = 0x25;
        public const byte GamepadAxis = 0x26;
        public const byte TaskbarSync = 0x27;
        public const byte TaskbarAction = 0x28;
        public const byte TaskbarIconReq = 0x29;
        public const byte TaskbarIcon = 0x2A;
        public const byte ClipboardSet = 0x30;
        public const byte FileOffer = 0x31;
        public const byte FileAccept = 0x32;
        public const byte FileData = 0x33;
        public const byte FileCancel = 0x34;
        public const byte FileResult = 0x35;
        public const byte AudioReq = 0x36;
        public const byte AudioCfg = 0x37;
        public const byte AudioData = 0x38;
        public const byte AudioStat = 0x39;
        public const byte AudioStop = 0x3A;
        public const byte ClipboardImage = 0x3B;
        public const byte ClipboardImageAck = 0x3C;
        public const byte ClipboardPaste = 0x3D;
        public const byte ClipboardPasteAck = 0x3E;
        // 0x3F + 0x42–0x45：MIC_*（0x40/0x41 已被 PING/PONG 占用，见协议 §4 修订说明）
        public const byte MicReq = 0x3F;
        public const byte MicCfg = 0x42;
        public const byte MicData = 0x43;
        public const byte MicStat = 0x44;
        public const byte MicStop = 0x45;
        public const byte FolderSync = 0x46;
        public const byte FolderListReq = 0x47;
        public const byte FolderList = 0x48;
        public const byte FolderAction = 0x49;
        public const byte FolderResult = 0x4A;
        public const byte FolderThumbReq = 0x4B;
        public const byte FolderThumb = 0x4C;
        public const byte FolderPreviewReq = 0x4D;
        public const byte FolderPreview = 0x4E;
        public const byte Ping = 0x40;
        public const byte Pong = 0x41;
        public const byte Bye = 0x50;
        public const byte LanInfo = 0x51;
        public const byte LanInfoReq = 0x52;
    }

    public static class MouseButton
    {
        public const byte Left = 0;
        public const byte Right = 1;
        public const byte Middle = 2;
    }

    public static class PressAction
    {
        public const byte Down = 0;
        public const byte Up = 1;
    }

    public static class KeyMods
    {
        public const byte Ctrl = 0x01;
        public const byte Shift = 0x02;
        public const byte Alt = 0x04;
        public const byte Meta = 0x08;
    }

    public static class ByeReason
    {
        public const byte Normal = 0;
        public const byte AppClosing = 1;
        public const byte SessionReplaced = 2;
        public const byte VersionMismatch = 3;
        public const byte ProtocolError = 4;
        public const byte TransportSwitch = 5;
    }

    public static class CapsBits
    {
        public const int TextInject = 0x01;
        public const int Clipboard = 0x02;
        public const int Macros = 0x04;
        public const int Consumer = 0x08;
        public const int CustomKeys = 0x10;
        public const int File = 0x20;
        public const int Gamepad = 0x40;
        public const int GamepadBtn = 0x80;
        public const int GamepadAxis = 0x100;
        public const int Taskbar = 0x200;
        public const int Audio = 0x400;
        public const int ClipboardImage = 0x800;
        public const int ClipboardPaste = 0x1000;
        public const int Mic = 0x2000;
        public const int Folder = 0x4000;
        public const int Lan = 0x8000;
    }


    /// <summary>
    /// 局域网 TCP 通道常量（协议 v1.12/0.37.0，docs/protocol.md §1.1/§1.2/§4）。
    /// PC = TCP Server（47821），Android = TCP Client；UDP 主动发现 47820。
    /// </summary>
    public static class Lan
    {
        public const int TcpPort = 47821;
        public const int DiscoveryPort = 47820;
        public const int PcIdBytes = 16;
        public const int DeviceIdBytes = 16;
        public const int MaxNameBytes = 64;
        public const int MaxAddresses = 4;
        public const byte FlagListening = 0x01;
        public const byte FlagPairingEnabled = 0x02;
        public const byte FlagClientKnown = 0x04;
        public const byte DiscoveryFlagsMask = FlagListening | FlagPairingEnabled | FlagClientKnown;
        public const byte DiscoveryVersion = 1;

        public const string InfoMagic = "STL1";
        public const string ErrorMagic = "STL0";
        public const string DiscoveryMagic = "STD1";
        public const byte PrefaceVersion = 1;
        public const int PairingPbkdf2Iterations = 120000;
        public const byte ModeToken = 1;
        public const byte ModePairing = 2;

        public static class AuthError
        {
            public const byte AuthFailed = 1;
            public const byte PairingDisabled = 2;
            public const byte RateLimited = 3;
            public const byte Busy = 4;
            public const byte Protocol = 5;
        }

        public static class DiscoveryType
        {
            public const byte Query = 1;
            public const byte Reply = 2;
        }
    }

    /// <summary>
    /// CLIPBOARD_IMAGE (0x3B) / CLIPBOARD_IMAGE_ACK (0x3C) 剪贴板图片同步常量
    /// （协议 v1.8/0.30.0，docs/protocol.md §4）：PNG 单张上限 4 MiB，单帧数据 4087B。
    /// </summary>
    public static class ClipboardImage
    {
        /// <summary>PNG 完整字节数上限（total 越界即接收方丢弃该 id 回 ACK 2）。</summary>
        public const int MaxTotalBytes = 4 * 1024 * 1024;

        /// <summary>单帧 data 上限（payload 4096 − id 4B − total 4B − flags 1B）。</summary>
        public const int MaxChunkDataBytes = MaxPayloadSize - 4 - 4 - 1;

        public static class Result
        {
            public const byte Ok = 0;
            public const byte DecodeFailed = 1;
            public const byte Dropped = 2;
            public const byte Superseded = 3;
            public const byte Disabled = 4;

            public static bool IsValid(int result) => result is >= Ok and <= Disabled;
        }
    }

    /// <summary>
    /// CLIPBOARD_PASTE (0x3D) / CLIPBOARD_PASTE_ACK (0x3E) 手机→PC 快捷粘贴常量
    /// （协议 v1.9/0.31.0，docs/protocol.md §4）：文本上限 512 KiB、图片 PNG 上限 4 MiB，单帧数据 4086B。
    /// </summary>
    public static class ClipboardPaste
    {
        /// <summary>kind：文本（UTF-8，必须按码点边界分帧）。</summary>
        public const byte KindText = 1;

        /// <summary>kind：图片（PNG 原始字节）。</summary>
        public const byte KindImage = 2;

        /// <summary>文本完整字节数上限（512 KiB）。</summary>
        public const int MaxTextBytes = 512 * 1024;

        /// <summary>图片 PNG 完整字节数上限（4 MiB，与 CLIPBOARD_IMAGE 同）。</summary>
        public const int MaxImageBytes = 4 * 1024 * 1024;

        /// <summary>单帧 data 上限（payload 4096 − id 4B − kind 1B − total 4B − flags 1B）。</summary>
        public const int MaxChunkDataBytes = MaxPayloadSize - 4 - 1 - 4 - 1;

        /// <summary>kind 值域校验（编码与解码共用；越界即协议错误）。</summary>
        public static bool IsValidKind(int kind) => kind is >= KindText and <= KindImage;

        /// <summary>按 kind 取 total 上限（调用方须先校验 kind 合法）。</summary>
        public static int MaxTotalFor(byte kind) => kind == KindText ? MaxTextBytes : MaxImageBytes;

        public static class Result
        {
            public const byte Ok = 0;
            public const byte WriteFailed = 1;
            public const byte Dropped = 2;
            public const byte DecodeFailed = 3;
            public const byte Superseded = 4;

            public static bool IsValid(int result) => result is >= Ok and <= Superseded;
        }
    }

    /// <summary>
    /// FOLDER_* (0x46–0x4E) PC 文件夹映射常量（协议 v1.11/0.36.0，docs/protocol.md §4）。
    /// PC 端是唯一目录配置与数据源；手机端只读浏览/打开/下载/预览。
    /// </summary>
    public static class Folder
    {
        public const int RootIdBytes = 16;
        public const int ThumbIdBytes = 16;
        public const int MaxRoots = 8;
        public const int RootNameMaxBytes = 64;
        public const int RootPathMaxBytes = 400;
        public const int MaxEntries = 5000;
        public const int MaxEntriesPerFrame = 200;
        public const int EntryNameMaxBytes = 255;
        public const int MaxRelPathBytes = 1024;
        public const int MaxPathDepth = 16;
        public const int ThumbMaxBytes = 512 * 1024;
        public const int ThumbChunkDataBytes = MaxPayloadSize - ThumbIdBytes - 1; // 4079B
        public const int MaxPreviewTextBytes = 128 * 1024;
        public const int MaxPreviewImageBytes = 2 * 1024 * 1024;
        public const int PreviewChunkDataBytes = MaxPayloadSize - 2 - 1 - 4 - 1; // 4088B
        public const int ThumbSizePx = 128;
        public const int PreviewMaxPx = 1280;
        public const int PreviewJpegQuality = 80;

        public const byte RootFlagAvailable = 0x01;

        public const byte EntryFlagDir = 0x01;
        public const byte EntryFlagThumb = 0x02;
        public const byte EntryFlagPreviewImage = 0x04;
        public const byte EntryFlagPreviewText = 0x08;

        public const byte ListFlagTruncated = 0x01;
        public const byte PreviewFlagFin = 0x01;
        public const byte PreviewFlagTruncated = 0x02;

        public static class Action
        {
            public const byte Open = 1;
            public const byte Reveal = 2;
            public const byte Download = 3;
            public const byte OpenFolder = 4;
            /// <summary>仅用于 FOLDER_RESULT 的预览失败回执，手机不发送。</summary>
            public const byte PreviewResult = 5;

            public static bool IsValidRequest(int action) => action is >= Open and <= OpenFolder;
            public static bool IsValidResultAction(int action) => action is >= Open and <= PreviewResult;
        }

        public static class Result
        {
            public const byte Ok = 0;
            public const byte NotFound = 1;
            public const byte Denied = 2;
            public const byte Failed = 3;
            public const byte Busy = 4;
            public const byte Unsupported = 5;
            public const byte TooLarge = 6;

            public static bool IsValid(int result) => result is >= Ok and <= TooLarge;
        }

        public static class ListResult
        {
            public const byte Ok = 0;
            public const byte NotFound = 1;
            public const byte Denied = 2;
            public const byte Failed = 3;
            public const byte TooDeep = 4;

            public static bool IsValid(int result) => result is >= Ok and <= TooDeep;
        }

        public static class PreviewKind
        {
            public const byte Image = 1;
            public const byte Text = 2;

            public static bool IsValid(int kind) => kind is >= Image and <= Text;
        }
    }

    /// <summary>FILE_* (0x31–0x35) 文件互传常量（协议 v1.2/0.8.0）。</summary>
    public static class FileTransfer
    {
        /// <summary>文件名 UTF-8 字节数上限（FILE_OFFER nameLen:u8）。</summary>
        public const int MaxNameBytes = 255;
        /// <summary>单帧文件数据上限（payload 4096 − tid 1 字节）。</summary>
        public const int MaxChunkDataBytes = MaxPayloadSize - 1;
        /// <summary>SHA-256 摘要字节数。</summary>
        public const int Sha256Bytes = 32;

        public static class AcceptResult
        {
            public const byte Accepted = 0;
            public const byte Declined = 1;
            public const byte Busy = 2;
        }

        public static class ResultCode
        {
            public const byte Ok = 0;
            public const byte HashMismatch = 1;
            public const byte SizeMismatch = 2;
            public const byte IoError = 3;
        }

        public static class CancelReason
        {
            public const byte UserCancel = 0;
            public const byte SourceError = 1;
            public const byte ReceiverError = 2;
            public const byte Timeout = 3;
        }
    }

    /// <summary>HOTKEY_KEYS (0x23) 键序步数上限（协议 v1.1；0 或超限为协议错误）。</summary>
    public const int MaxHotkeyKeysSteps = 8;

    /// <summary>
    /// AUDIO_* (0x36–0x3A) 音频镜像常量（协议 v1.7/0.26.0，docs/protocol.md §4）。
    /// PC 端 WASAPI loopback 采集→AAC-LC 编码→推送；手机端 MediaCodec 解码→AudioTrack 播放。
    /// </summary>
    public static class Audio
    {
        /// <summary>编码器枚举：AAC-LC（当前唯一；0 与未收录值为协议错误）。</summary>
        public const byte CodecAacLc = 1;

        /// <summary>单帧音频数据上限（payload 4096 − flags 1B）。</summary>
        public const int MaxDataBytes = MaxPayloadSize - 1;

        /// <summary>ASC（AudioSpecificConfig）字节数上限（AAC-LC 立体声典型 2B）。</summary>
        public const int MaxAscBytes = 5;

        public static class StopReason
        {
            public const byte Normal = 1;
            public const byte Failed = 2;
            public const byte Suspended = 3;
        }
    }

    /// <summary>
    /// MIC_* (0x3F/0x42–0x45) 手机麦克风输入常量（协议 v1.10/0.33.0，docs/protocol.md §4）。
    /// 手机采集→MediaCodec AAC-LC 编码→RFCOMM；PC 端 MF 解码→渲染到虚拟声卡（CABLE Input）。
    /// CFG/DATA/STAT 载荷与 AUDIO_* 同布局、方向相反（编码器在手机）。
    /// </summary>
    public static class Mic
    {
        /// <summary>编码器枚举：AAC-LC（当前唯一）。</summary>
        public const byte CodecAacLc = 1;

        /// <summary>默认编码采样率/码率（手机端回退后 CFG 通告实际值）。</summary>
        public const int DefaultSampleRate = 48000;
        public const int DefaultBitrateKbps = 48;

        /// <summary>单帧音频数据上限（payload 4096 − flags 1B）。</summary>
        public const int MaxDataBytes = MaxPayloadSize - 1;

        /// <summary>ASC 字节数上限（48k mono = 11 88）。</summary>
        public const int MaxAscBytes = 5;

        /// <summary>REQ on 后等待 MIC_CFG 的超时。</summary>
        public const int CfgTimeoutMs = 3000;

        public static class StopReason
        {
            public const byte Normal = 1;
            public const byte Failed = 2;
            public const byte Suspended = 3; // 预留
            public const byte Conflict = 4;  // 与音频镜像/驱动模式端点冲突（回环风险）
        }
    }

    /// <summary>
    /// TASKBAR_* (0x27–0x2A) 任务栏镜像常量（协议 v1.6/0.24.0，docs/protocol.md §4）。
    /// iconId = MD5(小写规范化 exe 路径或 AUMID) 16 字节，双端以 32 位小写 hex 作缓存键。
    /// </summary>
    public static class Taskbar
    {
        /// <summary>快照条目数上限（SYNC count 超限为协议错误）。</summary>
        public const int MaxItems = 32;

        /// <summary>iconId 字节数（16B=MD5）。</summary>
        public const int IconIdBytes = 16;

        /// <summary>标题 UTF-8 字节数上限（发送端按码点边界截断）。</summary>
        public const int TitleMaxBytes = 60;

        /// <summary>单帧图标数据上限（payload 4096 − iconId 16B − flags 1B）。</summary>
        public const int MaxChunkDataBytes = MaxPayloadSize - IconIdBytes - 1;

        public static class ItemState
        {
            public const byte Normal = 0;
            public const byte Minimized = 1;
            public const byte Foreground = 2;
            public const byte PinnedNotRunning = 3;

            public static bool IsValid(int state) => state is >= Normal and <= PinnedNotRunning;
        }

        public static class Action
        {
            public const byte Activate = 1;
            public const byte Close = 2;
            public const byte Launch = 3;

            /// <summary>值域校验（越界即协议错误）。</summary>
            public static bool IsValid(int action) => action is >= Activate and <= Launch;
        }
    }

    /// <summary>
    /// GAMEPAD_TAP (0x24) 手柄按键枚举表（协议 v1.3/0.21.0，docs/protocol.md §4）。
    /// 值域 1..16（0x01–0x10）；越界双端解码均按协议错误处理；0x11–0xFF 预留（含 GUIDE）。
    /// </summary>
    public static class GamepadButton
    {
        public const byte Min = 0x01;
        public const byte Max = 0x10;

        public const byte A = 0x01;
        public const byte B = 0x02;
        public const byte X = 0x03;
        public const byte Y = 0x04;
        public const byte Lb = 0x05;
        public const byte Rb = 0x06;
        public const byte Back = 0x07;
        public const byte Start = 0x08;
        public const byte Ls = 0x09;
        public const byte Rs = 0x0A;
        public const byte Lt = 0x0B;
        public const byte Rt = 0x0C;
        public const byte DpadUp = 0x0D;
        public const byte DpadDown = 0x0E;
        public const byte DpadLeft = 0x0F;
        public const byte DpadRight = 0x10;

        /// <summary>值域校验（编码与解码共用；越界即协议错误）。</summary>
        public static bool IsValid(int button) => button is >= Min and <= Max;
    }

    /// <summary>HOTKEY presetId 枚举表（docs/protocol.md §4 HOTKEY，M2 定稿）。</summary>
    public static class HotkeyPreset
    {
        public const ushort VolumeUp = 0x0001;
        public const ushort VolumeDown = 0x0002;
        public const ushort VolumeMute = 0x0003;
        public const ushort PlayPause = 0x0004;
        public const ushort MediaPrev = 0x0005;
        public const ushort MediaNext = 0x0006;
        public const ushort PageUp = 0x0007;
        public const ushort PageDown = 0x0008;
        public const ushort F5 = 0x0009;
        public const ushort Esc = 0x000A;
        public const ushort WinD = 0x000B;
    }
}

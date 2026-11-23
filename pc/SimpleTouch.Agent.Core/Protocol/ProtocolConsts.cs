namespace SimpleTouch.Core.Protocol;

/// <summary>协议常量，与 docs/protocol.md v1（修订至 v1.8）对应。</summary>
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
        public const byte Ping = 0x40;
        public const byte Pong = 0x41;
        public const byte Bye = 0x50;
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

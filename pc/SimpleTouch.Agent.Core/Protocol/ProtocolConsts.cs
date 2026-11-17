namespace SimpleTouch.Core.Protocol;

/// <summary>协议常量，与 docs/protocol.md v1 对应。</summary>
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
        public const byte ClipboardSet = 0x30;
        public const byte FileOffer = 0x31;
        public const byte FileAccept = 0x32;
        public const byte FileData = 0x33;
        public const byte FileCancel = 0x34;
        public const byte FileResult = 0x35;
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

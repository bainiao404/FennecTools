// FennecTools protocol constants (v4.0). This header is Qt-free and is the single source
// for fennec_protocol. v4.0 changes product identity (FTL1/FTL0/FTD1, FT-* auth domains,
// RFCOMM service name/UUID, addon ABI v2); the dual clipboard-table family
// CLIPBOARD_* (0x80-0x8E) is unchanged from v3.0. Clients on v3 or older are rejected
// by the HELLO version check (BYE 3).
#pragma once

#include <cstddef>
#include <cstdint>

namespace fennec::protocol {

inline constexpr std::uint16_t kProtocolVersion = 4;
inline constexpr std::size_t kMaxPayloadSize = 4096;
inline constexpr std::size_t kFrameHeaderSize = 4;

// Message types (HELLO.ver is always 3). IDs 0x31-0x35 (FILE_*) are retired and must
// never be reused. 0x50-0x52 are BYE/LAN_INFO/LAN_INFO_REQ, so the v3 clipboard-table
// family lives at 0x80-0x8E.
enum class MsgType : std::uint8_t {
    Hello = 0x01,
    Ready = 0x02,

    MouseMove = 0x10,
    MouseButton = 0x11,
    MouseScroll = 0x12,

    Key = 0x20,
    Text = 0x21,
    Hotkey = 0x22,
    HotkeyKeys = 0x23,
    GamepadTap = 0x24,
    GamepadBtn = 0x25,
    GamepadAxis = 0x26,
    TaskbarSync = 0x27,
    TaskbarAction = 0x28,
    TaskbarIconReq = 0x29,
    TaskbarIcon = 0x2A,

    ClipboardSet = 0x30,
    AudioReq = 0x36,
    AudioCfg = 0x37,
    AudioData = 0x38,
    AudioStat = 0x39,
    AudioStop = 0x3A,
    ClipboardImage = 0x3B,
    ClipboardImageAck = 0x3C,
    ClipboardPaste = 0x3D,
    ClipboardPasteAck = 0x3E,

    MicReq = 0x3F,
    Ping = 0x40,
    Pong = 0x41,
    MicCfg = 0x42,
    MicData = 0x43,
    MicStat = 0x44,
    MicStop = 0x45,

    FolderSync = 0x46,
    FolderListReq = 0x47,
    FolderList = 0x48,
    FolderAction = 0x49,
    FolderResult = 0x4A,
    FolderThumbReq = 0x4B,
    FolderThumb = 0x4C,
    FolderPreviewReq = 0x4D,
    FolderPreview = 0x4E,

    Bye = 0x50,
    LanInfo = 0x51,
    LanInfoReq = 0x52,

    // Message center (v2.0 / 0.40.0).
    MsgText = 0x60,
    MsgDelivered = 0x61,
    MsgFileOffer = 0x62,
    MsgFileAccept = 0x63,
    MsgFileData = 0x64,
    MsgFileCancel = 0x65,
    MsgFileResult = 0x66,
    MsgTyping = 0x67,

    // Two-way folder sync (v2.1 / 0.41.0).
    SyncChanged = 0x68,
    SyncBegin = 0x69,
    SyncBeginAck = 0x6A,
    SyncManifest = 0x6B,
    SyncHashReq = 0x6C,
    SyncHash = 0x6D,
    SyncMkdir = 0x6E,
    SyncDelete = 0x6F,
    SyncOpResult = 0x70,
    SyncPullReq = 0x71,
    SyncPullBegin = 0x72,
    SyncPushBegin = 0x73,
    SyncFileAccept = 0x74,
    SyncFileData = 0x75,
    SyncFileResult = 0x76,
    SyncEnd = 0x77,
    SyncCancel = 0x78,

    // Canvas tile board (v2.2 / 0.42.0).
    TileSync = 0x79,
    TileAction = 0x7A,
    TileResult = 0x7B,
    TileIconReq = 0x7C,
    TileIcon = 0x7D,

    // Dual clipboard tables (v3.0). 0x80-0x8E: 0x7E/0x7F stay reserved; the old
    // CLIPBOARD_SET/IMAGE/PASTE family above is retired in v3.
    ClipboardTableSnapshot = 0x80,
    ClipboardTableDelta = 0x81,
    ClipboardTableItemReq = 0x82,
    ClipboardTableItem = 0x83,
    ClipboardTableItemAck = 0x84,
    ClipboardTableOp = 0x85,
    ClipboardTableResult = 0x86,
    ClipboardPasteByEntry = 0x87,
    ClipboardPasteResult = 0x88,
    ClipboardApplyEntry = 0x89,
    ClipboardApplyResult = 0x8A,
    ClipboardApplyContent = 0x8B,
    ClipboardContentResult = 0x8C,
    ClipboardTableImport = 0x8D,
    ClipboardTableImportResult = 0x8E,

    Unknown = 0xFF,  // synthetic decode fallback; not a wire type
};

inline constexpr std::uint8_t to_byte(MsgType t) noexcept {
    return static_cast<std::uint8_t>(t);
}

namespace mouse_button {
inline constexpr std::uint8_t Left = 0;
inline constexpr std::uint8_t Right = 1;
inline constexpr std::uint8_t Middle = 2;
}  // namespace mouse_button

namespace press_action {
inline constexpr std::uint8_t Down = 0;
inline constexpr std::uint8_t Up = 1;
}  // namespace press_action

namespace key_mods {
inline constexpr std::uint8_t Ctrl = 0x01;
inline constexpr std::uint8_t Shift = 0x02;
inline constexpr std::uint8_t Alt = 0x04;
inline constexpr std::uint8_t Meta = 0x08;
}  // namespace key_mods

namespace bye_reason {
inline constexpr std::uint8_t Normal = 0;
inline constexpr std::uint8_t AppClosing = 1;
inline constexpr std::uint8_t SessionReplaced = 2;
inline constexpr std::uint8_t VersionMismatch = 3;
inline constexpr std::uint8_t ProtocolError = 4;
inline constexpr std::uint8_t TransportSwitch = 5;
}  // namespace bye_reason

namespace caps {
inline constexpr std::uint32_t TextInject = 0x01;
inline constexpr std::uint32_t Clipboard = 0x02;
inline constexpr std::uint32_t Macros = 0x04;
inline constexpr std::uint32_t Consumer = 0x08;
inline constexpr std::uint32_t CustomKeys = 0x10;
inline constexpr std::uint32_t Attachment = 0x20;  // MSG_FILE_* (chat + folder download)
inline constexpr std::uint32_t Gamepad = 0x40;
inline constexpr std::uint32_t GamepadBtn = 0x80;
inline constexpr std::uint32_t GamepadAxis = 0x100;
inline constexpr std::uint32_t Taskbar = 0x200;
inline constexpr std::uint32_t Audio = 0x400;
inline constexpr std::uint32_t ClipboardImage = 0x800;
inline constexpr std::uint32_t ClipboardPaste = 0x1000;
inline constexpr std::uint32_t Mic = 0x2000;
inline constexpr std::uint32_t Folder = 0x4000;
inline constexpr std::uint32_t Lan = 0x8000;
inline constexpr std::uint32_t Chat = 0x10000;  // MSG_TEXT / MSG_DELIVERED + chat UI
inline constexpr std::uint32_t FolderSync = 0x20000;  // SYNC_* 0x68-0x78
inline constexpr std::uint32_t Tiles = 0x40000;       // TILE_* 0x79-0x7D (v2.2)
inline constexpr std::uint32_t ClipboardTables = 0x100000;  // dual clipboard tables (v3.0)
}  // namespace caps

// LAN constants (protocol v1.12).
namespace lan {
inline constexpr std::uint16_t TcpPort = 47821;
inline constexpr std::uint16_t DiscoveryPort = 47820;
inline constexpr std::size_t PcIdBytes = 16;
inline constexpr std::size_t DeviceIdBytes = 16;
inline constexpr std::size_t MaxNameBytes = 64;
inline constexpr std::size_t MaxAddresses = 4;
inline constexpr std::uint8_t FlagListening = 0x01;
inline constexpr std::uint8_t FlagPairingEnabled = 0x02;
inline constexpr std::uint8_t FlagClientKnown = 0x04;
inline constexpr std::uint8_t DiscoveryFlagsMask =
    FlagListening | FlagPairingEnabled | FlagClientKnown;
inline constexpr std::uint8_t DiscoveryVersion = 1;
inline constexpr char InfoMagic[] = "FTL1";
inline constexpr char ErrorMagic[] = "FTL0";
inline constexpr char DiscoveryMagic[] = "FTD1";
inline constexpr std::uint8_t PrefaceVersion = 1;
inline constexpr std::uint32_t PairingPbkdf2Iterations = 120000;
inline constexpr std::uint8_t ModeToken = 1;
inline constexpr std::uint8_t ModePairing = 2;

namespace auth_error {
inline constexpr std::uint8_t AuthFailed = 1;
inline constexpr std::uint8_t PairingDisabled = 2;
inline constexpr std::uint8_t RateLimited = 3;
inline constexpr std::uint8_t Busy = 4;
inline constexpr std::uint8_t Protocol = 5;
}  // namespace auth_error

namespace discovery_type {
inline constexpr std::uint8_t Query = 1;
inline constexpr std::uint8_t Reply = 2;
}  // namespace discovery_type
}  // namespace lan

// CLIPBOARD_IMAGE / CLIPBOARD_IMAGE_ACK (v1.8 / 0.30.0).
namespace clipboard_image {
inline constexpr std::uint32_t MaxTotalBytes = 4u * 1024u * 1024u;
inline constexpr std::size_t MaxChunkDataBytes = kMaxPayloadSize - 4 - 4 - 1;  // 4087
namespace result {
inline constexpr std::uint8_t Ok = 0;
inline constexpr std::uint8_t DecodeFailed = 1;
inline constexpr std::uint8_t Dropped = 2;
inline constexpr std::uint8_t Superseded = 3;
inline constexpr std::uint8_t Disabled = 4;
inline constexpr bool is_valid(int value) noexcept { return value >= Ok && value <= Disabled; }
}  // namespace result
}  // namespace clipboard_image

// CLIPBOARD_PASTE / CLIPBOARD_PASTE_ACK (v1.9 / 0.31.0).
namespace clipboard_paste {
inline constexpr std::uint8_t KindText = 1;
inline constexpr std::uint8_t KindImage = 2;
inline constexpr std::uint32_t MaxTextBytes = 512u * 1024u;
inline constexpr std::uint32_t MaxImageBytes = 4u * 1024u * 1024u;
inline constexpr std::size_t MaxChunkDataBytes = kMaxPayloadSize - 4 - 1 - 4 - 1;  // 4086
inline constexpr bool is_valid_kind(int kind) noexcept { return kind >= KindText && kind <= KindImage; }
inline constexpr std::uint32_t max_total_for(std::uint8_t kind) noexcept {
    return kind == KindText ? MaxTextBytes : MaxImageBytes;
}
namespace result {
inline constexpr std::uint8_t Ok = 0;
inline constexpr std::uint8_t WriteFailed = 1;
inline constexpr std::uint8_t Dropped = 2;
inline constexpr std::uint8_t DecodeFailed = 3;
inline constexpr std::uint8_t Superseded = 4;
inline constexpr bool is_valid(int value) noexcept { return value >= Ok && value <= Superseded; }
}  // namespace result
}  // namespace clipboard_paste

// CLIPBOARD_* dual tables (v3.0 / 0.50.0). Each table is owned by exactly one device:
// PC table (id 0) by PC, Android table (id 1) by Android. Both ends cache both tables;
// the mirror never invents or reorders entries.
namespace clipboard_table {
inline constexpr std::uint8_t TablePc = 0;
inline constexpr std::uint8_t TableAndroid = 1;
inline constexpr std::uint8_t KindText = 1;
inline constexpr std::uint8_t KindImage = 2;

inline constexpr std::size_t MaxEntries = 100;
inline constexpr std::size_t MaxEntriesPerSnapshot = 16;
inline constexpr std::size_t MaxPinned = 20;
inline constexpr std::size_t MaxPreviewBytes = 180;
inline constexpr std::uint32_t MaxTextBytes = 512u * 1024u;
inline constexpr std::uint32_t MaxImageBytes = 4u * 1024u * 1024u;
inline constexpr std::uint32_t MaxTableBytes = 128u * 1024u * 1024u;

inline constexpr std::uint8_t EntryFlagPinned = 0x01;

inline constexpr std::uint8_t ItemFlagFin = 0x01;
inline constexpr std::uint8_t ItemFlagError = 0x02;
inline constexpr std::uint8_t PasteFlagCopyOnly = 0x01;
inline constexpr std::uint8_t ImportFlagFin = 0x01;

inline constexpr std::size_t SnapshotHeaderBytes = 1 + 8 + 2 + 2 + 1;  // 14
inline constexpr std::size_t EntryHeaderBytes = 8 + 1 + 1 + 8 + 4 + 2 + 2 + 32 + 2;  // 60
inline constexpr std::size_t DeltaHeaderBytes = 1 + 8 + 1 + 8;  // 18
inline constexpr std::size_t ItemHeaderBytes = 4 + 1 + 8 + 1 + 4 + 32 + 1;  // 51
inline constexpr std::size_t ItemChunkDataBytes = kMaxPayloadSize - ItemHeaderBytes;  // 4045
inline constexpr std::size_t ImportHeaderBytes = 4 + 1 + 8 + 4 + 32 + 1;  // 50
inline constexpr std::size_t ImportChunkDataBytes = kMaxPayloadSize - ImportHeaderBytes;  // 4046
inline constexpr std::size_t ApplyHeaderBytes = 4 + 1 + 4 + 1;  // 10
inline constexpr std::size_t ApplyChunkDataBytes = kMaxPayloadSize - ApplyHeaderBytes;  // 4086

inline constexpr bool is_valid_table(int value) noexcept {
    return value == TablePc || value == TableAndroid;
}
inline constexpr bool is_valid_kind(int value) noexcept {
    return value >= KindText && value <= KindImage;
}
inline constexpr std::uint32_t max_total_for(std::uint8_t kind) noexcept {
    return kind == KindText ? MaxTextBytes : MaxImageBytes;
}

namespace delta_action {
inline constexpr std::uint8_t Add = 1;
inline constexpr std::uint8_t Update = 2;
inline constexpr std::uint8_t Pin = 3;
inline constexpr std::uint8_t Unpin = 4;
inline constexpr std::uint8_t Remove = 5;
inline constexpr std::uint8_t Clear = 6;
inline constexpr std::uint8_t Trim = 7;
inline constexpr std::uint8_t Reset = 8;
inline constexpr bool is_valid(int value) noexcept {
    return value >= Add && value <= Reset;
}
inline constexpr bool has_metadata(int value) noexcept {
    return value >= Add && value <= Unpin;
}
}  // namespace delta_action

namespace op_action {
inline constexpr std::uint8_t Pin = 1;
inline constexpr std::uint8_t Unpin = 2;
inline constexpr std::uint8_t Remove = 3;
inline constexpr std::uint8_t Clear = 4;
inline constexpr std::uint8_t SyncReq = 5;
inline constexpr bool is_valid(int value) noexcept {
    return value >= Pin && value <= SyncReq;
}
}  // namespace op_action

namespace result {
inline constexpr std::uint8_t Ok = 0;
inline constexpr std::uint8_t NotFound = 1;
inline constexpr std::uint8_t Denied = 2;
inline constexpr std::uint8_t Busy = 3;
inline constexpr std::uint8_t TooLarge = 4;
inline constexpr std::uint8_t StaleRevision = 5;
inline constexpr std::uint8_t Unsupported = 6;
inline constexpr std::uint8_t DecodeFailed = 7;
inline constexpr std::uint8_t Superseded = 8;
inline constexpr std::uint8_t Disabled = 9;
inline constexpr bool is_valid(int value) noexcept {
    return value >= Ok && value <= Disabled;
}
}  // namespace result
}  // namespace clipboard_table

// FOLDER_* (v1.11 / 0.36.0).
namespace folder {
inline constexpr std::size_t RootIdBytes = 16;
inline constexpr std::size_t ThumbIdBytes = 16;
inline constexpr std::size_t MaxRoots = 8;
inline constexpr std::size_t RootNameMaxBytes = 64;
inline constexpr std::size_t RootPathMaxBytes = 400;
inline constexpr std::size_t MaxEntries = 5000;
inline constexpr std::size_t MaxEntriesPerFrame = 200;
inline constexpr std::size_t EntryNameMaxBytes = 255;
inline constexpr std::size_t MaxRelPathBytes = 1024;
inline constexpr std::size_t MaxPathDepth = 16;
inline constexpr std::size_t ThumbMaxBytes = 512 * 1024;
inline constexpr std::size_t ThumbChunkDataBytes = kMaxPayloadSize - ThumbIdBytes - 1;  // 4079
inline constexpr std::size_t MaxPreviewTextBytes = 128 * 1024;
inline constexpr std::size_t MaxPreviewImageBytes = 2 * 1024 * 1024;
inline constexpr std::size_t PreviewChunkDataBytes = kMaxPayloadSize - 2 - 1 - 4 - 1;  // 4088
inline constexpr std::uint8_t RootFlagAvailable = 0x01;
inline constexpr std::uint8_t RootFlagWritable = 0x02;
inline constexpr std::uint8_t RootFlagSyncReady = 0x04;

inline constexpr std::uint8_t EntryFlagDir = 0x01;
inline constexpr std::uint8_t EntryFlagThumb = 0x02;
inline constexpr std::uint8_t EntryFlagPreviewImage = 0x04;
inline constexpr std::uint8_t EntryFlagPreviewText = 0x08;

inline constexpr std::uint8_t ListFlagTruncated = 0x01;
inline constexpr std::uint8_t PreviewFlagFin = 0x01;
inline constexpr std::uint8_t PreviewFlagTruncated = 0x02;

namespace action {
inline constexpr std::uint8_t Open = 1;
inline constexpr std::uint8_t Reveal = 2;
inline constexpr std::uint8_t Download = 3;
inline constexpr std::uint8_t OpenFolder = 4;
inline constexpr std::uint8_t PreviewResult = 5;
inline constexpr bool is_valid_request(int action) noexcept { return action >= Open && action <= OpenFolder; }
inline constexpr bool is_valid_result_action(int action) noexcept { return action >= Open && action <= PreviewResult; }
}  // namespace action

namespace result {
inline constexpr std::uint8_t Ok = 0;
inline constexpr std::uint8_t NotFound = 1;
inline constexpr std::uint8_t Denied = 2;
inline constexpr std::uint8_t Failed = 3;
inline constexpr std::uint8_t Busy = 4;
inline constexpr std::uint8_t Unsupported = 5;
inline constexpr std::uint8_t TooLarge = 6;
inline constexpr bool is_valid(int value) noexcept { return value >= Ok && value <= TooLarge; }
}  // namespace result

namespace list_result {
inline constexpr std::uint8_t Ok = 0;
inline constexpr std::uint8_t NotFound = 1;
inline constexpr std::uint8_t Denied = 2;
inline constexpr std::uint8_t Failed = 3;
inline constexpr std::uint8_t TooDeep = 4;
inline constexpr bool is_valid(int value) noexcept { return value >= Ok && value <= TooDeep; }
}  // namespace list_result

namespace preview_kind {
inline constexpr std::uint8_t Image = 1;
inline constexpr std::uint8_t Text = 2;
inline constexpr bool is_valid(int value) noexcept { return value >= Image && value <= Text; }
}  // namespace preview_kind
}  // namespace folder

// SYNC_* (v2.1 / 0.41.0) two-way folder sync.
namespace sync {
inline constexpr std::size_t RootIdBytes = 16;
inline constexpr std::size_t Sha256Bytes = 32;
inline constexpr std::size_t MaxEntries = 20000;
inline constexpr std::size_t MaxPathBytes = 1024;
inline constexpr std::size_t MaxPathDepth = 32;
inline constexpr std::uint64_t MaxFileBytes = 4ull * 1024ull * 1024ull * 1024ull;
inline constexpr std::uint64_t MaxSessionBytes = 100ull * 1024ull * 1024ull * 1024ull;
inline constexpr std::size_t ManifestHeaderBytes = 15;
inline constexpr std::size_t FileDataHeaderBytes = 17;
inline constexpr std::size_t MaxFileChunkBytes = kMaxPayloadSize - FileDataHeaderBytes;  // 4079

inline constexpr std::uint8_t ManifestFlagFin = 0x01;
inline constexpr std::uint8_t ManifestFlagTruncated = 0x02;
inline constexpr std::uint8_t ManifestFlagCaseCollision = 0x04;
inline constexpr std::uint8_t EntryFlagDir = 0x01;
inline constexpr std::uint8_t FileDataFlagFin = 0x01;
inline constexpr std::uint8_t PushFlagOverwrite = 0x01;

namespace begin_result {
inline constexpr std::uint8_t Ok = 0;
inline constexpr std::uint8_t Denied = 1;
inline constexpr std::uint8_t NotFound = 2;
inline constexpr std::uint8_t Busy = 3;
inline constexpr std::uint8_t Unsupported = 4;
inline constexpr bool is_valid(int value) noexcept { return value >= Ok && value <= Unsupported; }
}  // namespace begin_result

namespace op {
inline constexpr std::uint8_t Mkdir = 1;
inline constexpr std::uint8_t Delete = 2;
inline constexpr bool is_valid(int value) noexcept { return value >= Mkdir && value <= Delete; }
}  // namespace op

namespace op_result {
inline constexpr std::uint8_t Ok = 0;
inline constexpr std::uint8_t Partial = 1;
inline constexpr std::uint8_t Denied = 2;
inline constexpr std::uint8_t Changed = 3;
inline constexpr bool is_valid(int value) noexcept { return value >= Ok && value <= Changed; }
}  // namespace op_result

namespace file_accept {
inline constexpr std::uint8_t Ok = 0;
inline constexpr std::uint8_t Denied = 1;
inline constexpr std::uint8_t Busy = 2;
inline constexpr std::uint8_t TooLarge = 3;
inline constexpr std::uint8_t Changed = 4;
inline constexpr bool is_valid(int value) noexcept { return value >= Ok && value <= Changed; }
}  // namespace file_accept

namespace file_result {
inline constexpr std::uint8_t Ok = 0;
inline constexpr std::uint8_t HashMismatch = 1;
inline constexpr std::uint8_t IoError = 2;
inline constexpr std::uint8_t SizeMismatch = 3;
inline constexpr std::uint8_t Changed = 4;
inline constexpr std::uint8_t Denied = 5;
inline constexpr std::uint8_t Cancelled = 6;
inline constexpr bool is_valid(int value) noexcept { return value >= Ok && value <= Cancelled; }
}  // namespace file_result

namespace end_result {
inline constexpr std::uint8_t Done = 0;
inline constexpr std::uint8_t Aborted = 1;
inline constexpr std::uint8_t Error = 2;
inline constexpr std::uint8_t Cancelled = 3;
inline constexpr bool is_valid(int value) noexcept { return value >= Done && value <= Cancelled; }
}  // namespace end_result
}  // namespace sync

// MSG_TEXT / MSG_DELIVERED (v2.0).
namespace message {
inline constexpr std::size_t MaxTextBytes = 16384;
inline constexpr std::size_t MaxTextChunkBytes = 4070;
inline constexpr std::size_t MaxDeliveredPerFrame = 32;
inline constexpr std::uint8_t FlagFin = 0x01;
}  // namespace message

// MSG_FILE_* (v2.0). tid is u32; name/caption are UTF-8, each <=255 bytes.
namespace attachment {
inline constexpr std::size_t MaxNameBytes = 255;
inline constexpr std::size_t MaxCaptionBytes = 255;
inline constexpr std::size_t MaxChunkDataBytes = kMaxPayloadSize - 4;  // 4092
inline constexpr std::size_t Sha256Bytes = 32;
namespace purpose {
inline constexpr std::uint8_t Chat = 0;
inline constexpr std::uint8_t FolderDownload = 1;
inline constexpr bool is_valid(int value) noexcept {
    return value >= Chat && value <= FolderDownload;
}
}  // namespace purpose
namespace accept_result {
inline constexpr std::uint8_t Accepted = 0;
inline constexpr std::uint8_t Declined = 1;
inline constexpr std::uint8_t Busy = 2;
}  // namespace accept_result
namespace result {
inline constexpr std::uint8_t Ok = 0;
inline constexpr std::uint8_t HashMismatch = 1;
inline constexpr std::uint8_t IoError = 2;
inline constexpr std::uint8_t Cancelled = 3;
inline constexpr std::uint8_t SizeMismatch = 4;
inline constexpr bool is_valid(int value) noexcept { return value >= Ok && value <= SizeMismatch; }
}  // namespace result
namespace cancel_reason {
inline constexpr std::uint8_t UserCancel = 0;
inline constexpr std::uint8_t SourceError = 1;
inline constexpr std::uint8_t ReceiverError = 2;
inline constexpr std::uint8_t Timeout = 3;
}  // namespace cancel_reason
}  // namespace attachment

inline constexpr std::size_t kMaxHotkeyKeysSteps = 8;

// AUDIO_* (v1.7 / 0.26.0).
namespace audio {
inline constexpr std::uint8_t CodecAacLc = 1;
inline constexpr std::size_t MaxDataBytes = kMaxPayloadSize - 1;  // 4095
inline constexpr std::size_t MaxAscBytes = 5;
namespace stop_reason {
inline constexpr std::uint8_t Normal = 1;
inline constexpr std::uint8_t Failed = 2;
inline constexpr std::uint8_t Suspended = 3;
}  // namespace fennecop_reason
}  // namespace audio

// MIC_* (v1.10 / 0.33.0).
namespace mic {
inline constexpr std::uint8_t CodecAacLc = 1;
inline constexpr int DefaultSampleRate = 48000;
inline constexpr int DefaultBitrateKbps = 48;
inline constexpr std::size_t MaxDataBytes = kMaxPayloadSize - 1;  // 4095
inline constexpr std::size_t MaxAscBytes = 5;
inline constexpr int CfgTimeoutMs = 3000;
namespace stop_reason {
inline constexpr std::uint8_t Normal = 1;
inline constexpr std::uint8_t Failed = 2;
inline constexpr std::uint8_t Suspended = 3;
inline constexpr std::uint8_t Conflict = 4;
}  // namespace fennecop_reason
}  // namespace mic

// TILE_* (v2.2 / 0.42.0) canvas tile board.
namespace tile {
inline constexpr std::size_t MaxBoards = 8;
inline constexpr std::size_t MaxTilesPerBoard = 64;
inline constexpr std::uint8_t MinColumns = 2;
inline constexpr std::uint8_t MaxColumns = 6;
inline constexpr std::uint8_t MaxRow = 63;
inline constexpr std::uint8_t MaxSpanW = 3;
inline constexpr std::uint8_t MaxSpanH = 2;
inline constexpr std::size_t MaxNameBytes = 64;
inline constexpr std::size_t MaxLabelBytes = 48;
inline constexpr std::uint32_t MaxSyncBytes = 128u * 1024u;
inline constexpr std::size_t SyncHeaderBytes = 4 + 4 + 2 + 1;
inline constexpr std::size_t SyncChunkDataBytes = kMaxPayloadSize - SyncHeaderBytes;  // 4085
inline constexpr std::uint32_t MaxIconBytes = 512u * 1024u;
inline constexpr std::size_t IconIdBytes = 16;
inline constexpr std::size_t IconHeaderBytes = 16 + 4 + 1;
inline constexpr std::size_t IconChunkDataBytes = kMaxPayloadSize - IconHeaderBytes;  // 4075
inline constexpr std::uint8_t SyncFlagFin = 0x01;
inline constexpr std::uint8_t IconFlagFin = 0x01;
inline constexpr std::uint8_t IconFlagError = 0x02;

namespace live_kind {
inline constexpr std::uint8_t Static = 0;
inline constexpr std::uint8_t Clock = 1;
inline constexpr std::uint8_t AppStatus = 2;
inline constexpr std::uint8_t Stats = 3;
inline constexpr std::uint8_t Media = 4;
inline constexpr std::uint8_t Weather = 5;
inline constexpr bool is_valid(int value) noexcept {
    return value >= Static && value <= Weather;
}
}  // namespace live_kind

namespace live_style {
inline constexpr std::uint8_t IconLabel = 0;
inline constexpr std::uint8_t BigText = 1;
inline constexpr std::uint8_t Progress = 2;
inline constexpr std::uint8_t Media = 3;
inline constexpr std::uint8_t StatusBadge = 4;
inline constexpr bool is_valid(int value) noexcept {
    return value >= IconLabel && value <= StatusBadge;
}
}  // namespace live_style

namespace result {
inline constexpr std::uint8_t Ok = 0;
inline constexpr std::uint8_t NotFound = 1;
inline constexpr std::uint8_t Denied = 2;
inline constexpr std::uint8_t Failed = 3;
inline constexpr std::uint8_t Busy = 4;
inline constexpr bool is_valid(int value) noexcept {
    return value >= Ok && value <= Busy;
}
}  // namespace result
}  // namespace tile

// TASKBAR_* (v1.6 / 0.24.0).
namespace taskbar {
inline constexpr std::size_t MaxItems = 32;
inline constexpr std::size_t IconIdBytes = 16;
inline constexpr std::size_t TitleMaxBytes = 60;
inline constexpr std::size_t MaxChunkDataBytes = kMaxPayloadSize - IconIdBytes - 1;  // 4079
namespace item_state {
inline constexpr std::uint8_t Normal = 0;
inline constexpr std::uint8_t Minimized = 1;
inline constexpr std::uint8_t Foreground = 2;
inline constexpr std::uint8_t PinnedNotRunning = 3;
inline constexpr bool is_valid(int value) noexcept {
    return value >= Normal && value <= PinnedNotRunning;
}
}  // namespace item_state
namespace action {
inline constexpr std::uint8_t Activate = 1;
inline constexpr std::uint8_t Close = 2;
inline constexpr std::uint8_t Launch = 3;
inline constexpr bool is_valid(int value) noexcept { return value >= Activate && value <= Launch; }
}  // namespace action
}  // namespace taskbar

// GAMEPAD_TAP (v1.3 / 0.21.0) button enum.
namespace gamepad_button {
inline constexpr std::uint8_t Min = 0x01;
inline constexpr std::uint8_t Max = 0x10;
inline constexpr std::uint8_t A = 0x01;
inline constexpr std::uint8_t B = 0x02;
inline constexpr std::uint8_t X = 0x03;
inline constexpr std::uint8_t Y = 0x04;
inline constexpr std::uint8_t Lb = 0x05;
inline constexpr std::uint8_t Rb = 0x06;
inline constexpr std::uint8_t Back = 0x07;
inline constexpr std::uint8_t Start = 0x08;
inline constexpr std::uint8_t Ls = 0x09;
inline constexpr std::uint8_t Rs = 0x0A;
inline constexpr std::uint8_t Lt = 0x0B;
inline constexpr std::uint8_t Rt = 0x0C;
inline constexpr std::uint8_t DpadUp = 0x0D;
inline constexpr std::uint8_t DpadDown = 0x0E;
inline constexpr std::uint8_t DpadLeft = 0x0F;
inline constexpr std::uint8_t DpadRight = 0x10;
inline constexpr bool is_valid(int button) noexcept { return button >= Min && button <= Max; }
}  // namespace gamepad_button

namespace hotkey_preset {
inline constexpr std::uint16_t VolumeUp = 0x0001;
inline constexpr std::uint16_t VolumeDown = 0x0002;
inline constexpr std::uint16_t VolumeMute = 0x0003;
inline constexpr std::uint16_t PlayPause = 0x0004;
inline constexpr std::uint16_t MediaPrev = 0x0005;
inline constexpr std::uint16_t MediaNext = 0x0006;
inline constexpr std::uint16_t PageUp = 0x0007;
inline constexpr std::uint16_t PageDown = 0x0008;
inline constexpr std::uint16_t F5 = 0x0009;
inline constexpr std::uint16_t Esc = 0x000A;
inline constexpr std::uint16_t WinD = 0x000B;
}  // namespace hotkey_preset

}  // namespace fennec::protocol
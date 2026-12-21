// Typed protocol messages (v2.0). Field types are wire-oriented: UTF-8 text is
// std::string bytes, binary payloads are std::vector<uint8_t>. Conversion to QString
// happens at the domain/UI boundary.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <variant>
#include <vector>

namespace fennec::protocol {

struct Hello {
    std::uint16_t version = 0;
    std::uint32_t caps = 0;
    std::string name;
};

struct Ready {};

struct MouseMove {
    std::int16_t dx = 0;
    std::int16_t dy = 0;
};

struct MouseButton {
    std::uint8_t button = 0;
    std::uint8_t action = 0;
};

struct MouseScroll {
    std::int8_t dx = 0;
    std::int8_t dy = 0;
};

struct Key {
    std::uint8_t code = 0;    // HID usage id
    std::uint8_t action = 0;  // press_action::Down/Up
    std::uint8_t mods = 0;    // key_mods bits
};

struct Text {
    bool fin = false;
    std::vector<std::uint8_t> data;  // UTF-8 bytes (split on code-point boundary)
};

struct Hotkey {
    std::uint16_t preset_id = 0;
};

struct HotkeyStep {
    std::uint8_t mods = 0;
    std::uint16_t vk = 0;
};

struct HotkeyKeys {
    std::vector<HotkeyStep> steps;
};

struct GamepadTap {
    std::uint8_t button = 0;
};

struct GamepadBtn {
    std::uint8_t button = 0;
    bool down = false;
};

struct GamepadAxis {
    std::int16_t x = 0;
    std::int16_t y = 0;
};

struct TaskbarItemInfo {
    std::int64_t id = 0;
    std::uint8_t state = 0;
    std::string icon_id;  // 32 lowercase hex chars
    std::string title;    // UTF-8
};

struct TaskbarSync {
    std::vector<TaskbarItemInfo> items;
};

struct TaskbarAction {
    std::int64_t id = 0;
    std::uint8_t action = 0;
};

struct TaskbarIconRequest {
    std::string icon_id;
};

struct TaskbarIcon {
    std::string icon_id;
    bool fin = false;
    std::vector<std::uint8_t> data;  // PNG chunk
};

// TILE_SYNC (v2.2): one fragment of the tile-board layout document. All fragments of
// one revision share total/revision and are sent contiguously; FIN means the document
// reached total bytes and is ready to parse.
struct TileSync {
    std::uint32_t revision = 0;
    std::uint32_t total = 0;
    std::uint16_t offset = 0;
    bool fin = false;
    std::vector<std::uint8_t> data;
};

struct TileAction {
    std::string board_id;  // 32 lowercase hex
    std::uint16_t tile_id = 0;
};

struct TileResult {
    std::string board_id;
    std::uint16_t tile_id = 0;
    std::uint8_t result = 0;  // tile::result
};

struct TileIconRequest {
    std::string icon_id;
};

struct TileIcon {
    std::string icon_id;
    std::uint32_t total = 0;
    bool fin = false;
    bool error = false;
    std::vector<std::uint8_t> data;
};

struct ClipboardSet {
    bool fin = false;
    std::vector<std::uint8_t> data;  // UTF-8 bytes
};

// MSG_TEXT: one fragment of a UTF-8 message. id = (unix_ms << 16) | counter; all
// fragments of one message share id/total and are sent contiguously.
struct MsgText {
    std::uint64_t id = 0;
    std::uint64_t sent_at_ms = 0;
    std::uint32_t total = 0;
    bool fin = false;
    std::vector<std::uint8_t> data;
};

// MSG_DELIVERED: batched delivery acknowledgement (1..32 ids per frame).
struct MsgDelivered {
    std::vector<std::uint64_t> ids;
};

// MSG_FILE_OFFER: full attachment metadata in one frame.
struct MsgFileOffer {
    std::uint64_t message_id = 0;  // 0 for folder downloads
    std::uint32_t transfer_id = 0;
    std::uint64_t sent_at_ms = 0;
    std::uint8_t purpose = 0;      // attachment::purpose::Chat/FolderDownload
    std::string name;              // UTF-8
    std::int64_t size = 0;
    std::array<std::uint8_t, 32> sha256{};
    std::string caption;           // UTF-8, may be empty
};

struct MsgFileAccept {
    std::uint32_t transfer_id = 0;
    std::uint8_t result = 0;
};

struct MsgFileData {
    std::uint32_t transfer_id = 0;
    std::vector<std::uint8_t> data;
};

struct MsgFileCancel {
    std::uint32_t transfer_id = 0;
    std::uint8_t reason = 0;
};

struct MsgFileResult {
    std::uint32_t transfer_id = 0;
    std::uint8_t result = 0;
};

// Reserved P1; received frames are ignored.
struct MsgTyping {
    bool typing = false;
};

struct AudioReq {
    bool on = false;
};

struct AudioCfg {
    std::uint8_t codec = 1;
    std::uint32_t sample_rate = 0;
    std::uint8_t channels = 0;
    std::uint16_t bitrate_kbps = 0;
    std::vector<std::uint8_t> asc;
};

struct AudioData {
    std::vector<std::uint8_t> data;
};

struct AudioStat {
    std::uint16_t buffered_ms = 0;
    std::uint16_t underrun_count = 0;
    std::uint16_t dropped_frames = 0;
};

struct AudioStop {
    std::uint8_t reason = 0;
};

struct ClipboardImage {
    std::uint32_t id = 0;
    std::uint32_t total = 0;
    bool fin = false;
    std::vector<std::uint8_t> data;
};

struct ClipboardImageAck {
    std::uint32_t id = 0;
    std::uint8_t result = 0;
};

struct ClipboardPaste {
    std::uint32_t id = 0;
    std::uint8_t kind = 0;
    std::uint32_t total = 0;
    bool fin = false;
    std::vector<std::uint8_t> data;
};

struct ClipboardPasteAck {
    std::uint32_t id = 0;
    std::uint8_t result = 0;
};

// V3 dual clipboard tables. Metadata is shared by snapshots and deltas; preview is
// UTF-8 capped at clipboard_table::MaxPreviewBytes on the wire.
struct ClipboardTableEntry {
    std::uint64_t id = 0;
    std::uint8_t kind = 0;
    std::uint8_t flags = 0;  // clipboard_table::EntryFlag*
    std::uint64_t created_at_ms = 0;
    std::uint32_t size_bytes = 0;
    std::uint16_t width = 0;
    std::uint16_t height = 0;
    std::array<std::uint8_t, 32> sha256{};
    std::string preview;
};

// CLIPBOARD_TABLE_SNAPSHOT (0x80): one page of source-table metadata. The table is
// ordered by pin-first then newest-first; start/total address the whole table.
struct ClipboardTableSnapshot {
    std::uint8_t table = 0;
    std::uint64_t revision = 0;
    std::uint16_t start = 0;
    std::uint16_t total = 0;
    std::uint8_t flags = 0;  // reserved
    std::vector<ClipboardTableEntry> entries;
};

// CLIPBOARD_TABLE_DELTA (0x81): one source-table mutation. ADD/UPDATE/PIN/UNPIN carry
// metadata; REMOVE/CLEAR/TRIM/RESET carry only id (0 for the last three).
struct ClipboardTableDelta {
    std::uint8_t table = 0;
    std::uint64_t revision = 0;
    std::uint8_t action = 0;  // clipboard_table::delta_action
    std::uint64_t id = 0;
    ClipboardTableEntry entry;
};

// CLIPBOARD_TABLE_ITEM_REQ (0x82): mirror asks the source for full text/PNG content.
struct ClipboardTableItemRequest {
    std::uint32_t req_id = 0;
    std::uint8_t table = 0;
    std::uint64_t id = 0;
    std::uint8_t kind = 0;
    std::array<std::uint8_t, 32> sha256{};
    std::uint8_t flags = 0;  // reserved
};

// CLIPBOARD_TABLE_ITEM (0x83): content chunk. ERROR frames carry no data/hash.
struct ClipboardTableItem {
    std::uint32_t req_id = 0;
    std::uint8_t table = 0;
    std::uint64_t id = 0;
    std::uint8_t kind = 0;
    std::uint32_t total = 0;
    std::array<std::uint8_t, 32> sha256{};
    bool fin = false;
    bool error = false;
    std::vector<std::uint8_t> data;
};

struct ClipboardTableItemAck {
    std::uint32_t req_id = 0;
    std::uint8_t table = 0;
    std::uint64_t id = 0;
    std::uint8_t result = 0;  // clipboard_table::result
};

// CLIPBOARD_TABLE_OP (0x85): mirror asks the source to pin/unpin/remove/clear or to
// resend a snapshot. Source executes and broadcasts the matching DELTA.
struct ClipboardTableOp {
    std::uint32_t req_id = 0;
    std::uint8_t table = 0;
    std::uint8_t action = 0;  // clipboard_table::op_action
    std::uint64_t id = 0;
};

struct ClipboardTableResult {
    std::uint32_t req_id = 0;
    std::uint8_t table = 0;
    std::uint8_t action = 0;
    std::uint8_t result = 0;
    std::uint64_t revision = 0;
};

// Android -> PC: paste a cached entry at the PC cursor.
struct ClipboardPasteByEntry {
    std::uint32_t req_id = 0;
    std::uint8_t table = 0;
    std::uint64_t id = 0;
    std::uint8_t flags = 0;  // clipboard_table::PasteFlag*
};

struct ClipboardPasteResult {
    std::uint32_t req_id = 0;
    std::uint8_t table = 0;
    std::uint64_t id = 0;
    std::uint8_t result = 0;
};

// PC -> Android: write a cached entry to the Android system clipboard.
struct ClipboardApplyEntry {
    std::uint32_t req_id = 0;
    std::uint8_t table = 0;
    std::uint64_t id = 0;
    std::uint8_t flags = 0;
};

struct ClipboardApplyResult {
    std::uint32_t req_id = 0;
    std::uint8_t table = 0;
    std::uint64_t id = 0;
    std::uint8_t result = 0;
};

// Android -> PC: write a text/page draft to the PC clipboard (no paste injection).
struct ClipboardApplyContent {
    std::uint32_t req_id = 0;
    std::uint8_t kind = 0;
    std::uint32_t total = 0;
    bool fin = false;
    std::vector<std::uint8_t> data;
};

struct ClipboardContentResult {
    std::uint32_t req_id = 0;
    std::uint8_t result = 0;
};

// Android -> PC: one-time import of a legacy local-history entry into the PC table.
struct ClipboardTableImport {
    std::uint32_t req_id = 0;
    std::uint8_t kind = 0;
    std::uint64_t created_at_ms = 0;
    std::uint32_t total = 0;
    std::array<std::uint8_t, 32> sha256{};
    bool fin = false;
    std::vector<std::uint8_t> data;
};

struct ClipboardTableImportResult {
    std::uint32_t req_id = 0;
    std::uint8_t result = 0;
    std::uint64_t id = 0;  // new PC-table entry id on OK
};

struct MicReq {
    bool on = false;
};

struct MicCfg {
    std::uint8_t codec = 1;
    std::uint32_t sample_rate = 0;
    std::uint8_t channels = 0;
    std::uint16_t bitrate_kbps = 0;
    std::vector<std::uint8_t> asc;
};

struct MicData {
    std::vector<std::uint8_t> data;
};

struct MicStat {
    std::uint16_t buffered_ms = 0;
    std::uint16_t underrun_count = 0;
    std::uint16_t dropped_frames = 0;
};

struct MicStop {
    std::uint8_t reason = 0;
};

struct FolderRootInfo {
    std::string id;  // 32 lowercase hex
    bool available = false;
    std::string name;
    std::string path;
    std::uint16_t item_count = 0;
    bool writable = false;    // v2.1: phone may write/delete in this root
    bool sync_ready = false;  // v2.1: sync service available for this root
};

struct FolderSync {
    std::vector<FolderRootInfo> roots;
};

struct FolderListRequest {
    std::uint16_t req_id = 0;
    std::string root_id;
    std::uint16_t start_index = 0;
    std::string relative_path;
};

struct FolderEntryInfo {
    std::string name;
    std::uint8_t flags = 0;
    std::uint64_t size = 0;
    std::uint32_t mtime = 0;
    std::string thumb_id;
};

struct FolderList {
    std::uint16_t req_id = 0;
    std::string root_id;
    std::uint16_t start_index = 0;
    std::uint16_t total = 0;
    std::uint8_t result = 0;
    std::uint8_t flags = 0;
    std::vector<FolderEntryInfo> entries;
};

struct FolderAction {
    std::uint16_t req_id = 0;
    std::string root_id;
    std::uint8_t action = 0;
    std::string relative_path;
};

struct FolderResult {
    std::uint16_t req_id = 0;
    std::uint8_t action = 0;
    std::uint8_t result = 0;
};

struct FolderThumbRequest {
    std::string thumb_id;
};

struct FolderThumb {
    std::string thumb_id;
    bool fin = false;
    std::vector<std::uint8_t> data;
};

struct FolderPreviewRequest {
    std::uint16_t req_id = 0;
    std::string root_id;
    std::uint8_t kind = 0;
    std::string relative_path;
};

struct FolderPreview {
    std::uint16_t req_id = 0;
    std::uint8_t kind = 0;
    std::uint32_t total = 0;
    bool fin = false;
    bool truncated = false;
    std::vector<std::uint8_t> data;
};

// Two-way folder sync (v2.1 / 0.41.0).
struct SyncChanged {
    std::string root_id;
    std::uint32_t generation = 0;
};

struct SyncBegin {
    std::uint32_t session_id = 0;
    std::string root_id;
    std::uint8_t flags = 0;
};

struct SyncBeginAck {
    std::uint32_t session_id = 0;
    std::string root_id;
    std::uint8_t result = 0;
    std::uint32_t generation = 0;
};

struct SyncManifestEntry {
    std::string path;
    bool is_dir = false;
    std::int64_t size = 0;
    std::int64_t mtime_ms = 0;
};

struct SyncManifest {
    std::uint32_t session_id = 0;
    std::uint32_t generation = 0;
    std::uint16_t seq = 0;
    std::uint16_t total = 0;
    bool fin = false;
    bool truncated = false;
    bool case_collision = false;
    std::vector<SyncManifestEntry> entries;
};

struct SyncHashItem {
    std::string path;
    std::array<std::uint8_t, 32> sha256{};
};

struct SyncHashReq {
    std::uint32_t session_id = 0;
    std::uint16_t req_id = 0;
    std::vector<std::string> paths;
};

struct SyncHash {
    std::uint32_t session_id = 0;
    std::uint16_t req_id = 0;
    std::vector<SyncHashItem> items;
};

struct SyncMkdir {
    std::uint32_t session_id = 0;
    std::uint16_t req_id = 0;
    std::vector<std::string> paths;
};

struct SyncDelete {
    std::uint32_t session_id = 0;
    std::uint16_t req_id = 0;
    std::vector<std::string> paths;
};

struct SyncOpResult {
    std::uint32_t session_id = 0;
    std::uint16_t req_id = 0;
    std::uint8_t op = 0;
    std::uint8_t result = 0;
    std::uint16_t failed = 0;
};

struct SyncPullReq {
    std::uint32_t session_id = 0;
    std::uint32_t xfer_id = 0;
    std::string path;
    std::int64_t expected_size = 0;
    std::int64_t expected_mtime_ms = 0;
};

struct SyncPullBegin {
    std::uint32_t session_id = 0;
    std::uint32_t xfer_id = 0;
    std::string path;
    std::int64_t size = 0;
    std::int64_t mtime_ms = 0;
    std::array<std::uint8_t, 32> sha256{};
    std::int64_t offset = 0;
};

struct SyncPushBegin {
    std::uint32_t session_id = 0;
    std::uint32_t xfer_id = 0;
    std::string path;
    std::int64_t size = 0;
    std::int64_t mtime_ms = 0;
    std::array<std::uint8_t, 32> sha256{};
    std::uint8_t flags = 0;
};

struct SyncFileAccept {
    std::uint32_t session_id = 0;
    std::uint32_t xfer_id = 0;
    std::uint8_t result = 0;
};

struct SyncFileData {
    std::uint32_t session_id = 0;
    std::uint32_t xfer_id = 0;
    std::int64_t offset = 0;
    bool fin = false;
    std::vector<std::uint8_t> data;
};

struct SyncFileResult {
    std::uint32_t session_id = 0;
    std::uint32_t xfer_id = 0;
    std::uint8_t result = 0;
    std::string detail;
};

struct SyncEnd {
    std::uint32_t session_id = 0;
    std::uint8_t result = 0;
    std::uint32_t added = 0;
    std::uint32_t updated = 0;
    std::uint32_t deleted = 0;
    std::uint32_t conflicts = 0;
    std::uint32_t failed = 0;
};

struct SyncCancel {
    std::uint32_t session_id = 0;
};

struct LanInfo {
    std::uint8_t flags = 0;
    std::uint16_t port = 0;
    std::string pc_id;
    std::string name;
    std::vector<std::string> addresses;
};

struct LanInfoRequest {};

struct Ping {
    std::int64_t timestamp = 0;
};

struct Pong {
    std::int64_t timestamp = 0;
};

struct Bye {
    std::uint8_t reason = 0;
};

struct Unknown {
    std::uint8_t type = 0;
    std::vector<std::uint8_t> payload;
};

using Message = std::variant<
    Hello, Ready, MouseMove, MouseButton, MouseScroll, Key, Text, Hotkey, HotkeyKeys,
    GamepadTap, GamepadBtn, GamepadAxis, TaskbarSync, TaskbarAction, TaskbarIconRequest,
    TaskbarIcon, TileSync, TileAction, TileResult, TileIconRequest, TileIcon, ClipboardSet, MsgText, MsgDelivered, MsgFileOffer, MsgFileAccept,
    MsgFileData, MsgFileCancel, MsgFileResult, MsgTyping, AudioReq, AudioCfg, AudioData,
    AudioStat, AudioStop, ClipboardImage, ClipboardImageAck, ClipboardPaste,
    ClipboardPasteAck, MicReq, MicCfg, MicData, MicStat, MicStop, FolderSync,
    FolderListRequest, FolderList, FolderAction, FolderResult, FolderThumbRequest, FolderThumb,
    FolderPreviewRequest, FolderPreview, SyncChanged, SyncBegin, SyncBeginAck, SyncManifest,
    SyncHashReq, SyncHash, SyncMkdir, SyncDelete, SyncOpResult, SyncPullReq, SyncPullBegin,
    SyncPushBegin, SyncFileAccept, SyncFileData, SyncFileResult, SyncEnd, SyncCancel,
    LanInfo, LanInfoRequest, Ping, Pong, Bye,
    ClipboardTableSnapshot, ClipboardTableDelta, ClipboardTableItemRequest,
    ClipboardTableItem, ClipboardTableItemAck, ClipboardTableOp, ClipboardTableResult,
    ClipboardPasteByEntry, ClipboardPasteResult, ClipboardApplyEntry, ClipboardApplyResult,
    ClipboardApplyContent, ClipboardContentResult, ClipboardTableImport,
    ClipboardTableImportResult, Unknown>;

struct ParsedFrame {
    std::uint8_t seq = 0;
    Message message;
};

std::uint8_t type_of(const Message& message) noexcept;

}  // namespace fennec::protocol
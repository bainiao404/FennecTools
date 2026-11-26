// Typed protocol messages — ported from Messages.cs (protocol v1.12).
// Field types are wire-oriented: UTF-8 text is std::string bytes, binary payloads are
// std::vector<uint8_t>. Conversion to QString happens at the domain/UI boundary.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <variant>
#include <vector>

namespace st::protocol {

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

struct ClipboardSet {
    bool fin = false;
    std::vector<std::uint8_t> data;  // UTF-8 bytes
};

struct FileOffer {
    std::uint8_t transfer_id = 0;
    std::string name;  // UTF-8
    std::int64_t size = 0;
    std::array<std::uint8_t, 32> sha256{};
};

struct FileAccept {
    std::uint8_t transfer_id = 0;
    std::uint8_t result = 0;
};

struct FileData {
    std::uint8_t transfer_id = 0;
    std::vector<std::uint8_t> data;
};

struct FileCancel {
    std::uint8_t transfer_id = 0;
    std::uint8_t reason = 0;
};

struct FileResult {
    std::uint8_t transfer_id = 0;
    std::uint8_t result = 0;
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
    TaskbarIcon, ClipboardSet, FileOffer, FileAccept, FileData, FileCancel, FileResult,
    AudioReq, AudioCfg, AudioData, AudioStat, AudioStop, ClipboardImage, ClipboardImageAck,
    ClipboardPaste, ClipboardPasteAck, MicReq, MicCfg, MicData, MicStat, MicStop, FolderSync,
    FolderListRequest, FolderList, FolderAction, FolderResult, FolderThumbRequest, FolderThumb,
    FolderPreviewRequest, FolderPreview, LanInfo, LanInfoRequest, Ping, Pong, Bye, Unknown>;

struct ParsedFrame {
    std::uint8_t seq = 0;
    Message message;
};

std::uint8_t type_of(const Message& message) noexcept;

}  // namespace st::protocol
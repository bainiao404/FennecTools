// Shared codec machinery: binary Reader/Writer, field validation helpers, and the
// per-family encode/decode entry points. Internal to fennec_protocol.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "fennec/protocol/codec.h"

namespace fennec::protocol::codec_detail {

using Bytes = std::vector<std::uint8_t>;

class EncodeError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class DecodeError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class Writer {
public:
    void u8(std::uint8_t v) { b_.push_back(v); }
    void u16(std::uint16_t v) {
        b_.push_back(static_cast<std::uint8_t>(v & 0xFF));
        b_.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
    }
    void u32(std::uint32_t v) {
        for (int i = 0; i < 4; ++i) b_.push_back(static_cast<std::uint8_t>((v >> (8 * i)) & 0xFF));
    }
    void u64(std::uint64_t v) {
        for (int i = 0; i < 8; ++i) b_.push_back(static_cast<std::uint8_t>((v >> (8 * i)) & 0xFF));
    }
    void i16(std::int16_t v) { u16(static_cast<std::uint16_t>(v)); }
    void i64(std::int64_t v) { u64(static_cast<std::uint64_t>(v)); }
    void raw(std::span<const std::uint8_t> data) { b_.insert(b_.end(), data.begin(), data.end()); }
    void str(std::string_view s) {
        b_.insert(b_.end(), reinterpret_cast<const std::uint8_t*>(s.data()),
                  reinterpret_cast<const std::uint8_t*>(s.data()) + s.size());
    }
    void hex16(std::string_view hex, std::string_view what) {
        auto bytes = hex_to_16_or_throw(hex, what);
        raw(std::span<const std::uint8_t>(bytes.data(), bytes.size()));
    }
    const Bytes& bytes() const noexcept { return b_; }
    Bytes take() && { return std::move(b_); }

private:
    static Bytes hex_to_16_or_throw(std::string_view hex, std::string_view what) {
        if (hex.size() != 32) {
            throw EncodeError(std::string(what) + " must be 32 hex chars, got " +
                              std::to_string(hex.size()));
        }
        Bytes out(16);
        for (std::size_t i = 0; i < 16; ++i) {
            const auto hi = hex_value(hex[i * 2], what);
            const auto lo = hex_value(hex[i * 2 + 1], what);
            out[i] = static_cast<std::uint8_t>((hi << 4) | lo);
        }
        return out;
    }

    static int hex_value(char c, std::string_view what) {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        throw EncodeError(std::string(what) + " contains invalid hex char");
    }

    Bytes b_;
};

class Reader {
public:
    explicit Reader(std::span<const std::uint8_t> p) : p_(p) {}

    std::uint8_t u8() {
        require(1);
        return p_[i_++];
    }
    std::uint16_t u16() {
        require(2);
        const auto v = static_cast<std::uint16_t>(p_[i_] | (p_[i_ + 1] << 8));
        i_ += 2;
        return v;
    }
    std::uint32_t u32() {
        require(4);
        std::uint32_t v = 0;
        for (int n = 0; n < 4; ++n) v |= static_cast<std::uint32_t>(p_[i_ + n]) << (8 * n);
        i_ += 4;
        return v;
    }
    std::uint64_t u64() {
        require(8);
        std::uint64_t v = 0;
        for (int n = 0; n < 8; ++n) v |= static_cast<std::uint64_t>(p_[i_ + n]) << (8 * n);
        i_ += 8;
        return v;
    }
    std::int16_t i16() { return static_cast<std::int16_t>(u16()); }
    std::int64_t i64() { return static_cast<std::int64_t>(u64()); }
    std::span<const std::uint8_t> take(std::size_t n) {
        require(n);
        const auto s = p_.subspan(i_, n);
        i_ += n;
        return s;
    }
    std::string str(std::size_t n) {
        const auto s = take(n);
        return std::string(reinterpret_cast<const char*>(s.data()), s.size());
    }
    std::string hex16() { return bytes_to_hex(take(16)); }
    std::size_t remaining() const noexcept { return p_.size() - i_; }
    std::size_t size() const noexcept { return p_.size(); }
    void end(std::string_view what) const {
        if (i_ != p_.size()) {
            throw DecodeError(std::string(what) + ": " + std::to_string(p_.size() - i_) +
                              " trailing bytes");
        }
    }
    void expect_size(std::size_t expected, std::string_view what) const {
        if (p_.size() != expected) {
            throw DecodeError(std::string(what) + ": payload length " +
                              std::to_string(p_.size()) + " != " +
                              std::to_string(expected));
        }
    }

private:
    void require(std::size_t n) const {
        if (n > p_.size() - i_) throw DecodeError("payload truncated");
    }

    std::span<const std::uint8_t> p_;
    std::size_t i_ = 0;
};

// ---------------------------------------------------------------------------
// Shared helpers
// ---------------------------------------------------------------------------

void require_max(std::size_t value, std::size_t max, std::string_view what);
void require_range(int value, int lo, int hi, std::string_view what);
Bytes encode_fragment(bool fin, const Bytes& data);

struct Fragment {
    bool fin = false;
    Bytes data;
};

Bytes decode_rest(Reader& r);
Fragment decode_fragment_rest(Reader& r, std::string_view what);
void require_sync_path(std::string_view path, std::string_view what);
std::string read_sync_path(Reader& r, std::string_view what);
void write_sync_path(Writer& w, std::string_view path, std::string_view what);

struct PathBatch {
    std::uint32_t session_id = 0;
    std::uint16_t req_id = 0;
    std::vector<std::string> paths;
};

PathBatch decode_path_batch(Reader& r, std::string_view what);
Bytes path_batch(std::uint32_t session_id, std::uint16_t req_id,
                 const std::vector<std::string>& paths, std::string_view what);
std::array<std::uint8_t, 4> parse_ipv4(std::string_view value, std::string_view what);
std::string format_ipv4(std::span<const std::uint8_t, 4> b);

// Clipboard table validation and entry decoding shared by the table messages.
void require_table(std::uint8_t table, std::string_view what);
void require_kind(std::uint8_t kind, std::string_view what);
void require_result(std::uint8_t result, std::string_view what);
ClipboardTableEntry decode_entry_metadata(Reader& r, std::string_view what, bool with_id);

// Payload encoders / decoders, grouped by message family in codec_*.cpp.
Bytes encode_audio_cfg(const AudioCfg&);
Bytes encode_audio_data(const AudioData&);
Bytes encode_audio_req(const AudioReq&);
Bytes encode_audio_stat(const AudioStat&);
Bytes encode_audio_stop(const AudioStop&);
Bytes encode_bye(const Bye&);
Bytes encode_clipboard_apply_content(const ClipboardApplyContent&);
Bytes encode_clipboard_apply_entry(const ClipboardApplyEntry&);
Bytes encode_clipboard_apply_result(const ClipboardApplyResult&);
Bytes encode_clipboard_content_result(const ClipboardContentResult&);
Bytes encode_clipboard_image(const ClipboardImage&);
Bytes encode_clipboard_image_ack(const ClipboardImageAck&);
Bytes encode_clipboard_paste(const ClipboardPaste&);
Bytes encode_clipboard_paste_ack(const ClipboardPasteAck&);
Bytes encode_clipboard_paste_by_entry(const ClipboardPasteByEntry&);
Bytes encode_clipboard_paste_result(const ClipboardPasteResult&);
Bytes encode_clipboard_set(const ClipboardSet&);
Bytes encode_clipboard_table_delta(const ClipboardTableDelta&);
Bytes encode_clipboard_table_import(const ClipboardTableImport&);
Bytes encode_clipboard_table_import_result(const ClipboardTableImportResult&);
Bytes encode_clipboard_table_item(const ClipboardTableItem&);
Bytes encode_clipboard_table_item_ack(const ClipboardTableItemAck&);
Bytes encode_clipboard_table_item_request(const ClipboardTableItemRequest&);
Bytes encode_clipboard_table_op(const ClipboardTableOp&);
Bytes encode_clipboard_table_result(const ClipboardTableResult&);
Bytes encode_clipboard_table_snapshot(const ClipboardTableSnapshot&);
Bytes encode_folder_action(const FolderAction&);
Bytes encode_folder_list(const FolderList&);
Bytes encode_folder_list_request(const FolderListRequest&);
Bytes encode_folder_preview(const FolderPreview&);
Bytes encode_folder_preview_request(const FolderPreviewRequest&);
Bytes encode_folder_result(const FolderResult&);
Bytes encode_folder_sync(const FolderSync&);
Bytes encode_folder_thumb(const FolderThumb&);
Bytes encode_folder_thumb_request(const FolderThumbRequest&);
Bytes encode_gamepad_axis(const GamepadAxis&);
Bytes encode_gamepad_btn(const GamepadBtn&);
Bytes encode_gamepad_tap(const GamepadTap&);
Bytes encode_hello(const Hello&);
Bytes encode_hotkey(const Hotkey&);
Bytes encode_hotkey_keys(const HotkeyKeys&);
Bytes encode_key(const Key&);
Bytes encode_lan_info(const LanInfo&);
Bytes encode_lan_info_request(const LanInfoRequest&);
Bytes encode_mic_cfg(const MicCfg&);
Bytes encode_mic_data(const MicData&);
Bytes encode_mic_req(const MicReq&);
Bytes encode_mic_stat(const MicStat&);
Bytes encode_mic_stop(const MicStop&);
Bytes encode_mouse_button(const MouseButton&);
Bytes encode_mouse_move(const MouseMove&);
Bytes encode_mouse_scroll(const MouseScroll&);
Bytes encode_msg_delivered(const MsgDelivered&);
Bytes encode_msg_file_accept(const MsgFileAccept&);
Bytes encode_msg_file_cancel(const MsgFileCancel&);
Bytes encode_msg_file_data(const MsgFileData&);
Bytes encode_msg_file_offer(const MsgFileOffer&);
Bytes encode_msg_file_result(const MsgFileResult&);
Bytes encode_msg_text(const MsgText&);
Bytes encode_msg_typing(const MsgTyping&);
Bytes encode_ping(const Ping&);
Bytes encode_pong(const Pong&);
Bytes encode_ready(const Ready&);
Bytes encode_sync_begin(const SyncBegin&);
Bytes encode_sync_begin_ack(const SyncBeginAck&);
Bytes encode_sync_cancel(const SyncCancel&);
Bytes encode_sync_changed(const SyncChanged&);
Bytes encode_sync_delete(const SyncDelete&);
Bytes encode_sync_end(const SyncEnd&);
Bytes encode_sync_file_accept(const SyncFileAccept&);
Bytes encode_sync_file_data(const SyncFileData&);
Bytes encode_sync_file_result(const SyncFileResult&);
Bytes encode_sync_hash(const SyncHash&);
Bytes encode_sync_hash_req(const SyncHashReq&);
Bytes encode_sync_manifest(const SyncManifest&);
Bytes encode_sync_mkdir(const SyncMkdir&);
Bytes encode_sync_op_result(const SyncOpResult&);
Bytes encode_sync_pull_begin(const SyncPullBegin&);
Bytes encode_sync_pull_req(const SyncPullReq&);
Bytes encode_sync_push_begin(const SyncPushBegin&);
Bytes encode_taskbar_action(const TaskbarAction&);
Bytes encode_taskbar_icon(const TaskbarIcon&);
Bytes encode_taskbar_icon_request(const TaskbarIconRequest&);
Bytes encode_taskbar_sync(const TaskbarSync&);
Bytes encode_text(const Text&);
Bytes encode_tile_action(const TileAction&);
Bytes encode_tile_icon(const TileIcon&);
Bytes encode_tile_icon_request(const TileIconRequest&);
Bytes encode_tile_result(const TileResult&);
Bytes encode_tile_sync(const TileSync&);
Bytes encode_unknown(const Unknown&);
AudioCfg decode_audio_cfg(Reader& r);
AudioData decode_audio_data(Reader& r);
AudioReq decode_audio_req(Reader& r);
AudioStat decode_audio_stat(Reader& r);
AudioStop decode_audio_stop(Reader& r);
ClipboardApplyContent decode_clipboard_apply_content(Reader& r);
ClipboardApplyEntry decode_clipboard_apply_entry(Reader& r);
ClipboardApplyResult decode_clipboard_apply_result(Reader& r);
ClipboardContentResult decode_clipboard_content_result(Reader& r);
ClipboardImage decode_clipboard_image(Reader& r);
ClipboardImageAck decode_clipboard_image_ack(Reader& r);
ClipboardPaste decode_clipboard_paste(Reader& r);
ClipboardPasteAck decode_clipboard_paste_ack(Reader& r);
ClipboardPasteByEntry decode_clipboard_paste_by_entry(Reader& r);
ClipboardPasteResult decode_clipboard_paste_result(Reader& r);
ClipboardTableDelta decode_clipboard_table_delta(Reader& r);
ClipboardTableImport decode_clipboard_table_import(Reader& r);
ClipboardTableImportResult decode_clipboard_table_import_result(Reader& r);
ClipboardTableItem decode_clipboard_table_item(Reader& r);
ClipboardTableItemAck decode_clipboard_table_item_ack(Reader& r);
ClipboardTableItemRequest decode_clipboard_table_item_req(Reader& r);
ClipboardTableOp decode_clipboard_table_op(Reader& r);
ClipboardTableResult decode_clipboard_table_result(Reader& r);
ClipboardTableSnapshot decode_clipboard_table_snapshot(Reader& r);
FolderAction decode_folder_action(Reader& r);
FolderList decode_folder_list(Reader& r);
FolderListRequest decode_folder_list_request(Reader& r);
FolderPreview decode_folder_preview(Reader& r);
FolderPreviewRequest decode_folder_preview_req(Reader& r);
FolderResult decode_folder_result(Reader& r);
FolderSync decode_folder_sync(Reader& r);
FolderThumb decode_folder_thumb(Reader& r);
FolderThumbRequest decode_folder_thumb_req(Reader& r);
GamepadAxis decode_gamepad_axis(Reader& r);
GamepadBtn decode_gamepad_btn(Reader& r);
GamepadTap decode_gamepad_tap(Reader& r);
Hello decode_hello(Reader& r);
Hotkey decode_hotkey(Reader& r);
HotkeyKeys decode_hotkey_keys(Reader& r);
Key decode_key(Reader& r);
LanInfo decode_lan_info(Reader& r);
MicCfg decode_mic_cfg(Reader& r);
MicData decode_mic_data(Reader& r);
MicReq decode_mic_req(Reader& r);
MicStat decode_mic_stat(Reader& r);
MicStop decode_mic_stop(Reader& r);
MouseButton decode_mouse_button(Reader& r);
MouseMove decode_mouse_move(Reader& r);
MouseScroll decode_mouse_scroll(Reader& r);
MsgDelivered decode_msg_delivered(Reader& r);
MsgFileAccept decode_msg_file_accept(Reader& r);
MsgFileCancel decode_msg_file_cancel(Reader& r);
MsgFileData decode_msg_file_data(Reader& r);
MsgFileOffer decode_msg_file_offer(Reader& r);
MsgFileResult decode_msg_file_result(Reader& r);
MsgText decode_msg_text(Reader& r);
MsgTyping decode_msg_typing(Reader& r);
SyncBegin decode_sync_begin(Reader& r);
SyncBeginAck decode_sync_begin_ack(Reader& r);
SyncCancel decode_sync_cancel(Reader& r);
SyncChanged decode_sync_changed(Reader& r);
SyncDelete decode_sync_delete(Reader& r);
SyncEnd decode_sync_end(Reader& r);
SyncFileAccept decode_sync_file_accept(Reader& r);
SyncFileData decode_sync_file_data(Reader& r);
SyncFileResult decode_sync_file_result(Reader& r);
SyncHash decode_sync_hash(Reader& r);
SyncHashReq decode_sync_hash_req(Reader& r);
SyncManifest decode_sync_manifest(Reader& r);
SyncMkdir decode_sync_mkdir(Reader& r);
SyncOpResult decode_sync_op_result(Reader& r);
SyncPullBegin decode_sync_pull_begin(Reader& r);
SyncPullReq decode_sync_pull_req(Reader& r);
SyncPushBegin decode_sync_push_begin(Reader& r);
TaskbarAction decode_taskbar_action(Reader& r);
TaskbarIcon decode_taskbar_icon(Reader& r);
TaskbarIconRequest decode_taskbar_icon_req(Reader& r);
TaskbarSync decode_taskbar_sync(Reader& r);
TileAction decode_tile_action(Reader& r);
TileIcon decode_tile_icon(Reader& r);
TileIconRequest decode_tile_icon_req(Reader& r);
TileResult decode_tile_result(Reader& r);
TileSync decode_tile_sync(Reader& r);

}  // namespace fennec::protocol::codec_detail

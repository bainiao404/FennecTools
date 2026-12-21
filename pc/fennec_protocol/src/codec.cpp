#include "fennec/protocol/codec.h"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

#include "codec_detail.h"
#include "fennec/protocol/constants.h"

namespace fennec::protocol {

using namespace codec_detail;

namespace {

// PayloadEncoder maps the wire message variant onto the family encoders.
struct PayloadEncoder {
    Bytes operator()(const Hello& m) const { return encode_hello(m); }
    Bytes operator()(const Ready& m) const { return encode_ready(m); }
    Bytes operator()(const MouseMove& m) const { return encode_mouse_move(m); }
    Bytes operator()(const MouseButton& m) const { return encode_mouse_button(m); }
    Bytes operator()(const MouseScroll& m) const { return encode_mouse_scroll(m); }
    Bytes operator()(const Key& m) const { return encode_key(m); }
    Bytes operator()(const Text& m) const { return encode_text(m); }
    Bytes operator()(const Hotkey& m) const { return encode_hotkey(m); }
    Bytes operator()(const HotkeyKeys& m) const { return encode_hotkey_keys(m); }
    Bytes operator()(const GamepadTap& m) const { return encode_gamepad_tap(m); }
    Bytes operator()(const GamepadBtn& m) const { return encode_gamepad_btn(m); }
    Bytes operator()(const GamepadAxis& m) const { return encode_gamepad_axis(m); }
    Bytes operator()(const TaskbarSync& m) const { return encode_taskbar_sync(m); }
    Bytes operator()(const TaskbarAction& m) const { return encode_taskbar_action(m); }
    Bytes operator()(const TaskbarIconRequest& m) const { return encode_taskbar_icon_request(m); }
    Bytes operator()(const TaskbarIcon& m) const { return encode_taskbar_icon(m); }
    Bytes operator()(const TileSync& m) const { return encode_tile_sync(m); }
    Bytes operator()(const TileAction& m) const { return encode_tile_action(m); }
    Bytes operator()(const TileResult& m) const { return encode_tile_result(m); }
    Bytes operator()(const TileIconRequest& m) const { return encode_tile_icon_request(m); }
    Bytes operator()(const TileIcon& m) const { return encode_tile_icon(m); }
    Bytes operator()(const ClipboardSet& m) const { return encode_clipboard_set(m); }
    Bytes operator()(const MsgText& m) const { return encode_msg_text(m); }
    Bytes operator()(const MsgDelivered& m) const { return encode_msg_delivered(m); }
    Bytes operator()(const MsgFileOffer& m) const { return encode_msg_file_offer(m); }
    Bytes operator()(const MsgFileAccept& m) const { return encode_msg_file_accept(m); }
    Bytes operator()(const MsgFileData& m) const { return encode_msg_file_data(m); }
    Bytes operator()(const MsgFileCancel& m) const { return encode_msg_file_cancel(m); }
    Bytes operator()(const MsgFileResult& m) const { return encode_msg_file_result(m); }
    Bytes operator()(const MsgTyping& m) const { return encode_msg_typing(m); }
    Bytes operator()(const AudioReq& m) const { return encode_audio_req(m); }
    Bytes operator()(const AudioCfg& m) const { return encode_audio_cfg(m); }
    Bytes operator()(const AudioData& m) const { return encode_audio_data(m); }
    Bytes operator()(const AudioStat& m) const { return encode_audio_stat(m); }
    Bytes operator()(const AudioStop& m) const { return encode_audio_stop(m); }
    Bytes operator()(const ClipboardImage& m) const { return encode_clipboard_image(m); }
    Bytes operator()(const ClipboardImageAck& m) const { return encode_clipboard_image_ack(m); }
    Bytes operator()(const ClipboardPaste& m) const { return encode_clipboard_paste(m); }
    Bytes operator()(const ClipboardPasteAck& m) const { return encode_clipboard_paste_ack(m); }
    Bytes operator()(const MicReq& m) const { return encode_mic_req(m); }
    Bytes operator()(const MicCfg& m) const { return encode_mic_cfg(m); }
    Bytes operator()(const MicData& m) const { return encode_mic_data(m); }
    Bytes operator()(const MicStat& m) const { return encode_mic_stat(m); }
    Bytes operator()(const MicStop& m) const { return encode_mic_stop(m); }
    Bytes operator()(const FolderSync& m) const { return encode_folder_sync(m); }
    Bytes operator()(const FolderListRequest& m) const { return encode_folder_list_request(m); }
    Bytes operator()(const FolderList& m) const { return encode_folder_list(m); }
    Bytes operator()(const FolderAction& m) const { return encode_folder_action(m); }
    Bytes operator()(const FolderResult& m) const { return encode_folder_result(m); }
    Bytes operator()(const FolderThumbRequest& m) const { return encode_folder_thumb_request(m); }
    Bytes operator()(const FolderThumb& m) const { return encode_folder_thumb(m); }
    Bytes operator()(const FolderPreviewRequest& m) const { return encode_folder_preview_request(m); }
    Bytes operator()(const FolderPreview& m) const { return encode_folder_preview(m); }
    Bytes operator()(const SyncChanged& m) const { return encode_sync_changed(m); }
    Bytes operator()(const SyncBegin& m) const { return encode_sync_begin(m); }
    Bytes operator()(const SyncBeginAck& m) const { return encode_sync_begin_ack(m); }
    Bytes operator()(const SyncManifest& m) const { return encode_sync_manifest(m); }
    Bytes operator()(const SyncHashReq& m) const { return encode_sync_hash_req(m); }
    Bytes operator()(const SyncHash& m) const { return encode_sync_hash(m); }
    Bytes operator()(const SyncMkdir& m) const { return encode_sync_mkdir(m); }
    Bytes operator()(const SyncDelete& m) const { return encode_sync_delete(m); }
    Bytes operator()(const SyncOpResult& m) const { return encode_sync_op_result(m); }
    Bytes operator()(const SyncPullReq& m) const { return encode_sync_pull_req(m); }
    Bytes operator()(const SyncPullBegin& m) const { return encode_sync_pull_begin(m); }
    Bytes operator()(const SyncPushBegin& m) const { return encode_sync_push_begin(m); }
    Bytes operator()(const SyncFileAccept& m) const { return encode_sync_file_accept(m); }
    Bytes operator()(const SyncFileData& m) const { return encode_sync_file_data(m); }
    Bytes operator()(const SyncFileResult& m) const { return encode_sync_file_result(m); }
    Bytes operator()(const SyncEnd& m) const { return encode_sync_end(m); }
    Bytes operator()(const SyncCancel& m) const { return encode_sync_cancel(m); }
    Bytes operator()(const LanInfo& m) const { return encode_lan_info(m); }
    Bytes operator()(const LanInfoRequest& m) const { return encode_lan_info_request(m); }
    Bytes operator()(const Ping& m) const { return encode_ping(m); }
    Bytes operator()(const Pong& m) const { return encode_pong(m); }
    Bytes operator()(const Bye& m) const { return encode_bye(m); }
    Bytes operator()(const ClipboardTableSnapshot& m) const { return encode_clipboard_table_snapshot(m); }
    Bytes operator()(const ClipboardTableDelta& m) const { return encode_clipboard_table_delta(m); }
    Bytes operator()(const ClipboardTableItemRequest& m) const { return encode_clipboard_table_item_request(m); }
    Bytes operator()(const ClipboardTableItem& m) const { return encode_clipboard_table_item(m); }
    Bytes operator()(const ClipboardTableItemAck& m) const { return encode_clipboard_table_item_ack(m); }
    Bytes operator()(const ClipboardTableOp& m) const { return encode_clipboard_table_op(m); }
    Bytes operator()(const ClipboardTableResult& m) const { return encode_clipboard_table_result(m); }
    Bytes operator()(const ClipboardPasteByEntry& m) const { return encode_clipboard_paste_by_entry(m); }
    Bytes operator()(const ClipboardPasteResult& m) const { return encode_clipboard_paste_result(m); }
    Bytes operator()(const ClipboardApplyEntry& m) const { return encode_clipboard_apply_entry(m); }
    Bytes operator()(const ClipboardApplyResult& m) const { return encode_clipboard_apply_result(m); }
    Bytes operator()(const ClipboardApplyContent& m) const { return encode_clipboard_apply_content(m); }
    Bytes operator()(const ClipboardContentResult& m) const { return encode_clipboard_content_result(m); }
    Bytes operator()(const ClipboardTableImport& m) const { return encode_clipboard_table_import(m); }
    Bytes operator()(const ClipboardTableImportResult& m) const { return encode_clipboard_table_import_result(m); }
    Bytes operator()(const Unknown& m) const { return encode_unknown(m); }
};

Message decode_payload(std::uint8_t type, std::span<const std::uint8_t> payload) {
    Reader r(payload);
    switch (static_cast<MsgType>(type)) {
        case MsgType::Hello: return decode_hello(r);
        case MsgType::Ready:
            r.expect_size(0, "READY");
            return Ready{};
        case MsgType::MouseMove: return decode_mouse_move(r);
        case MsgType::MouseButton: return decode_mouse_button(r);
        case MsgType::MouseScroll: return decode_mouse_scroll(r);
        case MsgType::Key: return decode_key(r);
        case MsgType::Text: {
            const auto f = decode_fragment_rest(r, "TEXT");
            return Text{f.fin, std::move(f.data)};
        }
        case MsgType::Hotkey: return decode_hotkey(r);
        case MsgType::HotkeyKeys: return decode_hotkey_keys(r);
        case MsgType::GamepadTap: return decode_gamepad_tap(r);
        case MsgType::GamepadBtn: return decode_gamepad_btn(r);
        case MsgType::GamepadAxis: return decode_gamepad_axis(r);
        case MsgType::TaskbarSync: return decode_taskbar_sync(r);
        case MsgType::TaskbarAction: return decode_taskbar_action(r);
        case MsgType::TaskbarIconReq: return decode_taskbar_icon_req(r);
        case MsgType::TaskbarIcon: return decode_taskbar_icon(r);
        case MsgType::TileSync: return decode_tile_sync(r);
        case MsgType::TileAction: return decode_tile_action(r);
        case MsgType::TileResult: return decode_tile_result(r);
        case MsgType::TileIconReq: return decode_tile_icon_req(r);
        case MsgType::TileIcon: return decode_tile_icon(r);
        case MsgType::ClipboardTableSnapshot: return decode_clipboard_table_snapshot(r);
        case MsgType::ClipboardTableDelta: return decode_clipboard_table_delta(r);
        case MsgType::ClipboardTableItemReq: return decode_clipboard_table_item_req(r);
        case MsgType::ClipboardTableItem: return decode_clipboard_table_item(r);
        case MsgType::ClipboardTableItemAck: return decode_clipboard_table_item_ack(r);
        case MsgType::ClipboardTableOp: return decode_clipboard_table_op(r);
        case MsgType::ClipboardTableResult: return decode_clipboard_table_result(r);
        case MsgType::ClipboardPasteByEntry: return decode_clipboard_paste_by_entry(r);
        case MsgType::ClipboardPasteResult: return decode_clipboard_paste_result(r);
        case MsgType::ClipboardApplyEntry: return decode_clipboard_apply_entry(r);
        case MsgType::ClipboardApplyResult: return decode_clipboard_apply_result(r);
        case MsgType::ClipboardApplyContent: return decode_clipboard_apply_content(r);
        case MsgType::ClipboardContentResult: return decode_clipboard_content_result(r);
        case MsgType::ClipboardTableImport: return decode_clipboard_table_import(r);
        case MsgType::ClipboardTableImportResult: return decode_clipboard_table_import_result(r);
        case MsgType::ClipboardSet: {
            const auto f = decode_fragment_rest(r, "CLIPBOARD_SET");
            return ClipboardSet{f.fin, std::move(f.data)};
        }
        case MsgType::MsgText: return decode_msg_text(r);
        case MsgType::MsgDelivered: return decode_msg_delivered(r);
        case MsgType::MsgFileOffer: return decode_msg_file_offer(r);
        case MsgType::MsgFileAccept: return decode_msg_file_accept(r);
        case MsgType::MsgFileData: return decode_msg_file_data(r);
        case MsgType::MsgFileCancel: return decode_msg_file_cancel(r);
        case MsgType::MsgFileResult: return decode_msg_file_result(r);
        case MsgType::MsgTyping: return decode_msg_typing(r);
        case MsgType::AudioReq: return decode_audio_req(r);
        case MsgType::AudioCfg: return decode_audio_cfg(r);
        case MsgType::AudioData: return decode_audio_data(r);
        case MsgType::AudioStat: return decode_audio_stat(r);
        case MsgType::AudioStop: return decode_audio_stop(r);
        case MsgType::ClipboardImage: return decode_clipboard_image(r);
        case MsgType::ClipboardImageAck: return decode_clipboard_image_ack(r);
        case MsgType::ClipboardPaste: return decode_clipboard_paste(r);
        case MsgType::ClipboardPasteAck: return decode_clipboard_paste_ack(r);
        case MsgType::MicReq: return decode_mic_req(r);
        case MsgType::MicCfg: return decode_mic_cfg(r);
        case MsgType::MicData: return decode_mic_data(r);
        case MsgType::MicStat: return decode_mic_stat(r);
        case MsgType::MicStop: return decode_mic_stop(r);
        case MsgType::FolderSync: return decode_folder_sync(r);
        case MsgType::FolderListReq: return decode_folder_list_request(r);
        case MsgType::FolderList: return decode_folder_list(r);
        case MsgType::FolderAction: return decode_folder_action(r);
        case MsgType::FolderResult: return decode_folder_result(r);
        case MsgType::FolderThumbReq: return decode_folder_thumb_req(r);
        case MsgType::FolderThumb: return decode_folder_thumb(r);
        case MsgType::FolderPreviewReq: return decode_folder_preview_req(r);
        case MsgType::FolderPreview: return decode_folder_preview(r);
        case MsgType::SyncChanged: return decode_sync_changed(r);
        case MsgType::SyncBegin: return decode_sync_begin(r);
        case MsgType::SyncBeginAck: return decode_sync_begin_ack(r);
        case MsgType::SyncManifest: return decode_sync_manifest(r);
        case MsgType::SyncHashReq: return decode_sync_hash_req(r);
        case MsgType::SyncHash: return decode_sync_hash(r);
        case MsgType::SyncMkdir: return decode_sync_mkdir(r);
        case MsgType::SyncDelete: return decode_sync_delete(r);
        case MsgType::SyncOpResult: return decode_sync_op_result(r);
        case MsgType::SyncPullReq: return decode_sync_pull_req(r);
        case MsgType::SyncPullBegin: return decode_sync_pull_begin(r);
        case MsgType::SyncPushBegin: return decode_sync_push_begin(r);
        case MsgType::SyncFileAccept: return decode_sync_file_accept(r);
        case MsgType::SyncFileData: return decode_sync_file_data(r);
        case MsgType::SyncFileResult: return decode_sync_file_result(r);
        case MsgType::SyncEnd: return decode_sync_end(r);
        case MsgType::SyncCancel: return decode_sync_cancel(r);
        case MsgType::LanInfo: return decode_lan_info(r);
        case MsgType::LanInfoReq:
            r.expect_size(0, "LAN_INFO_REQ");
            return LanInfoRequest{};
        case MsgType::Ping: {
            r.expect_size(8, "PING");
            return Ping{r.i64()};
        }
        case MsgType::Pong: {
            r.expect_size(8, "PONG");
            return Pong{r.i64()};
        }
        case MsgType::Bye: {
            r.expect_size(1, "BYE");
            return Bye{r.u8()};
        }
        case MsgType::Unknown:
        default: return Unknown{type, Bytes(payload.begin(), payload.end())};
    }
}


}  // namespace

// Public API
// ---------------------------------------------------------------------------

std::string bytes_to_hex(std::span<const std::uint8_t> bytes) {
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (const auto b : bytes) {
        out.push_back(kHex[(b >> 4) & 0x0F]);
        out.push_back(kHex[b & 0x0F]);
    }
    return out;
}

Result<std::vector<std::uint8_t>> hex_to_16(std::string_view hex, std::string_view what) {
    if (hex.size() != 32) {
        return make_error(std::string(what) + " must be 32 hex chars, got " +
                          std::to_string(hex.size()));
    }
    std::vector<std::uint8_t> out(16);
    for (std::size_t i = 0; i < 16; ++i) {
        auto value = [&](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        };
        const auto hi = value(hex[i * 2]);
        const auto lo = value(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0) return make_error(std::string(what) + " contains invalid hex char");
        out[i] = static_cast<std::uint8_t>((hi << 4) | lo);
    }
    return out;
}

std::uint8_t type_of(const Message& message) noexcept {
    // Variant index table; keep in sync with messages.h.
    static constexpr std::array<std::uint8_t, std::variant_size_v<Message>> kTypes = {
        to_byte(MsgType::Hello),           to_byte(MsgType::Ready),
        to_byte(MsgType::MouseMove),       to_byte(MsgType::MouseButton),
        to_byte(MsgType::MouseScroll),     to_byte(MsgType::Key),
        to_byte(MsgType::Text),            to_byte(MsgType::Hotkey),
        to_byte(MsgType::HotkeyKeys),      to_byte(MsgType::GamepadTap),
        to_byte(MsgType::GamepadBtn),      to_byte(MsgType::GamepadAxis),
        to_byte(MsgType::TaskbarSync),     to_byte(MsgType::TaskbarAction),
        to_byte(MsgType::TaskbarIconReq),  to_byte(MsgType::TaskbarIcon),
        to_byte(MsgType::TileSync),        to_byte(MsgType::TileAction),
        to_byte(MsgType::TileResult),      to_byte(MsgType::TileIconReq),
        to_byte(MsgType::TileIcon),
        to_byte(MsgType::ClipboardSet),    to_byte(MsgType::MsgText),
        to_byte(MsgType::MsgDelivered),   to_byte(MsgType::MsgFileOffer),
        to_byte(MsgType::MsgFileAccept),  to_byte(MsgType::MsgFileData),
        to_byte(MsgType::MsgFileCancel),  to_byte(MsgType::MsgFileResult),
        to_byte(MsgType::MsgTyping),
        to_byte(MsgType::AudioReq),        to_byte(MsgType::AudioCfg),
        to_byte(MsgType::AudioData),       to_byte(MsgType::AudioStat),
        to_byte(MsgType::AudioStop),       to_byte(MsgType::ClipboardImage),
        to_byte(MsgType::ClipboardImageAck), to_byte(MsgType::ClipboardPaste),
        to_byte(MsgType::ClipboardPasteAck), to_byte(MsgType::MicReq),
        to_byte(MsgType::MicCfg),          to_byte(MsgType::MicData),
        to_byte(MsgType::MicStat),         to_byte(MsgType::MicStop),
        to_byte(MsgType::FolderSync),      to_byte(MsgType::FolderListReq),
        to_byte(MsgType::FolderList),      to_byte(MsgType::FolderAction),
        to_byte(MsgType::FolderResult),    to_byte(MsgType::FolderThumbReq),
        to_byte(MsgType::FolderThumb),     to_byte(MsgType::FolderPreviewReq),
        to_byte(MsgType::FolderPreview),
        to_byte(MsgType::SyncChanged),     to_byte(MsgType::SyncBegin),
        to_byte(MsgType::SyncBeginAck),    to_byte(MsgType::SyncManifest),
        to_byte(MsgType::SyncHashReq),     to_byte(MsgType::SyncHash),
        to_byte(MsgType::SyncMkdir),       to_byte(MsgType::SyncDelete),
        to_byte(MsgType::SyncOpResult),    to_byte(MsgType::SyncPullReq),
        to_byte(MsgType::SyncPullBegin),   to_byte(MsgType::SyncPushBegin),
        to_byte(MsgType::SyncFileAccept),  to_byte(MsgType::SyncFileData),
        to_byte(MsgType::SyncFileResult),  to_byte(MsgType::SyncEnd),
        to_byte(MsgType::SyncCancel),
        to_byte(MsgType::LanInfo),
        to_byte(MsgType::LanInfoReq),      to_byte(MsgType::Ping),
        to_byte(MsgType::Pong),            to_byte(MsgType::Bye),
        to_byte(MsgType::ClipboardTableSnapshot),
        to_byte(MsgType::ClipboardTableDelta),
        to_byte(MsgType::ClipboardTableItemReq),
        to_byte(MsgType::ClipboardTableItem),
        to_byte(MsgType::ClipboardTableItemAck),
        to_byte(MsgType::ClipboardTableOp),
        to_byte(MsgType::ClipboardTableResult),
        to_byte(MsgType::ClipboardPasteByEntry),
        to_byte(MsgType::ClipboardPasteResult),
        to_byte(MsgType::ClipboardApplyEntry),
        to_byte(MsgType::ClipboardApplyResult),
        to_byte(MsgType::ClipboardApplyContent),
        to_byte(MsgType::ClipboardContentResult),
        to_byte(MsgType::ClipboardTableImport),
        to_byte(MsgType::ClipboardTableImportResult),
        to_byte(MsgType::Unknown),
    };
    static_assert(kTypes.size() == 91, "Message variant changed; update type table");
    if (message.index() == kTypes.size() - 1) {
        return std::get<Unknown>(message).type;
    }
    return kTypes[message.index()];
}

Result<std::vector<std::uint8_t>> encode(const Message& message, std::uint8_t seq) {
    try {
        auto payload = std::visit(PayloadEncoder{}, message);
        if (payload.size() > kMaxPayloadSize) {
            throw EncodeError("payload " + std::to_string(payload.size()) + " exceeds " +
                              std::to_string(kMaxPayloadSize));
        }
        std::vector<std::uint8_t> frame;
        frame.reserve(kFrameHeaderSize + payload.size());
        const auto len = static_cast<std::uint16_t>(payload.size());
        frame.push_back(static_cast<std::uint8_t>(len & 0xFF));
        frame.push_back(static_cast<std::uint8_t>((len >> 8) & 0xFF));
        frame.push_back(type_of(message));
        frame.push_back(seq);
        frame.insert(frame.end(), payload.begin(), payload.end());
        return frame;
    } catch (const std::exception& e) {
        return make_error(e.what());
    }
}

Result<ParsedFrame> decode(std::span<const std::uint8_t> buffer, std::size_t offset,
                           std::size_t count) {
    try {
        if (count < kFrameHeaderSize) throw DecodeError("frame shorter than 4-byte header");
        if (offset > buffer.size() || count > buffer.size() - offset) {
            throw DecodeError("frame slice exceeds buffer");
        }
        const auto* p = buffer.data() + offset;
        const auto len = static_cast<std::uint16_t>(p[0] | (p[1] << 8));
        if (len > kMaxPayloadSize) throw DecodeError("payload exceeds 4096");
        if (count != kFrameHeaderSize + static_cast<std::size_t>(len)) {
            throw DecodeError("frame length mismatch");
        }
        const auto type = p[2];
        const auto seq = p[3];
        ParsedFrame frame;
        frame.seq = seq;
        frame.message =
            decode_payload(type, std::span<const std::uint8_t>(p + kFrameHeaderSize, len));
        return frame;
    } catch (const std::exception& e) {
        return make_error(e.what());
    }
}

Result<ParsedFrame> decode(std::span<const std::uint8_t> frame) {
    return decode(frame, 0, frame.size());
}

}  // namespace fennec::protocol
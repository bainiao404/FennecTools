#include "st/protocol/codec.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "st/protocol/constants.h"

namespace st::protocol {
namespace {

using Bytes = std::vector<std::uint8_t>;

class EncodeError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

class DecodeError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// ---------------------------------------------------------------------------
// Writer / Reader
// ---------------------------------------------------------------------------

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

void require_max(std::size_t value, std::size_t max, std::string_view what) {
    if (value > max) {
        throw EncodeError(std::string(what) + " " + std::to_string(value) +
                          " exceeds " + std::to_string(max));
    }
}

void require_range(int value, int lo, int hi, std::string_view what) {
    if (value < lo || value > hi) {
        throw EncodeError(std::string(what) + " " + std::to_string(value) + " out of range [" +
                          std::to_string(lo) + ".." + std::to_string(hi) + "]");
    }
}

Bytes encode_fragment(bool fin, const Bytes& data) {
    Bytes payload;
    payload.reserve(1 + data.size());
    payload.push_back(fin ? 0x01 : 0x00);
    payload.insert(payload.end(), data.begin(), data.end());
    return payload;
}

struct Fragment {
    bool fin = false;
    Bytes data;
};

// Decode the remaining bytes as a byte vector.
Bytes decode_rest(Reader& r) {
    const auto rest = r.take(r.remaining());
    return Bytes(rest.begin(), rest.end());
}

Fragment decode_fragment_rest(Reader& r, std::string_view what) {
    if (r.remaining() < 1) throw DecodeError(std::string(what) + ": missing flags");
    const auto flags = r.u8();
    Fragment f;
    f.fin = (flags & 0x01) != 0;
    f.data = decode_rest(r);
    return f;
}

std::array<std::uint8_t, 4> parse_ipv4(std::string_view value, std::string_view what) {
    std::array<std::uint8_t, 4> out{};
    std::size_t start = 0;
    for (int i = 0; i < 4; ++i) {
        const auto dot = value.find('.', start);
        const bool last = (i == 3);
        if (last != (dot == std::string_view::npos)) {
            throw EncodeError(std::string(what) + " is not dotted IPv4: " + std::string(value));
        }
        const auto part = value.substr(start, last ? std::string_view::npos : dot - start);
        if (part.empty() || part.size() > 3) {
            throw EncodeError(std::string(what) + " is not dotted IPv4: " + std::string(value));
        }
        unsigned v = 0;
        for (const char c : part) {
            if (c < '0' || c > '9') {
                throw EncodeError(std::string(what) + " is not dotted IPv4: " +
                                  std::string(value));
            }
            v = v * 10 + static_cast<unsigned>(c - '0');
        }
        if (v > 255) {
            throw EncodeError(std::string(what) + " is not dotted IPv4: " + std::string(value));
        }
        out[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(v);
        if (!last) start = dot + 1;
    }
    return out;
}

std::string format_ipv4(std::span<const std::uint8_t, 4> b) {
    return std::to_string(b[0]) + "." + std::to_string(b[1]) + "." + std::to_string(b[2]) + "." +
           std::to_string(b[3]);
}

// ---------------------------------------------------------------------------
// Payload encoders (one overload per message type)
// ---------------------------------------------------------------------------

struct PayloadEncoder {
    Bytes operator()(const Hello& m) const {
        const auto name = m.name;
        require_max(name.size(), 255, "HELLO name");
        Writer w;
        w.u16(m.version);
        w.u32(m.caps);
        w.u8(static_cast<std::uint8_t>(name.size()));
        w.str(name);
        return std::move(w).take();
    }

    Bytes operator()(const Ready&) const { return {}; }

    Bytes operator()(const MouseMove& m) const {
        Writer w;
        w.i16(m.dx);
        w.i16(m.dy);
        return std::move(w).take();
    }

    Bytes operator()(const MouseButton& m) const {
        Writer w;
        w.u8(m.button);
        w.u8(m.action);
        return std::move(w).take();
    }

    Bytes operator()(const MouseScroll& m) const {
        Writer w;
        w.u8(static_cast<std::uint8_t>(m.dx));
        w.u8(static_cast<std::uint8_t>(m.dy));
        return std::move(w).take();
    }

    Bytes operator()(const Key& m) const {
        Writer w;
        w.u8(m.code);
        w.u8(m.action);
        w.u8(m.mods);
        return std::move(w).take();
    }

    Bytes operator()(const Text& m) const { return encode_fragment(m.fin, m.data); }

    Bytes operator()(const Hotkey& m) const {
        Writer w;
        w.u16(m.preset_id);
        return std::move(w).take();
    }

    Bytes operator()(const HotkeyKeys& m) const {
        const auto count = m.steps.size();
        if (count < 1 || count > kMaxHotkeyKeysSteps) {
            throw EncodeError("HOTKEY_KEYS step count " + std::to_string(count) +
                              " out of range [1..8]");
        }
        Writer w;
        w.u8(static_cast<std::uint8_t>(count));
        for (const auto& step : m.steps) {
            if (step.vk > 0xFF) throw EncodeError("HOTKEY_KEYS vk exceeds u8");
            w.u8(step.mods);
            w.u8(static_cast<std::uint8_t>(step.vk));
        }
        return std::move(w).take();
    }

    Bytes operator()(const GamepadTap& m) const {
        require_range(m.button, gamepad_button::Min, gamepad_button::Max, "GAMEPAD_TAP button");
        Writer w;
        w.u8(m.button);
        return std::move(w).take();
    }

    Bytes operator()(const GamepadBtn& m) const {
        require_range(m.button, gamepad_button::Min, gamepad_button::Max, "GAMEPAD_BTN button");
        Writer w;
        w.u8(m.button);
        w.u8(m.down ? 0x01 : 0x00);
        return std::move(w).take();
    }

    Bytes operator()(const GamepadAxis& m) const {
        Writer w;
        w.i16(m.x);
        w.i16(m.y);
        return std::move(w).take();
    }

    Bytes operator()(const TaskbarSync& m) const {
        require_max(m.items.size(), taskbar::MaxItems, "TASKBAR_SYNC item count");
        Writer w;
        w.u8(static_cast<std::uint8_t>(m.items.size()));
        for (const auto& item : m.items) {
            require_max(item.title.size(), taskbar::TitleMaxBytes, "TASKBAR_SYNC title");
            require_range(item.state, taskbar::item_state::Normal,
                          taskbar::item_state::PinnedNotRunning, "TASKBAR_SYNC state");
            w.u64(static_cast<std::uint64_t>(item.id));
            w.u8(item.state);
            w.hex16(item.icon_id, "TASKBAR_SYNC iconId");
            w.u8(static_cast<std::uint8_t>(item.title.size()));
            w.str(item.title);
        }
        return std::move(w).take();
    }

    Bytes operator()(const TaskbarAction& m) const {
        require_range(m.action, taskbar::action::Activate, taskbar::action::Launch,
                      "TASKBAR_ACTION action");
        Writer w;
        w.u64(static_cast<std::uint64_t>(m.id));
        w.u8(m.action);
        return std::move(w).take();
    }

    Bytes operator()(const TaskbarIconRequest& m) const {
        Writer w;
        w.hex16(m.icon_id, "TASKBAR_ICON_REQ iconId");
        return std::move(w).take();
    }

    Bytes operator()(const TaskbarIcon& m) const {
        require_max(m.data.size(), taskbar::MaxChunkDataBytes, "TASKBAR_ICON chunk");
        Writer w;
        w.hex16(m.icon_id, "TASKBAR_ICON iconId");
        w.u8(m.fin ? 0x01 : 0x00);
        w.raw(m.data);
        return std::move(w).take();
    }

    Bytes operator()(const ClipboardSet& m) const { return encode_fragment(m.fin, m.data); }

    Bytes operator()(const FileOffer& m) const {
        require_range(static_cast<int>(m.name.size()), 1,
                      static_cast<int>(file_transfer::MaxNameBytes), "FILE_OFFER name");
        if (m.size < 0) throw EncodeError("FILE_OFFER size must not be negative");
        Writer w;
        w.u8(m.transfer_id);
        w.u8(static_cast<std::uint8_t>(m.name.size()));
        w.str(m.name);
        w.u64(static_cast<std::uint64_t>(m.size));
        w.raw(m.sha256);
        return std::move(w).take();
    }

    Bytes operator()(const FileAccept& m) const {
        Writer w;
        w.u8(m.transfer_id);
        w.u8(m.result);
        return std::move(w).take();
    }

    Bytes operator()(const FileData& m) const {
        require_range(static_cast<int>(m.data.size()), 1,
                      static_cast<int>(file_transfer::MaxChunkDataBytes), "FILE_DATA chunk");
        Writer w;
        w.u8(m.transfer_id);
        w.raw(m.data);
        return std::move(w).take();
    }

    Bytes operator()(const FileCancel& m) const {
        Writer w;
        w.u8(m.transfer_id);
        w.u8(m.reason);
        return std::move(w).take();
    }

    Bytes operator()(const FileResult& m) const {
        Writer w;
        w.u8(m.transfer_id);
        w.u8(m.result);
        return std::move(w).take();
    }

    Bytes operator()(const AudioReq& m) const { return Bytes{m.on ? std::uint8_t{1} : std::uint8_t{0}}; }

    Bytes operator()(const AudioCfg& m) const {
        if (m.codec != audio::CodecAacLc) throw EncodeError("AUDIO_CFG codec must be AAC-LC=1");
        require_range(static_cast<int>(m.asc.size()), 1,
                      static_cast<int>(audio::MaxAscBytes), "AUDIO_CFG asc");
        if (m.sample_rate == 0) throw EncodeError("AUDIO_CFG sampleRate must be positive");
        require_range(m.channels, 1, 2, "AUDIO_CFG channels");
        Writer w;
        w.u8(m.codec);
        w.u32(m.sample_rate);
        w.u8(m.channels);
        w.u16(m.bitrate_kbps);
        w.u8(static_cast<std::uint8_t>(m.asc.size()));
        w.raw(m.asc);
        return std::move(w).take();
    }

    Bytes operator()(const AudioData& m) const {
        require_range(static_cast<int>(m.data.size()), 1,
                      static_cast<int>(audio::MaxDataBytes), "AUDIO_DATA data");
        Writer w;
        w.u8(0x00);
        w.raw(m.data);
        return std::move(w).take();
    }

    Bytes operator()(const AudioStat& m) const {
        Writer w;
        w.u16(m.buffered_ms);
        w.u16(m.underrun_count);
        w.u16(m.dropped_frames);
        return std::move(w).take();
    }

    Bytes operator()(const AudioStop& m) const {
        Writer w;
        w.u8(m.reason);
        return std::move(w).take();
    }

    Bytes operator()(const ClipboardImage& m) const {
        if (m.total < 1 || m.total > clipboard_image::MaxTotalBytes) {
            throw EncodeError("CLIPBOARD_IMAGE total out of range");
        }
        require_max(m.data.size(), clipboard_image::MaxChunkDataBytes, "CLIPBOARD_IMAGE chunk");
        Writer w;
        w.u32(m.id);
        w.u32(m.total);
        w.u8(m.fin ? 0x01 : 0x00);
        w.raw(m.data);
        return std::move(w).take();
    }

    Bytes operator()(const ClipboardImageAck& m) const {
        if (!clipboard_image::result::is_valid(m.result)) {
            throw EncodeError("CLIPBOARD_IMAGE_ACK result out of range");
        }
        Writer w;
        w.u32(m.id);
        w.u8(m.result);
        return std::move(w).take();
    }

    Bytes operator()(const ClipboardPaste& m) const {
        if (m.id == 0) throw EncodeError("CLIPBOARD_PASTE id must not be 0");
        if (!clipboard_paste::is_valid_kind(m.kind)) {
            throw EncodeError("CLIPBOARD_PASTE kind out of range");
        }
        const auto max_total = clipboard_paste::max_total_for(m.kind);
        if (m.total < 1 || m.total > max_total) {
            throw EncodeError("CLIPBOARD_PASTE total out of range");
        }
        require_max(m.data.size(), clipboard_paste::MaxChunkDataBytes, "CLIPBOARD_PASTE chunk");
        Writer w;
        w.u32(m.id);
        w.u8(m.kind);
        w.u32(m.total);
        w.u8(m.fin ? 0x01 : 0x00);
        w.raw(m.data);
        return std::move(w).take();
    }

    Bytes operator()(const ClipboardPasteAck& m) const {
        if (!clipboard_paste::result::is_valid(m.result)) {
            throw EncodeError("CLIPBOARD_PASTE_ACK result out of range");
        }
        Writer w;
        w.u32(m.id);
        w.u8(m.result);
        return std::move(w).take();
    }

    Bytes operator()(const MicReq& m) const { return Bytes{m.on ? std::uint8_t{1} : std::uint8_t{0}}; }

    Bytes operator()(const MicCfg& m) const {
        if (m.codec != mic::CodecAacLc) throw EncodeError("MIC_CFG codec must be AAC-LC=1");
        require_range(static_cast<int>(m.asc.size()), 1, static_cast<int>(mic::MaxAscBytes),
                      "MIC_CFG asc");
        if (m.sample_rate == 0) throw EncodeError("MIC_CFG sampleRate must be positive");
        require_range(m.channels, 1, 2, "MIC_CFG channels");
        Writer w;
        w.u8(m.codec);
        w.u32(m.sample_rate);
        w.u8(m.channels);
        w.u16(m.bitrate_kbps);
        w.u8(static_cast<std::uint8_t>(m.asc.size()));
        w.raw(m.asc);
        return std::move(w).take();
    }

    Bytes operator()(const MicData& m) const {
        require_range(static_cast<int>(m.data.size()), 1, static_cast<int>(mic::MaxDataBytes),
                      "MIC_DATA data");
        Writer w;
        w.u8(0x00);
        w.raw(m.data);
        return std::move(w).take();
    }

    Bytes operator()(const MicStat& m) const {
        Writer w;
        w.u16(m.buffered_ms);
        w.u16(m.underrun_count);
        w.u16(m.dropped_frames);
        return std::move(w).take();
    }

    Bytes operator()(const MicStop& m) const {
        Writer w;
        w.u8(m.reason);
        return std::move(w).take();
    }

    Bytes operator()(const FolderSync& m) const {
        require_max(m.roots.size(), folder::MaxRoots, "FOLDER_SYNC root count");
        Writer w;
        w.u8(static_cast<std::uint8_t>(m.roots.size()));
        for (const auto& root : m.roots) {
            require_max(root.name.size(), folder::RootNameMaxBytes, "FOLDER_SYNC name");
            require_max(root.path.size(), folder::RootPathMaxBytes, "FOLDER_SYNC path");
            w.hex16(root.id, "FOLDER_SYNC rootId");
            w.u8(root.available ? folder::RootFlagAvailable : 0x00);
            w.u8(static_cast<std::uint8_t>(root.name.size()));
            w.str(root.name);
            w.u16(static_cast<std::uint16_t>(root.path.size()));
            w.str(root.path);
            w.u16(root.item_count);
        }
        return std::move(w).take();
    }

    Bytes operator()(const FolderListRequest& m) const {
        require_max(m.relative_path.size(), folder::MaxRelPathBytes, "FOLDER_LIST_REQ path");
        Writer w;
        w.u16(m.req_id);
        w.hex16(m.root_id, "FOLDER_LIST_REQ rootId");
        w.u16(m.start_index);
        w.u16(static_cast<std::uint16_t>(m.relative_path.size()));
        w.str(m.relative_path);
        return std::move(w).take();
    }

    Bytes operator()(const FolderList& m) const {
        require_max(m.entries.size(), folder::MaxEntriesPerFrame, "FOLDER_LIST entry count");
        if (!folder::list_result::is_valid(m.result)) throw EncodeError("FOLDER_LIST result invalid");
        if ((m.flags & ~folder::ListFlagTruncated) != 0) {
            throw EncodeError("FOLDER_LIST flags reserved bits set");
        }
        if (m.total > folder::MaxEntries) throw EncodeError("FOLDER_LIST total exceeds 5000");
        Writer w;
        w.u16(m.req_id);
        w.hex16(m.root_id, "FOLDER_LIST rootId");
        w.u16(m.start_index);
        w.u16(m.total);
        w.u16(static_cast<std::uint16_t>(m.entries.size()));
        w.u8(m.result);
        w.u8(m.flags);
        for (const auto& entry : m.entries) {
            require_range(static_cast<int>(entry.name.size()), 1,
                          static_cast<int>(folder::EntryNameMaxBytes), "FOLDER_LIST name");
            constexpr std::uint8_t allowed = folder::EntryFlagDir | folder::EntryFlagThumb |
                                             folder::EntryFlagPreviewImage |
                                             folder::EntryFlagPreviewText;
            if ((entry.flags & ~allowed) != 0) {
                throw EncodeError("FOLDER_LIST entry flags reserved bits set");
            }
            w.u8(static_cast<std::uint8_t>(entry.name.size()));
            w.str(entry.name);
            w.u8(entry.flags);
            w.u64(entry.size);
            w.u32(entry.mtime);
            w.hex16(entry.thumb_id, "FOLDER_LIST thumbId");
        }
        const auto payload = std::move(w).take();
        require_max(payload.size(), kMaxPayloadSize, "FOLDER_LIST payload");
        return payload;
    }

    Bytes operator()(const FolderAction& m) const {
        if (!folder::action::is_valid_request(m.action)) {
            throw EncodeError("FOLDER_ACTION action out of range");
        }
        require_max(m.relative_path.size(), folder::MaxRelPathBytes, "FOLDER_ACTION path");
        Writer w;
        w.u16(m.req_id);
        w.hex16(m.root_id, "FOLDER_ACTION rootId");
        w.u8(m.action);
        w.u16(static_cast<std::uint16_t>(m.relative_path.size()));
        w.str(m.relative_path);
        return std::move(w).take();
    }

    Bytes operator()(const FolderResult& m) const {
        if (!folder::action::is_valid_result_action(m.action)) {
            throw EncodeError("FOLDER_RESULT action out of range");
        }
        if (!folder::result::is_valid(m.result)) throw EncodeError("FOLDER_RESULT result invalid");
        Writer w;
        w.u16(m.req_id);
        w.u8(m.action);
        w.u8(m.result);
        return std::move(w).take();
    }

    Bytes operator()(const FolderThumbRequest& m) const {
        Writer w;
        w.hex16(m.thumb_id, "FOLDER_THUMB_REQ thumbId");
        return std::move(w).take();
    }

    Bytes operator()(const FolderThumb& m) const {
        require_range(static_cast<int>(m.data.size()), 1,
                      static_cast<int>(folder::ThumbChunkDataBytes), "FOLDER_THUMB chunk");
        Writer w;
        w.hex16(m.thumb_id, "FOLDER_THUMB thumbId");
        w.u8(m.fin ? 0x01 : 0x00);
        w.raw(m.data);
        return std::move(w).take();
    }

    Bytes operator()(const FolderPreviewRequest& m) const {
        if (!folder::preview_kind::is_valid(m.kind)) {
            throw EncodeError("FOLDER_PREVIEW_REQ kind out of range");
        }
        require_max(m.relative_path.size(), folder::MaxRelPathBytes, "FOLDER_PREVIEW_REQ path");
        Writer w;
        w.u16(m.req_id);
        w.hex16(m.root_id, "FOLDER_PREVIEW_REQ rootId");
        w.u8(m.kind);
        w.u16(static_cast<std::uint16_t>(m.relative_path.size()));
        w.str(m.relative_path);
        return std::move(w).take();
    }

    Bytes operator()(const FolderPreview& m) const {
        if (!folder::preview_kind::is_valid(m.kind)) {
            throw EncodeError("FOLDER_PREVIEW kind out of range");
        }
        const auto max_total = m.kind == folder::preview_kind::Image ? folder::MaxPreviewImageBytes
                                                                    : folder::MaxPreviewTextBytes;
        if (m.total < 1 || m.total > max_total) throw EncodeError("FOLDER_PREVIEW total out of range");
        require_range(static_cast<int>(m.data.size()), 1,
                      static_cast<int>(folder::PreviewChunkDataBytes), "FOLDER_PREVIEW chunk");
        if (m.data.size() > m.total) throw EncodeError("FOLDER_PREVIEW chunk exceeds total");
        const std::uint8_t flags = static_cast<std::uint8_t>(
            (m.fin ? folder::PreviewFlagFin : 0) | (m.truncated ? folder::PreviewFlagTruncated : 0));
        Writer w;
        w.u16(m.req_id);
        w.u8(m.kind);
        w.u32(m.total);
        w.u8(flags);
        w.raw(m.data);
        return std::move(w).take();
    }

    Bytes operator()(const LanInfo& m) const {
        constexpr std::uint8_t allowed = lan::FlagListening | lan::FlagPairingEnabled;
        if ((m.flags & ~allowed) != 0) throw EncodeError("LAN_INFO flags reserved bits set");
        const bool listening = (m.flags & lan::FlagListening) != 0;
        if (listening) {
            if (m.port == 0) throw EncodeError("LAN_INFO listening port must not be 0");
            if (m.addresses.empty() || m.addresses.size() > lan::MaxAddresses) {
                throw EncodeError("LAN_INFO address count out of range [1..4]");
            }
        } else if (m.port != 0 || !m.addresses.empty()) {
            throw EncodeError("LAN_INFO not listening requires port=0 and no addresses");
        }
        require_max(m.name.size(), lan::MaxNameBytes, "LAN_INFO name");
        std::array<std::array<std::uint8_t, 4>, lan::MaxAddresses> addrs{};
        for (std::size_t i = 0; i < m.addresses.size(); ++i) {
            addrs[i] = parse_ipv4(m.addresses[i], "LAN_INFO address");
        }
        Writer w;
        w.u8(m.flags);
        w.u16(m.port);
        w.hex16(m.pc_id, "LAN_INFO pcId");
        w.u8(static_cast<std::uint8_t>(m.name.size()));
        w.str(m.name);
        w.u8(static_cast<std::uint8_t>(m.addresses.size()));
        for (std::size_t i = 0; i < m.addresses.size(); ++i) w.raw(addrs[i]);
        return std::move(w).take();
    }

    Bytes operator()(const LanInfoRequest&) const { return {}; }
    Bytes operator()(const Ping& m) const {
        Writer w;
        w.i64(m.timestamp);
        return std::move(w).take();
    }
    Bytes operator()(const Pong& m) const {
        Writer w;
        w.i64(m.timestamp);
        return std::move(w).take();
    }
    Bytes operator()(const Bye& m) const {
        Writer w;
        w.u8(m.reason);
        return std::move(w).take();
    }
    Bytes operator()(const Unknown& m) const { return m.payload; }
};

// ---------------------------------------------------------------------------
// Payload decoders
// ---------------------------------------------------------------------------

Hello decode_hello(Reader& r) {
    if (r.remaining() < 7) throw DecodeError("HELLO payload shorter than 7");
    Hello m;
    m.version = r.u16();
    m.caps = r.u32();
    const auto name_len = r.u8();
    if (name_len > 255) throw DecodeError("HELLO nameLen exceeds 255");
    if (r.remaining() != name_len) throw DecodeError("HELLO name length mismatch");
    m.name = r.str(name_len);
    return m;
}

MouseMove decode_mouse_move(Reader& r) {
    r.expect_size(4, "MOUSE_MOVE");
    MouseMove m;
    m.dx = r.i16();
    m.dy = r.i16();
    return m;
}

MouseButton decode_mouse_button(Reader& r) {
    r.expect_size(2, "MOUSE_BUTTON");
    return MouseButton{r.u8(), r.u8()};
}

MouseScroll decode_mouse_scroll(Reader& r) {
    r.expect_size(2, "MOUSE_SCROLL");
    return MouseScroll{static_cast<std::int8_t>(r.u8()), static_cast<std::int8_t>(r.u8())};
}

Key decode_key(Reader& r) {
    r.expect_size(3, "KEY");
    return Key{r.u8(), r.u8(), r.u8()};
}

Hotkey decode_hotkey(Reader& r) {
    r.expect_size(2, "HOTKEY");
    return Hotkey{r.u16()};
}

HotkeyKeys decode_hotkey_keys(Reader& r) {
    if (r.remaining() < 1) throw DecodeError("HOTKEY_KEYS missing count");
    const auto count = r.u8();
    if (count < 1 || count > kMaxHotkeyKeysSteps) throw DecodeError("HOTKEY_KEYS count out of range");
    if (r.remaining() != static_cast<std::size_t>(count) * 2) {
        throw DecodeError("HOTKEY_KEYS length mismatch");
    }
    HotkeyKeys m;
    m.steps.reserve(count);
    for (std::uint8_t i = 0; i < count; ++i) m.steps.push_back(HotkeyStep{r.u8(), r.u8()});
    return m;
}

GamepadTap decode_gamepad_tap(Reader& r) {
    r.expect_size(1, "GAMEPAD_TAP");
    const auto button = r.u8();
    if (!gamepad_button::is_valid(button)) throw DecodeError("GAMEPAD_TAP button out of range");
    return GamepadTap{button};
}

GamepadBtn decode_gamepad_btn(Reader& r) {
    r.expect_size(2, "GAMEPAD_BTN");
    const auto button = r.u8();
    if (!gamepad_button::is_valid(button)) throw DecodeError("GAMEPAD_BTN button out of range");
    const auto down = r.u8();
    if (down > 1) throw DecodeError("GAMEPAD_BTN down must be 0/1");
    return GamepadBtn{button, down == 1};
}

GamepadAxis decode_gamepad_axis(Reader& r) {
    r.expect_size(4, "GAMEPAD_AXIS");
    return GamepadAxis{r.i16(), r.i16()};
}

TaskbarSync decode_taskbar_sync(Reader& r) {
    if (r.remaining() < 1) throw DecodeError("TASKBAR_SYNC missing count");
    const auto count = r.u8();
    if (count > taskbar::MaxItems) throw DecodeError("TASKBAR_SYNC count exceeds 32");
    TaskbarSync m;
    m.items.reserve(count);
    for (std::uint8_t n = 0; n < count; ++n) {
        if (r.remaining() < 8 + 1 + taskbar::IconIdBytes + 1) {
            throw DecodeError("TASKBAR_SYNC item truncated");
        }
        TaskbarItemInfo item;
        item.id = r.i64();
        item.state = r.u8();
        if (!taskbar::item_state::is_valid(item.state)) {
            throw DecodeError("TASKBAR_SYNC state out of range");
        }
        item.icon_id = r.hex16();
        const auto title_len = r.u8();
        if (r.remaining() < title_len) throw DecodeError("TASKBAR_SYNC title truncated");
        item.title = r.str(title_len);
        m.items.push_back(std::move(item));
    }
    r.end("TASKBAR_SYNC");
    return m;
}

TaskbarAction decode_taskbar_action(Reader& r) {
    r.expect_size(9, "TASKBAR_ACTION");
    TaskbarAction m;
    m.id = r.i64();
    m.action = r.u8();
    if (!taskbar::action::is_valid(m.action)) throw DecodeError("TASKBAR_ACTION action out of range");
    return m;
}

TaskbarIconRequest decode_taskbar_icon_req(Reader& r) {
    r.expect_size(taskbar::IconIdBytes, "TASKBAR_ICON_REQ");
    return TaskbarIconRequest{r.hex16()};
}

TaskbarIcon decode_taskbar_icon(Reader& r) {
    if (r.remaining() < taskbar::IconIdBytes + 1) throw DecodeError("TASKBAR_ICON truncated");
    TaskbarIcon m;
    m.icon_id = r.hex16();
    m.fin = (r.u8() & 0x01) != 0;
    m.data = decode_rest(r);
    if (m.data.size() > taskbar::MaxChunkDataBytes) throw DecodeError("TASKBAR_ICON chunk too large");
    return m;
}

FileOffer decode_file_offer(Reader& r) {
    constexpr std::size_t fixed_tail = 8 + file_transfer::Sha256Bytes;
    if (r.remaining() < 2 + fixed_tail) throw DecodeError("FILE_OFFER too short");
    FileOffer m;
    m.transfer_id = r.u8();
    const auto name_len = r.u8();
    if (r.remaining() != static_cast<std::size_t>(name_len) + fixed_tail) {
        throw DecodeError("FILE_OFFER length mismatch");
    }
    m.name = r.str(name_len);
    const auto size = r.u64();
    if (size > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        throw DecodeError("FILE_OFFER size exceeds int64");
    }
    m.size = static_cast<std::int64_t>(size);
    const auto sha = r.take(file_transfer::Sha256Bytes);
    std::copy(sha.begin(), sha.end(), m.sha256.begin());
    return m;
}

FileData decode_file_data(Reader& r) {
    if (r.remaining() < 1) throw DecodeError("FILE_DATA missing tid");
    FileData m;
    m.transfer_id = r.u8();
    m.data = decode_rest(r);
    return m;
}

FileAccept decode_file_accept(Reader& r) {
    r.expect_size(2, "FILE_ACCEPT");
    return FileAccept{r.u8(), r.u8()};
}

FileCancel decode_file_cancel(Reader& r) {
    r.expect_size(2, "FILE_CANCEL");
    return FileCancel{r.u8(), r.u8()};
}

FileResult decode_file_result(Reader& r) {
    r.expect_size(2, "FILE_RESULT");
    return FileResult{r.u8(), r.u8()};
}

AudioReq decode_audio_req(Reader& r) {
    r.expect_size(1, "AUDIO_REQ");
    const auto on = r.u8();
    if (on > 1) throw DecodeError("AUDIO_REQ on must be 0/1");
    return AudioReq{on == 1};
}

AudioCfg decode_audio_cfg(Reader& r) {
    if (r.remaining() < 10) throw DecodeError("AUDIO_CFG too short");
    AudioCfg m;
    m.codec = r.u8();
    if (m.codec != audio::CodecAacLc) throw DecodeError("AUDIO_CFG codec must be AAC-LC=1");
    m.sample_rate = r.u32();
    m.channels = r.u8();
    m.bitrate_kbps = r.u16();
    const auto asc_len = r.u8();
    if (asc_len < 1 || asc_len > audio::MaxAscBytes) throw DecodeError("AUDIO_CFG ascLen out of range");
    if (r.remaining() != asc_len) throw DecodeError("AUDIO_CFG length mismatch");
    if (m.channels < 1 || m.channels > 2) throw DecodeError("AUDIO_CFG channels out of range");
    m.asc = decode_rest(r);
    return m;
}

AudioData decode_audio_data(Reader& r) {
    if (r.remaining() < 2) throw DecodeError("AUDIO_DATA too short");
    if (r.u8() != 0x00) throw DecodeError("AUDIO_DATA flags reserved bits set");
    return AudioData{decode_rest(r)};
}

AudioStat decode_audio_stat(Reader& r) {
    r.expect_size(6, "AUDIO_STAT");
    return AudioStat{r.u16(), r.u16(), r.u16()};
}

AudioStop decode_audio_stop(Reader& r) {
    r.expect_size(1, "AUDIO_STOP");
    return AudioStop{r.u8()};
}

ClipboardImage decode_clipboard_image(Reader& r) {
    if (r.remaining() < 9) throw DecodeError("CLIPBOARD_IMAGE too short");
    ClipboardImage m;
    m.id = r.u32();
    m.total = r.u32();
    if (m.total < 1 || m.total > clipboard_image::MaxTotalBytes) {
        throw DecodeError("CLIPBOARD_IMAGE total out of range");
    }
    m.fin = (r.u8() & 0x01) != 0;
    m.data = decode_rest(r);
    if (m.data.size() > clipboard_image::MaxChunkDataBytes) {
        throw DecodeError("CLIPBOARD_IMAGE chunk too large");
    }
    return m;
}

ClipboardImageAck decode_clipboard_image_ack(Reader& r) {
    r.expect_size(5, "CLIPBOARD_IMAGE_ACK");
    ClipboardImageAck m{r.u32(), 0};
    m.result = r.u8();
    if (!clipboard_image::result::is_valid(m.result)) {
        throw DecodeError("CLIPBOARD_IMAGE_ACK result out of range");
    }
    return m;
}

ClipboardPaste decode_clipboard_paste(Reader& r) {
    if (r.remaining() < 11) throw DecodeError("CLIPBOARD_PASTE too short");
    ClipboardPaste m;
    m.id = r.u32();
    if (m.id == 0) throw DecodeError("CLIPBOARD_PASTE id must not be 0");
    m.kind = r.u8();
    if (!clipboard_paste::is_valid_kind(m.kind)) throw DecodeError("CLIPBOARD_PASTE kind out of range");
    m.total = r.u32();
    const auto max_total = clipboard_paste::max_total_for(m.kind);
    if (m.total < 1 || m.total > max_total) throw DecodeError("CLIPBOARD_PASTE total out of range");
    m.fin = (r.u8() & 0x01) != 0;
    m.data = decode_rest(r);
    if (m.data.size() > clipboard_paste::MaxChunkDataBytes) {
        throw DecodeError("CLIPBOARD_PASTE chunk too large");
    }
    return m;
}

ClipboardPasteAck decode_clipboard_paste_ack(Reader& r) {
    r.expect_size(5, "CLIPBOARD_PASTE_ACK");
    ClipboardPasteAck m{r.u32(), 0};
    m.result = r.u8();
    if (!clipboard_paste::result::is_valid(m.result)) {
        throw DecodeError("CLIPBOARD_PASTE_ACK result out of range");
    }
    return m;
}

MicReq decode_mic_req(Reader& r) {
    r.expect_size(1, "MIC_REQ");
    const auto on = r.u8();
    if (on > 1) throw DecodeError("MIC_REQ on must be 0/1");
    return MicReq{on == 1};
}

MicCfg decode_mic_cfg(Reader& r) {
    if (r.remaining() < 10) throw DecodeError("MIC_CFG too short");
    MicCfg m;
    m.codec = r.u8();
    if (m.codec != mic::CodecAacLc) throw DecodeError("MIC_CFG codec must be AAC-LC=1");
    m.sample_rate = r.u32();
    if (m.sample_rate == 0) throw DecodeError("MIC_CFG sampleRate must be positive");
    m.channels = r.u8();
    m.bitrate_kbps = r.u16();
    const auto asc_len = r.u8();
    if (asc_len < 1 || asc_len > mic::MaxAscBytes) throw DecodeError("MIC_CFG ascLen out of range");
    if (r.remaining() != asc_len) throw DecodeError("MIC_CFG length mismatch");
    if (m.channels < 1 || m.channels > 2) throw DecodeError("MIC_CFG channels out of range");
    m.asc = decode_rest(r);
    return m;
}

MicData decode_mic_data(Reader& r) {
    if (r.remaining() < 2) throw DecodeError("MIC_DATA too short");
    if (r.u8() != 0x00) throw DecodeError("MIC_DATA flags reserved bits set");
    return MicData{decode_rest(r)};
}

MicStat decode_mic_stat(Reader& r) {
    r.expect_size(6, "MIC_STAT");
    return MicStat{r.u16(), r.u16(), r.u16()};
}

MicStop decode_mic_stop(Reader& r) {
    r.expect_size(1, "MIC_STOP");
    return MicStop{r.u8()};
}

FolderSync decode_folder_sync(Reader& r) {
    if (r.remaining() < 1) throw DecodeError("FOLDER_SYNC missing count");
    const auto count = r.u8();
    if (count > folder::MaxRoots) throw DecodeError("FOLDER_SYNC count exceeds 8");
    FolderSync m;
    m.roots.reserve(count);
    for (std::uint8_t n = 0; n < count; ++n) {
        if (r.remaining() < folder::RootIdBytes + 2) throw DecodeError("FOLDER_SYNC root truncated");
        FolderRootInfo root;
        root.id = r.hex16();
        const auto flags = r.u8();
        if ((flags & ~folder::RootFlagAvailable) != 0) {
            throw DecodeError("FOLDER_SYNC flags reserved bits set");
        }
        root.available = (flags & folder::RootFlagAvailable) != 0;
        const auto name_len = r.u8();
        if (name_len > folder::RootNameMaxBytes) throw DecodeError("FOLDER_SYNC name too long");
        if (r.remaining() < name_len) throw DecodeError("FOLDER_SYNC name truncated");
        root.name = r.str(name_len);
        if (r.remaining() < 2) throw DecodeError("FOLDER_SYNC missing pathLen");
        const auto path_len = r.u16();
        if (path_len > folder::RootPathMaxBytes) throw DecodeError("FOLDER_SYNC path too long");
        if (r.remaining() < path_len) throw DecodeError("FOLDER_SYNC path truncated");
        root.path = r.str(path_len);
        if (r.remaining() < 2) throw DecodeError("FOLDER_SYNC missing itemCount");
        root.item_count = r.u16();
        m.roots.push_back(std::move(root));
    }
    r.end("FOLDER_SYNC");
    return m;
}

FolderListRequest decode_folder_list_request(Reader& r) {
    constexpr std::size_t fixed = 2 + folder::RootIdBytes + 2 + 2;
    if (r.remaining() < fixed) throw DecodeError("FOLDER_LIST_REQ too short");
    FolderListRequest m;
    m.req_id = r.u16();
    m.root_id = r.hex16();
    m.start_index = r.u16();
    const auto path_len = r.u16();
    if (path_len > folder::MaxRelPathBytes) throw DecodeError("FOLDER_LIST_REQ path too long");
    if (r.remaining() != path_len) throw DecodeError("FOLDER_LIST_REQ length mismatch");
    m.relative_path = r.str(path_len);
    return m;
}

FolderList decode_folder_list(Reader& r) {
    constexpr std::size_t header = 2 + folder::RootIdBytes + 2 + 2 + 2 + 1 + 1;
    if (r.remaining() < header) throw DecodeError("FOLDER_LIST too short");
    FolderList m;
    m.req_id = r.u16();
    m.root_id = r.hex16();
    m.start_index = r.u16();
    m.total = r.u16();
    const auto count = r.u16();
    m.result = r.u8();
    m.flags = r.u8();
    if (count > folder::MaxEntriesPerFrame) throw DecodeError("FOLDER_LIST count exceeds 200");
    if (!folder::list_result::is_valid(m.result)) throw DecodeError("FOLDER_LIST result invalid");
    if ((m.flags & ~folder::ListFlagTruncated) != 0) {
        throw DecodeError("FOLDER_LIST flags reserved bits set");
    }
    if (m.total > folder::MaxEntries) throw DecodeError("FOLDER_LIST total exceeds 5000");
    m.entries.reserve(count);
    constexpr std::uint8_t allowed = folder::EntryFlagDir | folder::EntryFlagThumb |
                                     folder::EntryFlagPreviewImage | folder::EntryFlagPreviewText;
    for (std::uint16_t n = 0; n < count; ++n) {
        if (r.remaining() < 1) throw DecodeError("FOLDER_LIST entry missing nameLen");
        const auto name_len = r.u8();
        if (name_len < 1 || name_len > folder::EntryNameMaxBytes) {
            throw DecodeError("FOLDER_LIST entry nameLen out of range");
        }
        constexpr std::size_t fixed_entry = 1 + 8 + 4 + folder::ThumbIdBytes;
        if (r.remaining() < static_cast<std::size_t>(name_len) + fixed_entry) {
            throw DecodeError("FOLDER_LIST entry truncated");
        }
        FolderEntryInfo entry;
        entry.name = r.str(name_len);
        entry.flags = r.u8();
        if ((entry.flags & ~allowed) != 0) throw DecodeError("FOLDER_LIST entry flags invalid");
        entry.size = r.u64();
        entry.mtime = r.u32();
        entry.thumb_id = r.hex16();
        m.entries.push_back(std::move(entry));
    }
    r.end("FOLDER_LIST");
    return m;
}

FolderAction decode_folder_action(Reader& r) {
    constexpr std::size_t fixed = 2 + folder::RootIdBytes + 1 + 2;
    if (r.remaining() < fixed) throw DecodeError("FOLDER_ACTION too short");
    FolderAction m;
    m.req_id = r.u16();
    m.root_id = r.hex16();
    m.action = r.u8();
    if (!folder::action::is_valid_request(m.action)) throw DecodeError("FOLDER_ACTION action invalid");
    const auto path_len = r.u16();
    if (path_len > folder::MaxRelPathBytes) throw DecodeError("FOLDER_ACTION path too long");
    if (r.remaining() != path_len) throw DecodeError("FOLDER_ACTION length mismatch");
    m.relative_path = r.str(path_len);
    return m;
}

FolderResult decode_folder_result(Reader& r) {
    r.expect_size(4, "FOLDER_RESULT");
    FolderResult m{r.u16(), 0, 0};
    m.action = r.u8();
    m.result = r.u8();
    if (!folder::action::is_valid_result_action(m.action)) throw DecodeError("FOLDER_RESULT action invalid");
    if (!folder::result::is_valid(m.result)) throw DecodeError("FOLDER_RESULT result invalid");
    return m;
}

FolderThumbRequest decode_folder_thumb_req(Reader& r) {
    r.expect_size(folder::ThumbIdBytes, "FOLDER_THUMB_REQ");
    return FolderThumbRequest{r.hex16()};
}

FolderThumb decode_folder_thumb(Reader& r) {
    if (r.remaining() < folder::ThumbIdBytes + 1) throw DecodeError("FOLDER_THUMB too short");
    FolderThumb m;
    m.thumb_id = r.hex16();
    const auto flags = r.u8();
    if ((flags & ~0x01) != 0) throw DecodeError("FOLDER_THUMB flags reserved bits set");
    m.fin = (flags & 0x01) != 0;
    m.data = decode_rest(r);
    if (m.data.size() > folder::ThumbChunkDataBytes) {
        throw DecodeError("FOLDER_THUMB chunk size out of range");
    }
    return m;
}

FolderPreviewRequest decode_folder_preview_req(Reader& r) {
    constexpr std::size_t fixed = 2 + folder::RootIdBytes + 1 + 2;
    if (r.remaining() < fixed) throw DecodeError("FOLDER_PREVIEW_REQ too short");
    FolderPreviewRequest m;
    m.req_id = r.u16();
    m.root_id = r.hex16();
    m.kind = r.u8();
    if (!folder::preview_kind::is_valid(m.kind)) throw DecodeError("FOLDER_PREVIEW_REQ kind invalid");
    const auto path_len = r.u16();
    if (path_len > folder::MaxRelPathBytes) throw DecodeError("FOLDER_PREVIEW_REQ path too long");
    if (r.remaining() != path_len) throw DecodeError("FOLDER_PREVIEW_REQ length mismatch");
    m.relative_path = r.str(path_len);
    return m;
}

FolderPreview decode_folder_preview(Reader& r) {
    if (r.remaining() < 8) throw DecodeError("FOLDER_PREVIEW too short");
    FolderPreview m;
    m.req_id = r.u16();
    m.kind = r.u8();
    if (!folder::preview_kind::is_valid(m.kind)) throw DecodeError("FOLDER_PREVIEW kind invalid");
    m.total = r.u32();
    const auto max_total = m.kind == folder::preview_kind::Image ? folder::MaxPreviewImageBytes
                                                                : folder::MaxPreviewTextBytes;
    if (m.total < 1 || m.total > max_total) throw DecodeError("FOLDER_PREVIEW total out of range");
    const auto flags = r.u8();
    if ((flags & ~(folder::PreviewFlagFin | folder::PreviewFlagTruncated)) != 0) {
        throw DecodeError("FOLDER_PREVIEW flags reserved bits set");
    }
    m.fin = (flags & folder::PreviewFlagFin) != 0;
    m.truncated = (flags & folder::PreviewFlagTruncated) != 0;
    m.data = decode_rest(r);
    if (m.data.empty() || m.data.size() > folder::PreviewChunkDataBytes) {
        throw DecodeError("FOLDER_PREVIEW chunk size out of range");
    }
    if (m.data.size() > m.total) throw DecodeError("FOLDER_PREVIEW chunk exceeds total");
    return m;
}

LanInfo decode_lan_info(Reader& r) {
    if (r.remaining() < 21) throw DecodeError("LAN_INFO too short");
    LanInfo m;
    m.flags = r.u8();
    constexpr std::uint8_t allowed = lan::FlagListening | lan::FlagPairingEnabled;
    if ((m.flags & ~allowed) != 0) throw DecodeError("LAN_INFO flags reserved bits set");
    m.port = r.u16();
    m.pc_id = r.hex16();
    const auto name_len = r.u8();
    if (name_len > lan::MaxNameBytes) throw DecodeError("LAN_INFO name too long");
    if (r.remaining() < static_cast<std::size_t>(name_len) + 1) {
        throw DecodeError("LAN_INFO truncated before addrCount");
    }
    m.name = r.str(name_len);
    const auto addr_count = r.u8();
    if (addr_count > lan::MaxAddresses) throw DecodeError("LAN_INFO addrCount exceeds 4");
    if (r.remaining() != static_cast<std::size_t>(addr_count) * 4) {
        throw DecodeError("LAN_INFO length mismatch");
    }
    const bool listening = (m.flags & lan::FlagListening) != 0;
    if (listening) {
        if (m.port == 0) throw DecodeError("LAN_INFO listening port must not be 0");
        if (addr_count == 0) throw DecodeError("LAN_INFO listening requires at least 1 address");
    } else if (m.port != 0 || addr_count != 0) {
        throw DecodeError("LAN_INFO not listening requires port=0 and no addresses");
    }
    for (std::uint8_t i = 0; i < addr_count; ++i) {
        const auto b = r.take(4);
        m.addresses.push_back(format_ipv4(std::span<const std::uint8_t, 4>(b.data(), 4)));
    }
    return m;
}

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
        case MsgType::ClipboardSet: {
            const auto f = decode_fragment_rest(r, "CLIPBOARD_SET");
            return ClipboardSet{f.fin, std::move(f.data)};
        }
        case MsgType::FileOffer: return decode_file_offer(r);
        case MsgType::FileAccept: return decode_file_accept(r);
        case MsgType::FileData: return decode_file_data(r);
        case MsgType::FileCancel: return decode_file_cancel(r);
        case MsgType::FileResult: return decode_file_result(r);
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

// ---------------------------------------------------------------------------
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
        to_byte(MsgType::ClipboardSet),    to_byte(MsgType::FileOffer),
        to_byte(MsgType::FileAccept),      to_byte(MsgType::FileData),
        to_byte(MsgType::FileCancel),      to_byte(MsgType::FileResult),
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
        to_byte(MsgType::FolderPreview),   to_byte(MsgType::LanInfo),
        to_byte(MsgType::LanInfoReq),      to_byte(MsgType::Ping),
        to_byte(MsgType::Pong),            to_byte(MsgType::Bye),
        to_byte(MsgType::Unknown),
    };
    static_assert(kTypes.size() == 51, "Message variant changed; update type table");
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

}  // namespace st::protocol
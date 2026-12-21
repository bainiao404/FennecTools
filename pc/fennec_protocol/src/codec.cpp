#include "fennec/protocol/codec.h"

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

#include "fennec/protocol/constants.h"

namespace fennec::protocol {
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

void require_sync_path(std::string_view path, std::string_view what) {
    if (path.empty()) throw EncodeError(std::string(what) + ": path empty");
    if (path.size() > sync::MaxPathBytes) {
        throw EncodeError(std::string(what) + ": path exceeds " +
                          std::to_string(sync::MaxPathBytes) + " bytes");
    }
    if (path.front() == '/' || path.front() == '\\') {
        throw EncodeError(std::string(what) + ": path must be relative");
    }
    if (path.find('\0') != std::string_view::npos) {
        throw EncodeError(std::string(what) + ": path contains NUL");
    }
    std::size_t depth = 1;
    for (const char c : path) {
        if (c == '/' || c == '\\') ++depth;
    }
    if (depth > sync::MaxPathDepth) {
        throw EncodeError(std::string(what) + ": path depth exceeds " +
                          std::to_string(sync::MaxPathDepth));
    }
    std::size_t start = 0;
    while (start <= path.size()) {
        const auto end = path.find_first_of("/\\", start);
        const auto part = path.substr(start, end == std::string_view::npos ? std::string_view::npos
                                                                          : end - start);
        if (part.empty() || part == "." || part == "..") {
            throw EncodeError(std::string(what) + ": path contains empty/./.. segment");
        }
        if (end == std::string_view::npos) break;
        start = end + 1;
    }
}

std::string read_sync_path(Reader& r, std::string_view what) {
    const auto path_len = r.u16();
    if (path_len == 0 || path_len > sync::MaxPathBytes) {
        throw DecodeError(std::string(what) + ": path length out of range");
    }
    const auto path = r.str(path_len);
    require_sync_path(path, what);
    return path;
}

void write_sync_path(Writer& w, std::string_view path, std::string_view what) {
    require_sync_path(path, what);
    w.u16(static_cast<std::uint16_t>(path.size()));
    w.str(path);
}

struct PathBatch {
    std::uint32_t session_id = 0;
    std::uint16_t req_id = 0;
    std::vector<std::string> paths;
};

PathBatch decode_path_batch(Reader& r, std::string_view what) {
    if (r.remaining() < 8) throw DecodeError(std::string(what) + ": header truncated");
    PathBatch batch;
    batch.session_id = r.u32();
    batch.req_id = r.u16();
    const auto count = r.u16();
    if (count == 0) throw DecodeError(std::string(what) + ": count is zero");
    batch.paths.reserve(count);
    for (std::uint16_t i = 0; i < count; ++i) {
        batch.paths.push_back(read_sync_path(r, what));
    }
    r.end(what);
    return batch;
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

    Bytes operator()(const TileSync& m) const {
        require_range(static_cast<int>(m.total), 1, static_cast<int>(tile::MaxSyncBytes),
                      "TILE_SYNC total");
        if (m.offset >= m.total) throw EncodeError("TILE_SYNC offset exceeds total");
        require_max(m.data.size(), tile::SyncChunkDataBytes, "TILE_SYNC chunk");
        if (static_cast<std::uint32_t>(m.offset + m.data.size()) > m.total) {
            throw EncodeError("TILE_SYNC offset+size exceeds total");
        }
        const bool complete = m.offset + m.data.size() == m.total;
        if (m.fin != complete) throw EncodeError("TILE_SYNC FIN must match total boundary");
        Writer w;
        w.u32(m.revision);
        w.u32(m.total);
        w.u16(m.offset);
        w.u8(m.fin ? tile::SyncFlagFin : 0x00);
        w.raw(m.data);
        return std::move(w).take();
    }

    Bytes operator()(const TileAction& m) const {
        if (m.tile_id == 0) throw EncodeError("TILE_ACTION tileId must be non-zero");
        Writer w;
        w.hex16(m.board_id, "TILE_ACTION boardId");
        w.u16(m.tile_id);
        return std::move(w).take();
    }

    Bytes operator()(const TileResult& m) const {
        if (m.tile_id == 0) throw EncodeError("TILE_RESULT tileId must be non-zero");
        require_range(m.result, tile::result::Ok, tile::result::Busy, "TILE_RESULT result");
        Writer w;
        w.hex16(m.board_id, "TILE_RESULT boardId");
        w.u16(m.tile_id);
        w.u8(m.result);
        return std::move(w).take();
    }

    Bytes operator()(const TileIconRequest& m) const {
        Writer w;
        w.hex16(m.icon_id, "TILE_ICON_REQ iconId");
        return std::move(w).take();
    }

    Bytes operator()(const TileIcon& m) const {
        require_range(static_cast<int>(m.total), 0, static_cast<int>(tile::MaxIconBytes),
                      "TILE_ICON total");
        require_max(m.data.size(), tile::IconChunkDataBytes, "TILE_ICON chunk");
        if (m.error) {
            if (!m.fin) throw EncodeError("TILE_ICON ERROR must be FIN");
            if (m.total != 0 || !m.data.empty()) {
                throw EncodeError("TILE_ICON ERROR must have total=0 and no data");
            }
        } else {
            if (m.total == 0) throw EncodeError("TILE_ICON total must be non-zero");
            if (m.data.empty()) throw EncodeError("TILE_ICON data must be non-empty");
        }
        std::uint8_t flags = m.fin ? tile::IconFlagFin : 0;
        if (m.error) flags |= tile::IconFlagError;
        Writer w;
        w.hex16(m.icon_id, "TILE_ICON iconId");
        w.u32(m.total);
        w.u8(flags);
        w.raw(m.data);
        return std::move(w).take();
    }

    Bytes operator()(const ClipboardSet& m) const { return encode_fragment(m.fin, m.data); }

    Bytes operator()(const MsgText& m) const {
        if (m.id == 0) throw EncodeError("MSG_TEXT id must be non-zero");
        require_range(static_cast<int>(m.total), 1,
                      static_cast<int>(message::MaxTextBytes), "MSG_TEXT total");
        require_range(static_cast<int>(m.data.size()), 0,
                      static_cast<int>(message::MaxTextChunkBytes), "MSG_TEXT chunk");
        if (m.data.size() > m.total) throw EncodeError("MSG_TEXT chunk exceeds total");
        Writer w;
        w.u64(m.id);
        w.u64(m.sent_at_ms);
        w.u32(m.total);
        w.u8(m.fin ? message::FlagFin : 0x00);
        w.raw(m.data);
        return std::move(w).take();
    }

    Bytes operator()(const MsgDelivered& m) const {
        require_range(static_cast<int>(m.ids.size()), 1,
                      static_cast<int>(message::MaxDeliveredPerFrame), "MSG_DELIVERED count");
        Writer w;
        w.u8(static_cast<std::uint8_t>(m.ids.size()));
        for (const auto id : m.ids) {
            if (id == 0) throw EncodeError("MSG_DELIVERED id must be non-zero");
            w.u64(id);
        }
        return std::move(w).take();
    }

    Bytes operator()(const MsgFileOffer& m) const {
        require_range(static_cast<int>(m.name.size()), 1,
                      static_cast<int>(attachment::MaxNameBytes), "MSG_FILE_OFFER name");
        require_range(static_cast<int>(m.caption.size()), 0,
                      static_cast<int>(attachment::MaxCaptionBytes),
                      "MSG_FILE_OFFER caption");
        require_range(static_cast<int>(m.purpose), attachment::purpose::Chat,
                      attachment::purpose::FolderDownload, "MSG_FILE_OFFER purpose");
        if (m.size < 0) throw EncodeError("MSG_FILE_OFFER size must not be negative");
        Writer w;
        w.u64(m.message_id);
        w.u32(m.transfer_id);
        w.u64(m.sent_at_ms);
        w.u8(m.purpose);
        w.u8(static_cast<std::uint8_t>(m.name.size()));
        w.str(m.name);
        w.u64(static_cast<std::uint64_t>(m.size));
        w.raw(m.sha256);
        w.u8(static_cast<std::uint8_t>(m.caption.size()));
        w.str(m.caption);
        return std::move(w).take();
    }

    Bytes operator()(const MsgFileAccept& m) const {
        require_range(static_cast<int>(m.result), attachment::accept_result::Accepted,
                      attachment::accept_result::Busy, "MSG_FILE_ACCEPT result");
        Writer w;
        w.u32(m.transfer_id);
        w.u8(m.result);
        return std::move(w).take();
    }

    Bytes operator()(const MsgFileData& m) const {
        require_range(static_cast<int>(m.data.size()), 1,
                      static_cast<int>(attachment::MaxChunkDataBytes), "MSG_FILE_DATA chunk");
        Writer w;
        w.u32(m.transfer_id);
        w.raw(m.data);
        return std::move(w).take();
    }

    Bytes operator()(const MsgFileCancel& m) const {
        require_range(static_cast<int>(m.reason), attachment::cancel_reason::UserCancel,
                      attachment::cancel_reason::Timeout, "MSG_FILE_CANCEL reason");
        Writer w;
        w.u32(m.transfer_id);
        w.u8(m.reason);
        return std::move(w).take();
    }

    Bytes operator()(const MsgFileResult& m) const {
        require_range(static_cast<int>(m.result), attachment::result::Ok,
                      attachment::result::SizeMismatch, "MSG_FILE_RESULT result");
        Writer w;
        w.u32(m.transfer_id);
        w.u8(m.result);
        return std::move(w).take();
    }

    Bytes operator()(const MsgTyping& m) const {
        return Bytes{m.typing ? std::uint8_t{1} : std::uint8_t{0}};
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
            std::uint8_t flags = 0;
            if (root.available) flags |= folder::RootFlagAvailable;
            if (root.writable) flags |= folder::RootFlagWritable;
            if (root.sync_ready) flags |= folder::RootFlagSyncReady;
            w.u8(flags);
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

    Bytes operator()(const SyncChanged& m) const {
        Writer w;
        w.hex16(m.root_id, "SYNC_CHANGED rootId");
        w.u32(m.generation);
        return std::move(w).take();
    }

    Bytes operator()(const SyncBegin& m) const {
        if (m.flags != 0) throw EncodeError("SYNC_BEGIN flags V1 must be 0");
        Writer w;
        w.u32(m.session_id);
        w.hex16(m.root_id, "SYNC_BEGIN rootId");
        w.u8(m.flags);
        return std::move(w).take();
    }

    Bytes operator()(const SyncBeginAck& m) const {
        if (!sync::begin_result::is_valid(m.result)) {
            throw EncodeError("SYNC_BEGIN_ACK result invalid");
        }
        Writer w;
        w.u32(m.session_id);
        w.hex16(m.root_id, "SYNC_BEGIN_ACK rootId");
        w.u8(m.result);
        w.u32(m.generation);
        return std::move(w).take();
    }

    Bytes operator()(const SyncManifest& m) const {
        require_max(m.entries.size(), sync::MaxEntries, "SYNC_MANIFEST entries");
        if (m.total > sync::MaxEntries) throw EncodeError("SYNC_MANIFEST total exceeds 20000");
        std::uint8_t flags = 0;
        if (m.fin) flags |= sync::ManifestFlagFin;
        if (m.truncated) flags |= sync::ManifestFlagTruncated;
        if (m.case_collision) flags |= sync::ManifestFlagCaseCollision;
        Writer w;
        w.u32(m.session_id);
        w.u32(m.generation);
        w.u16(m.seq);
        w.u16(m.total);
        w.u8(flags);
        w.u16(static_cast<std::uint16_t>(m.entries.size()));
        for (const auto& entry : m.entries) {
            write_sync_path(w, entry.path, "SYNC_MANIFEST");
            w.u8(entry.is_dir ? sync::EntryFlagDir : 0x00);
            if (entry.size < 0 || entry.mtime_ms < 0) {
                throw EncodeError("SYNC_MANIFEST size/mtime must not be negative");
            }
            w.u64(static_cast<std::uint64_t>(entry.size));
            w.u64(static_cast<std::uint64_t>(entry.mtime_ms));
        }
        const auto payload = std::move(w).take();
        require_max(payload.size(), kMaxPayloadSize, "SYNC_MANIFEST payload");
        return payload;
    }

    Bytes path_batch(std::uint32_t session_id, std::uint16_t req_id,
                     const std::vector<std::string>& paths, std::string_view what) const {
        if (paths.empty()) throw EncodeError(std::string(what) + ": paths empty");
        require_max(paths.size(), 0xFFFFu, what);
        Writer w;
        w.u32(session_id);
        w.u16(req_id);
        w.u16(static_cast<std::uint16_t>(paths.size()));
        for (const auto& path : paths) write_sync_path(w, path, what);
        const auto payload = std::move(w).take();
        require_max(payload.size(), kMaxPayloadSize, std::string(what) + " payload");
        return payload;
    }

    Bytes operator()(const SyncHashReq& m) const {
        return path_batch(m.session_id, m.req_id, m.paths, "SYNC_HASH_REQ");
    }

    Bytes operator()(const SyncHash& m) const {
        require_max(m.items.size(), 0xFFFFu, "SYNC_HASH items");
        Writer w;
        w.u32(m.session_id);
        w.u16(m.req_id);
        w.u16(static_cast<std::uint16_t>(m.items.size()));
        for (const auto& item : m.items) {
            write_sync_path(w, item.path, "SYNC_HASH");
            w.raw(item.sha256);
        }
        const auto payload = std::move(w).take();
        require_max(payload.size(), kMaxPayloadSize, "SYNC_HASH payload");
        return payload;
    }

    Bytes operator()(const SyncMkdir& m) const {
        return path_batch(m.session_id, m.req_id, m.paths, "SYNC_MKDIR");
    }

    Bytes operator()(const SyncDelete& m) const {
        return path_batch(m.session_id, m.req_id, m.paths, "SYNC_DELETE");
    }

    Bytes operator()(const SyncOpResult& m) const {
        if (!sync::op::is_valid(m.op)) throw EncodeError("SYNC_OP_RESULT op invalid");
        if (!sync::op_result::is_valid(m.result)) throw EncodeError("SYNC_OP_RESULT result invalid");
        Writer w;
        w.u32(m.session_id);
        w.u16(m.req_id);
        w.u8(m.op);
        w.u8(m.result);
        w.u16(m.failed);
        return std::move(w).take();
    }

    Bytes operator()(const SyncPullReq& m) const {
        if (m.expected_size < 0 || m.expected_mtime_ms < 0) {
            throw EncodeError("SYNC_PULL_REQ expected values must not be negative");
        }
        Writer w;
        w.u32(m.session_id);
        w.u32(m.xfer_id);
        write_sync_path(w, m.path, "SYNC_PULL_REQ");
        w.u64(static_cast<std::uint64_t>(m.expected_size));
        w.u64(static_cast<std::uint64_t>(m.expected_mtime_ms));
        return std::move(w).take();
    }

    Bytes operator()(const SyncPullBegin& m) const {
        if (m.size < 0 || m.mtime_ms < 0 || m.offset < 0) {
            throw EncodeError("SYNC_PULL_BEGIN metadata must not be negative");
        }
        Writer w;
        w.u32(m.session_id);
        w.u32(m.xfer_id);
        write_sync_path(w, m.path, "SYNC_PULL_BEGIN");
        w.u64(static_cast<std::uint64_t>(m.size));
        w.u64(static_cast<std::uint64_t>(m.mtime_ms));
        w.raw(m.sha256);
        w.u64(static_cast<std::uint64_t>(m.offset));
        return std::move(w).take();
    }

    Bytes operator()(const SyncPushBegin& m) const {
        if (m.size < 0 || m.mtime_ms < 0) {
            throw EncodeError("SYNC_PUSH_BEGIN metadata must not be negative");
        }
        if ((m.flags & ~sync::PushFlagOverwrite) != 0) {
            throw EncodeError("SYNC_PUSH_BEGIN flags reserved bits set");
        }
        Writer w;
        w.u32(m.session_id);
        w.u32(m.xfer_id);
        write_sync_path(w, m.path, "SYNC_PUSH_BEGIN");
        w.u64(static_cast<std::uint64_t>(m.size));
        w.u64(static_cast<std::uint64_t>(m.mtime_ms));
        w.raw(m.sha256);
        w.u8(m.flags);
        return std::move(w).take();
    }

    Bytes operator()(const SyncFileAccept& m) const {
        if (!sync::file_accept::is_valid(m.result)) {
            throw EncodeError("SYNC_FILE_ACCEPT result invalid");
        }
        Writer w;
        w.u32(m.session_id);
        w.u32(m.xfer_id);
        w.u8(m.result);
        return std::move(w).take();
    }

    Bytes operator()(const SyncFileData& m) const {
        if (m.offset < 0) throw EncodeError("SYNC_FILE_DATA offset must not be negative");
        require_max(m.data.size(), sync::MaxFileChunkBytes, "SYNC_FILE_DATA chunk");
        Writer w;
        w.u32(m.session_id);
        w.u32(m.xfer_id);
        w.u64(static_cast<std::uint64_t>(m.offset));
        w.u8(m.fin ? sync::FileDataFlagFin : 0x00);
        w.raw(m.data);
        return std::move(w).take();
    }

    Bytes operator()(const SyncFileResult& m) const {
        if (!sync::file_result::is_valid(m.result)) throw EncodeError("SYNC_FILE_RESULT result invalid");
        if (m.detail.size() > 255) throw EncodeError("SYNC_FILE_RESULT detail exceeds 255 bytes");
        Writer w;
        w.u32(m.session_id);
        w.u32(m.xfer_id);
        w.u8(m.result);
        w.u8(static_cast<std::uint8_t>(m.detail.size()));
        w.str(m.detail);
        return std::move(w).take();
    }

    Bytes operator()(const SyncEnd& m) const {
        if (!sync::end_result::is_valid(m.result)) throw EncodeError("SYNC_END result invalid");
        Writer w;
        w.u32(m.session_id);
        w.u8(m.result);
        w.u32(m.added);
        w.u32(m.updated);
        w.u32(m.deleted);
        w.u32(m.conflicts);
        w.u32(m.failed);
        return std::move(w).take();
    }

    Bytes operator()(const SyncCancel& m) const {
        Writer w;
        w.u32(m.session_id);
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
    Bytes operator()(const ClipboardTableSnapshot& m) const {
        if (!clipboard_table::is_valid_table(m.table)) {
            throw EncodeError("CLIPBOARD_TABLE_SNAPSHOT table out of range");
        }
        if (m.total > clipboard_table::MaxEntries) {
            throw EncodeError("CLIPBOARD_TABLE_SNAPSHOT total exceeds 100");
        }
        if (m.entries.size() > clipboard_table::MaxEntriesPerSnapshot) {
            throw EncodeError("CLIPBOARD_TABLE_SNAPSHOT page exceeds 16");
        }
        if (m.flags != 0) throw EncodeError("CLIPBOARD_TABLE_SNAPSHOT flags reserved");
        if (m.total == 0) {
            if (m.start != 0 || !m.entries.empty()) {
                throw EncodeError("CLIPBOARD_TABLE_SNAPSHOT empty table must have no entries");
            }
        } else {
            if (m.start >= m.total) throw EncodeError("CLIPBOARD_TABLE_SNAPSHOT start exceeds total");
            if (m.entries.empty()) throw EncodeError("CLIPBOARD_TABLE_SNAPSHOT page must not be empty");
            if (static_cast<std::size_t>(m.start) + m.entries.size() > m.total) {
                throw EncodeError("CLIPBOARD_TABLE_SNAPSHOT page exceeds total");
            }
        }
        Writer w;
        w.u8(m.table);
        w.u64(m.revision);
        w.u16(m.start);
        w.u16(m.total);
        w.u8(m.flags);
        for (const auto& entry : m.entries) write_entry(w, entry, true);
        return std::move(w).take();
    }

    Bytes operator()(const ClipboardTableDelta& m) const {
        if (!clipboard_table::is_valid_table(m.table)) {
            throw EncodeError("CLIPBOARD_TABLE_DELTA table out of range");
        }
        if (!clipboard_table::delta_action::is_valid(m.action)) {
            throw EncodeError("CLIPBOARD_TABLE_DELTA action out of range");
        }
        const bool has_metadata = clipboard_table::delta_action::has_metadata(m.action);
        if (has_metadata) {
            if (m.id == 0 || m.entry.id != m.id) {
                throw EncodeError("CLIPBOARD_TABLE_DELTA metadata id mismatch");
            }
        } else if (m.action == clipboard_table::delta_action::Remove) {
            if (m.id == 0) throw EncodeError("CLIPBOARD_TABLE_DELTA remove id must not be 0");
        } else if (m.id != 0) {
            throw EncodeError("CLIPBOARD_TABLE_DELTA clear/trim/reset id must be 0");
        }
        Writer w;
        w.u8(m.table);
        w.u64(m.revision);
        w.u8(m.action);
        w.u64(m.id);
        if (has_metadata) write_entry(w, m.entry, false);
        return std::move(w).take();
    }

    Bytes operator()(const ClipboardTableItemRequest& m) const {
        if (m.req_id == 0) throw EncodeError("CLIPBOARD_TABLE_ITEM_REQ reqId must not be 0");
        if (!clipboard_table::is_valid_table(m.table)) {
            throw EncodeError("CLIPBOARD_TABLE_ITEM_REQ table out of range");
        }
        if (m.id == 0) throw EncodeError("CLIPBOARD_TABLE_ITEM_REQ id must not be 0");
        if (!clipboard_table::is_valid_kind(m.kind)) {
            throw EncodeError("CLIPBOARD_TABLE_ITEM_REQ kind out of range");
        }
        if (m.flags != 0) throw EncodeError("CLIPBOARD_TABLE_ITEM_REQ flags reserved");
        Writer w;
        w.u32(m.req_id);
        w.u8(m.table);
        w.u64(m.id);
        w.u8(m.kind);
        w.raw(m.sha256);
        w.u8(m.flags);
        return std::move(w).take();
    }

    Bytes operator()(const ClipboardTableItem& m) const {
        if (m.req_id == 0) throw EncodeError("CLIPBOARD_TABLE_ITEM reqId must not be 0");
        if (!clipboard_table::is_valid_table(m.table)) {
            throw EncodeError("CLIPBOARD_TABLE_ITEM table out of range");
        }
        if (m.id == 0) throw EncodeError("CLIPBOARD_TABLE_ITEM id must not be 0");
        if (!clipboard_table::is_valid_kind(m.kind)) {
            throw EncodeError("CLIPBOARD_TABLE_ITEM kind out of range");
        }
        require_max(m.data.size(), clipboard_table::ItemChunkDataBytes,
                    "CLIPBOARD_TABLE_ITEM chunk");
        std::uint8_t flags = 0;
        if (m.fin) flags |= clipboard_table::ItemFlagFin;
        if (m.error) flags |= clipboard_table::ItemFlagError;
        if (m.error) {
            if (!m.fin || m.total != 0 || !m.data.empty()) {
                throw EncodeError("CLIPBOARD_TABLE_ITEM ERROR must be FIN with no data");
            }
            if (std::any_of(m.sha256.begin(), m.sha256.end(),
                            [](std::uint8_t b) { return b != 0; })) {
                throw EncodeError("CLIPBOARD_TABLE_ITEM ERROR must have zero hash");
            }
        } else {
            const auto max_total = clipboard_table::max_total_for(m.kind);
            if (m.total == 0 || m.total > max_total) {
                throw EncodeError("CLIPBOARD_TABLE_ITEM total out of range");
            }
            if (m.data.empty()) throw EncodeError("CLIPBOARD_TABLE_ITEM data must not be empty");
        }
        Writer w;
        w.u32(m.req_id);
        w.u8(m.table);
        w.u64(m.id);
        w.u8(m.kind);
        w.u32(m.total);
        w.raw(m.sha256);
        w.u8(flags);
        w.raw(m.data);
        return std::move(w).take();
    }

    Bytes operator()(const ClipboardTableItemAck& m) const {
        if (m.req_id == 0) throw EncodeError("CLIPBOARD_TABLE_ITEM_ACK reqId must not be 0");
        if (!clipboard_table::is_valid_table(m.table)) {
            throw EncodeError("CLIPBOARD_TABLE_ITEM_ACK table out of range");
        }
        if (m.id == 0) throw EncodeError("CLIPBOARD_TABLE_ITEM_ACK id must not be 0");
        require_range(m.result, clipboard_table::result::Ok,
                      clipboard_table::result::Disabled, "CLIPBOARD_TABLE_ITEM_ACK result");
        Writer w;
        w.u32(m.req_id);
        w.u8(m.table);
        w.u64(m.id);
        w.u8(m.result);
        return std::move(w).take();
    }

    Bytes operator()(const ClipboardTableOp& m) const {
        if (m.req_id == 0) throw EncodeError("CLIPBOARD_TABLE_OP reqId must not be 0");
        if (!clipboard_table::is_valid_table(m.table)) {
            throw EncodeError("CLIPBOARD_TABLE_OP table out of range");
        }
        if (!clipboard_table::op_action::is_valid(m.action)) {
            throw EncodeError("CLIPBOARD_TABLE_OP action out of range");
        }
        const bool needs_id = m.action == clipboard_table::op_action::Pin ||
                              m.action == clipboard_table::op_action::Unpin ||
                              m.action == clipboard_table::op_action::Remove;
        if (needs_id && m.id == 0) throw EncodeError("CLIPBOARD_TABLE_OP id must not be 0");
        if (!needs_id && m.id != 0) throw EncodeError("CLIPBOARD_TABLE_OP id must be 0");
        Writer w;
        w.u32(m.req_id);
        w.u8(m.table);
        w.u8(m.action);
        w.u64(m.id);
        return std::move(w).take();
    }

    Bytes operator()(const ClipboardTableResult& m) const {
        if (m.req_id == 0) throw EncodeError("CLIPBOARD_TABLE_RESULT reqId must not be 0");
        if (!clipboard_table::is_valid_table(m.table)) {
            throw EncodeError("CLIPBOARD_TABLE_RESULT table out of range");
        }
        if (!clipboard_table::op_action::is_valid(m.action)) {
            throw EncodeError("CLIPBOARD_TABLE_RESULT action out of range");
        }
        require_range(m.result, clipboard_table::result::Ok,
                      clipboard_table::result::Disabled, "CLIPBOARD_TABLE_RESULT result");
        Writer w;
        w.u32(m.req_id);
        w.u8(m.table);
        w.u8(m.action);
        w.u8(m.result);
        w.u64(m.revision);
        return std::move(w).take();
    }

    Bytes operator()(const ClipboardPasteByEntry& m) const {
        if (m.req_id == 0) throw EncodeError("CLIPBOARD_PASTE_BY_ENTRY reqId must not be 0");
        if (!clipboard_table::is_valid_table(m.table)) {
            throw EncodeError("CLIPBOARD_PASTE_BY_ENTRY table out of range");
        }
        if (m.id == 0) throw EncodeError("CLIPBOARD_PASTE_BY_ENTRY id must not be 0");
        if ((m.flags & ~clipboard_table::PasteFlagCopyOnly) != 0) {
            throw EncodeError("CLIPBOARD_PASTE_BY_ENTRY flags reserved");
        }
        Writer w;
        w.u32(m.req_id);
        w.u8(m.table);
        w.u64(m.id);
        w.u8(m.flags);
        return std::move(w).take();
    }

    Bytes operator()(const ClipboardPasteResult& m) const {
        if (m.req_id == 0) throw EncodeError("CLIPBOARD_PASTE_RESULT reqId must not be 0");
        if (!clipboard_table::is_valid_table(m.table)) {
            throw EncodeError("CLIPBOARD_PASTE_RESULT table out of range");
        }
        require_range(m.result, clipboard_table::result::Ok,
                      clipboard_table::result::Disabled, "CLIPBOARD_PASTE_RESULT result");
        Writer w;
        w.u32(m.req_id);
        w.u8(m.table);
        w.u64(m.id);
        w.u8(m.result);
        return std::move(w).take();
    }

    Bytes operator()(const ClipboardApplyEntry& m) const {
        if (m.req_id == 0) throw EncodeError("CLIPBOARD_APPLY_ENTRY reqId must not be 0");
        if (!clipboard_table::is_valid_table(m.table)) {
            throw EncodeError("CLIPBOARD_APPLY_ENTRY table out of range");
        }
        if (m.id == 0) throw EncodeError("CLIPBOARD_APPLY_ENTRY id must not be 0");
        if (m.flags != 0) throw EncodeError("CLIPBOARD_APPLY_ENTRY flags reserved");
        Writer w;
        w.u32(m.req_id);
        w.u8(m.table);
        w.u64(m.id);
        w.u8(m.flags);
        return std::move(w).take();
    }

    Bytes operator()(const ClipboardApplyResult& m) const {
        if (m.req_id == 0) throw EncodeError("CLIPBOARD_APPLY_RESULT reqId must not be 0");
        if (!clipboard_table::is_valid_table(m.table)) {
            throw EncodeError("CLIPBOARD_APPLY_RESULT table out of range");
        }
        require_range(m.result, clipboard_table::result::Ok,
                      clipboard_table::result::Disabled, "CLIPBOARD_APPLY_RESULT result");
        Writer w;
        w.u32(m.req_id);
        w.u8(m.table);
        w.u64(m.id);
        w.u8(m.result);
        return std::move(w).take();
    }

    Bytes operator()(const ClipboardApplyContent& m) const {
        if (m.req_id == 0) throw EncodeError("CLIPBOARD_APPLY_CONTENT reqId must not be 0");
        if (!clipboard_table::is_valid_kind(m.kind)) {
            throw EncodeError("CLIPBOARD_APPLY_CONTENT kind out of range");
        }
        const auto max_total = clipboard_table::max_total_for(m.kind);
        if (m.total == 0 || m.total > max_total) {
            throw EncodeError("CLIPBOARD_APPLY_CONTENT total out of range");
        }
        require_max(m.data.size(), clipboard_table::ApplyChunkDataBytes,
                    "CLIPBOARD_APPLY_CONTENT chunk");
        Writer w;
        w.u32(m.req_id);
        w.u8(m.kind);
        w.u32(m.total);
        w.u8(m.fin ? clipboard_table::ItemFlagFin : 0x00);
        w.raw(m.data);
        return std::move(w).take();
    }

    Bytes operator()(const ClipboardContentResult& m) const {
        if (m.req_id == 0) throw EncodeError("CLIPBOARD_CONTENT_RESULT reqId must not be 0");
        require_range(m.result, clipboard_table::result::Ok,
                      clipboard_table::result::Disabled, "CLIPBOARD_CONTENT_RESULT result");
        Writer w;
        w.u32(m.req_id);
        w.u8(m.result);
        return std::move(w).take();
    }

    Bytes operator()(const ClipboardTableImport& m) const {
        if (m.req_id == 0) throw EncodeError("CLIPBOARD_TABLE_IMPORT reqId must not be 0");
        if (!clipboard_table::is_valid_kind(m.kind)) {
            throw EncodeError("CLIPBOARD_TABLE_IMPORT kind out of range");
        }
        const auto max_total = clipboard_table::max_total_for(m.kind);
        if (m.total == 0 || m.total > max_total) {
            throw EncodeError("CLIPBOARD_TABLE_IMPORT total out of range");
        }
        require_max(m.data.size(), clipboard_table::ImportChunkDataBytes,
                    "CLIPBOARD_TABLE_IMPORT chunk");
        Writer w;
        w.u32(m.req_id);
        w.u8(m.kind);
        w.u64(m.created_at_ms);
        w.u32(m.total);
        w.raw(m.sha256);
        w.u8(m.fin ? clipboard_table::ImportFlagFin : 0x00);
        w.raw(m.data);
        return std::move(w).take();
    }

    Bytes operator()(const ClipboardTableImportResult& m) const {
        if (m.req_id == 0) throw EncodeError("CLIPBOARD_TABLE_IMPORT_RESULT reqId must not be 0");
        require_range(m.result, clipboard_table::result::Ok,
                      clipboard_table::result::Disabled,
                      "CLIPBOARD_TABLE_IMPORT_RESULT result");
        Writer w;
        w.u32(m.req_id);
        w.u8(m.result);
        w.u64(m.id);
        return std::move(w).take();
    }

    Bytes operator()(const Unknown& m) const { return m.payload; }

private:
    static void write_entry(Writer& w, const ClipboardTableEntry& e, bool with_id) {
        if (e.id == 0) throw EncodeError("CLIPBOARD_TABLE entry id must not be 0");
        if (!clipboard_table::is_valid_kind(e.kind)) {
            throw EncodeError("CLIPBOARD_TABLE entry kind out of range");
        }
        if ((e.flags & ~clipboard_table::EntryFlagPinned) != 0) {
            throw EncodeError("CLIPBOARD_TABLE entry flags reserved");
        }
        const auto max_total = clipboard_table::max_total_for(e.kind);
        if (e.size_bytes > max_total) {
            throw EncodeError("CLIPBOARD_TABLE entry size out of range");
        }
        require_max(e.preview.size(), clipboard_table::MaxPreviewBytes,
                    "CLIPBOARD_TABLE entry preview");
        if (with_id) w.u64(e.id);
        w.u8(e.kind);
        w.u8(e.flags);
        w.u64(e.created_at_ms);
        w.u32(e.size_bytes);
        w.u16(e.width);
        w.u16(e.height);
        w.raw(e.sha256);
        w.u16(static_cast<std::uint16_t>(e.preview.size()));
        w.str(e.preview);
    }
};

// ---------------------------------------------------------------------------
// Payload decoders
// ---------------------------------------------------------------------------

void require_table(uint8_t table, std::string_view what) {
    if (!clipboard_table::is_valid_table(table)) {
        throw DecodeError(std::string(what) + " table out of range");
    }
}

void require_kind(uint8_t kind, std::string_view what) {
    if (!clipboard_table::is_valid_kind(kind)) {
        throw DecodeError(std::string(what) + " kind out of range");
    }
}

void require_result(uint8_t result, std::string_view what) {
    if (!clipboard_table::result::is_valid(result)) {
        throw DecodeError(std::string(what) + " result out of range");
    }
}

ClipboardTableEntry decode_entry_metadata(Reader& r, std::string_view what, bool with_id) {
    ClipboardTableEntry e;
    if (with_id) {
        e.id = r.u64();
        if (e.id == 0) throw DecodeError(std::string(what) + " id must not be 0");
    }
    if (r.remaining() < 52) throw DecodeError(std::string(what) + " metadata truncated");
    e.kind = r.u8();
    require_kind(e.kind, what);
    e.flags = r.u8();
    if ((e.flags & ~clipboard_table::EntryFlagPinned) != 0) {
        throw DecodeError(std::string(what) + " flags reserved");
    }
    e.created_at_ms = r.u64();
    e.size_bytes = r.u32();
    if (e.size_bytes > clipboard_table::max_total_for(e.kind)) {
        throw DecodeError(std::string(what) + " size out of range");
    }
    e.width = r.u16();
    e.height = r.u16();
    const auto hash = r.take(32);
    std::copy(hash.begin(), hash.end(), e.sha256.begin());
    const auto preview_len = r.u16();
    if (preview_len > clipboard_table::MaxPreviewBytes) {
        throw DecodeError(std::string(what) + " preview too long");
    }
    if (r.remaining() < preview_len) {
        throw DecodeError(std::string(what) + " preview truncated");
    }
    e.preview = r.str(preview_len);
    return e;
}

ClipboardTableSnapshot decode_clipboard_table_snapshot(Reader& r) {
    if (r.remaining() < clipboard_table::SnapshotHeaderBytes) {
        throw DecodeError("CLIPBOARD_TABLE_SNAPSHOT header truncated");
    }
    ClipboardTableSnapshot m;
    m.table = r.u8();
    require_table(m.table, "CLIPBOARD_TABLE_SNAPSHOT");
    m.revision = r.u64();
    m.start = r.u16();
    m.total = r.u16();
    m.flags = r.u8();
    if (m.flags != 0) throw DecodeError("CLIPBOARD_TABLE_SNAPSHOT flags reserved");
    if (m.total > clipboard_table::MaxEntries) {
        throw DecodeError("CLIPBOARD_TABLE_SNAPSHOT total exceeds 100");
    }
    if (m.total == 0) {
        if (m.start != 0 || r.remaining() != 0) {
            throw DecodeError("CLIPBOARD_TABLE_SNAPSHOT empty table malformed");
        }
        return m;
    }
    if (m.start >= m.total) throw DecodeError("CLIPBOARD_TABLE_SNAPSHOT start exceeds total");
    while (r.remaining() > 0) {
        if (m.entries.size() == clipboard_table::MaxEntriesPerSnapshot) {
            throw DecodeError("CLIPBOARD_TABLE_SNAPSHOT page exceeds 16");
        }
        auto e = decode_entry_metadata(r, "CLIPBOARD_TABLE_SNAPSHOT", true);
        for (const auto& existing : m.entries) {
            if (existing.id == e.id) {
                throw DecodeError("CLIPBOARD_TABLE_SNAPSHOT duplicate id");
            }
        }
        m.entries.push_back(std::move(e));
    }
    if (m.entries.empty()) throw DecodeError("CLIPBOARD_TABLE_SNAPSHOT page empty");
    if (static_cast<std::size_t>(m.start) + m.entries.size() > m.total) {
        throw DecodeError("CLIPBOARD_TABLE_SNAPSHOT page exceeds total");
    }
    return m;
}

ClipboardTableDelta decode_clipboard_table_delta(Reader& r) {
    if (r.remaining() < clipboard_table::DeltaHeaderBytes) {
        throw DecodeError("CLIPBOARD_TABLE_DELTA header truncated");
    }
    ClipboardTableDelta m;
    m.table = r.u8();
    require_table(m.table, "CLIPBOARD_TABLE_DELTA");
    m.revision = r.u64();
    m.action = r.u8();
    if (!clipboard_table::delta_action::is_valid(m.action)) {
        throw DecodeError("CLIPBOARD_TABLE_DELTA action out of range");
    }
    m.id = r.u64();
    const bool has_metadata = clipboard_table::delta_action::has_metadata(m.action);
    if (has_metadata) {
        if (m.id == 0) throw DecodeError("CLIPBOARD_TABLE_DELTA metadata id must not be 0");
        m.entry = decode_entry_metadata(r, "CLIPBOARD_TABLE_DELTA", false);
        m.entry.id = m.id;
        r.end("CLIPBOARD_TABLE_DELTA");
        return m;
    }
    if (m.action == clipboard_table::delta_action::Remove) {
        if (m.id == 0) throw DecodeError("CLIPBOARD_TABLE_DELTA remove id must not be 0");
    } else if (m.id != 0) {
        throw DecodeError("CLIPBOARD_TABLE_DELTA clear/trim/reset id must be 0");
    }
    if (r.remaining() != 0) throw DecodeError("CLIPBOARD_TABLE_DELTA trailing bytes");
    return m;
}

ClipboardTableItemRequest decode_clipboard_table_item_req(Reader& r) {
    r.expect_size(47, "CLIPBOARD_TABLE_ITEM_REQ");
    ClipboardTableItemRequest m;
    m.req_id = r.u32();
    if (m.req_id == 0) throw DecodeError("CLIPBOARD_TABLE_ITEM_REQ reqId must not be 0");
    m.table = r.u8();
    require_table(m.table, "CLIPBOARD_TABLE_ITEM_REQ");
    m.id = r.u64();
    if (m.id == 0) throw DecodeError("CLIPBOARD_TABLE_ITEM_REQ id must not be 0");
    m.kind = r.u8();
    require_kind(m.kind, "CLIPBOARD_TABLE_ITEM_REQ");
    const auto hash = r.take(32);
    std::copy(hash.begin(), hash.end(), m.sha256.begin());
    m.flags = r.u8();
    if (m.flags != 0) throw DecodeError("CLIPBOARD_TABLE_ITEM_REQ flags reserved");
    return m;
}

ClipboardTableItem decode_clipboard_table_item(Reader& r) {
    if (r.remaining() < clipboard_table::ItemHeaderBytes) {
        throw DecodeError("CLIPBOARD_TABLE_ITEM header truncated");
    }
    ClipboardTableItem m;
    m.req_id = r.u32();
    if (m.req_id == 0) throw DecodeError("CLIPBOARD_TABLE_ITEM reqId must not be 0");
    m.table = r.u8();
    require_table(m.table, "CLIPBOARD_TABLE_ITEM");
    m.id = r.u64();
    if (m.id == 0) throw DecodeError("CLIPBOARD_TABLE_ITEM id must not be 0");
    m.kind = r.u8();
    require_kind(m.kind, "CLIPBOARD_TABLE_ITEM");
    m.total = r.u32();
    const auto hash = r.take(32);
    std::copy(hash.begin(), hash.end(), m.sha256.begin());
    const auto flags = r.u8();
    if ((flags & ~(clipboard_table::ItemFlagFin | clipboard_table::ItemFlagError)) != 0) {
        throw DecodeError("CLIPBOARD_TABLE_ITEM flags reserved");
    }
    m.fin = (flags & clipboard_table::ItemFlagFin) != 0;
    m.error = (flags & clipboard_table::ItemFlagError) != 0;
    if (m.error) {
        if (!m.fin || m.total != 0 || r.remaining() != 0) {
            throw DecodeError("CLIPBOARD_TABLE_ITEM ERROR malformed");
        }
        if (std::any_of(m.sha256.begin(), m.sha256.end(),
                        [](std::uint8_t b) { return b != 0; })) {
            throw DecodeError("CLIPBOARD_TABLE_ITEM ERROR hash must be zero");
        }
        return m;
    }
    if (m.total == 0 || m.total > clipboard_table::max_total_for(m.kind)) {
        throw DecodeError("CLIPBOARD_TABLE_ITEM total out of range");
    }
    if (r.remaining() == 0) throw DecodeError("CLIPBOARD_TABLE_ITEM data empty");
    if (r.remaining() > clipboard_table::ItemChunkDataBytes) {
        throw DecodeError("CLIPBOARD_TABLE_ITEM chunk exceeds 4045");
    }
    if (r.remaining() > m.total) {
        throw DecodeError("CLIPBOARD_TABLE_ITEM chunk exceeds total");
    }
    m.data = decode_rest(r);
    return m;
}

ClipboardTableItemAck decode_clipboard_table_item_ack(Reader& r) {
    r.expect_size(14, "CLIPBOARD_TABLE_ITEM_ACK");
    ClipboardTableItemAck m;
    m.req_id = r.u32();
    if (m.req_id == 0) throw DecodeError("CLIPBOARD_TABLE_ITEM_ACK reqId must not be 0");
    m.table = r.u8();
    require_table(m.table, "CLIPBOARD_TABLE_ITEM_ACK");
    m.id = r.u64();
    if (m.id == 0) throw DecodeError("CLIPBOARD_TABLE_ITEM_ACK id must not be 0");
    m.result = r.u8();
    require_result(m.result, "CLIPBOARD_TABLE_ITEM_ACK");
    return m;
}

ClipboardTableOp decode_clipboard_table_op(Reader& r) {
    r.expect_size(14, "CLIPBOARD_TABLE_OP");
    ClipboardTableOp m;
    m.req_id = r.u32();
    if (m.req_id == 0) throw DecodeError("CLIPBOARD_TABLE_OP reqId must not be 0");
    m.table = r.u8();
    require_table(m.table, "CLIPBOARD_TABLE_OP");
    m.action = r.u8();
    if (!clipboard_table::op_action::is_valid(m.action)) {
        throw DecodeError("CLIPBOARD_TABLE_OP action out of range");
    }
    m.id = r.u64();
    const bool needs_id = m.action == clipboard_table::op_action::Pin ||
                          m.action == clipboard_table::op_action::Unpin ||
                          m.action == clipboard_table::op_action::Remove;
    if (needs_id && m.id == 0) throw DecodeError("CLIPBOARD_TABLE_OP id must not be 0");
    if (!needs_id && m.id != 0) throw DecodeError("CLIPBOARD_TABLE_OP id must be 0");
    return m;
}

ClipboardTableResult decode_clipboard_table_result(Reader& r) {
    r.expect_size(15, "CLIPBOARD_TABLE_RESULT");
    ClipboardTableResult m;
    m.req_id = r.u32();
    if (m.req_id == 0) throw DecodeError("CLIPBOARD_TABLE_RESULT reqId must not be 0");
    m.table = r.u8();
    require_table(m.table, "CLIPBOARD_TABLE_RESULT");
    m.action = r.u8();
    if (!clipboard_table::op_action::is_valid(m.action)) {
        throw DecodeError("CLIPBOARD_TABLE_RESULT action out of range");
    }
    m.result = r.u8();
    require_result(m.result, "CLIPBOARD_TABLE_RESULT");
    m.revision = r.u64();
    return m;
}

ClipboardPasteByEntry decode_clipboard_paste_by_entry(Reader& r) {
    r.expect_size(14, "CLIPBOARD_PASTE_BY_ENTRY");
    ClipboardPasteByEntry m;
    m.req_id = r.u32();
    if (m.req_id == 0) throw DecodeError("CLIPBOARD_PASTE_BY_ENTRY reqId must not be 0");
    m.table = r.u8();
    require_table(m.table, "CLIPBOARD_PASTE_BY_ENTRY");
    m.id = r.u64();
    if (m.id == 0) throw DecodeError("CLIPBOARD_PASTE_BY_ENTRY id must not be 0");
    m.flags = r.u8();
    if ((m.flags & ~clipboard_table::PasteFlagCopyOnly) != 0) {
        throw DecodeError("CLIPBOARD_PASTE_BY_ENTRY flags reserved");
    }
    return m;
}

ClipboardPasteResult decode_clipboard_paste_result(Reader& r) {
    r.expect_size(14, "CLIPBOARD_PASTE_RESULT");
    ClipboardPasteResult m;
    m.req_id = r.u32();
    if (m.req_id == 0) throw DecodeError("CLIPBOARD_PASTE_RESULT reqId must not be 0");
    m.table = r.u8();
    require_table(m.table, "CLIPBOARD_PASTE_RESULT");
    m.id = r.u64();
    m.result = r.u8();
    require_result(m.result, "CLIPBOARD_PASTE_RESULT");
    return m;
}

ClipboardApplyEntry decode_clipboard_apply_entry(Reader& r) {
    r.expect_size(14, "CLIPBOARD_APPLY_ENTRY");
    ClipboardApplyEntry m;
    m.req_id = r.u32();
    if (m.req_id == 0) throw DecodeError("CLIPBOARD_APPLY_ENTRY reqId must not be 0");
    m.table = r.u8();
    require_table(m.table, "CLIPBOARD_APPLY_ENTRY");
    m.id = r.u64();
    if (m.id == 0) throw DecodeError("CLIPBOARD_APPLY_ENTRY id must not be 0");
    m.flags = r.u8();
    if (m.flags != 0) throw DecodeError("CLIPBOARD_APPLY_ENTRY flags reserved");
    return m;
}

ClipboardApplyResult decode_clipboard_apply_result(Reader& r) {
    r.expect_size(14, "CLIPBOARD_APPLY_RESULT");
    ClipboardApplyResult m;
    m.req_id = r.u32();
    if (m.req_id == 0) throw DecodeError("CLIPBOARD_APPLY_RESULT reqId must not be 0");
    m.table = r.u8();
    require_table(m.table, "CLIPBOARD_APPLY_RESULT");
    m.id = r.u64();
    m.result = r.u8();
    require_result(m.result, "CLIPBOARD_APPLY_RESULT");
    return m;
}

ClipboardApplyContent decode_clipboard_apply_content(Reader& r) {
    if (r.remaining() < clipboard_table::ApplyHeaderBytes) {
        throw DecodeError("CLIPBOARD_APPLY_CONTENT header truncated");
    }
    ClipboardApplyContent m;
    m.req_id = r.u32();
    if (m.req_id == 0) throw DecodeError("CLIPBOARD_APPLY_CONTENT reqId must not be 0");
    m.kind = r.u8();
    require_kind(m.kind, "CLIPBOARD_APPLY_CONTENT");
    m.total = r.u32();
    if (m.total == 0 || m.total > clipboard_table::max_total_for(m.kind)) {
        throw DecodeError("CLIPBOARD_APPLY_CONTENT total out of range");
    }
    const auto flags = r.u8();
    if ((flags & ~clipboard_table::ItemFlagFin) != 0) {
        throw DecodeError("CLIPBOARD_APPLY_CONTENT flags reserved");
    }
    m.fin = (flags & clipboard_table::ItemFlagFin) != 0;
    if (r.remaining() > clipboard_table::ApplyChunkDataBytes) {
        throw DecodeError("CLIPBOARD_APPLY_CONTENT chunk exceeds 4086");
    }
    m.data = decode_rest(r);
    return m;
}

ClipboardContentResult decode_clipboard_content_result(Reader& r) {
    r.expect_size(5, "CLIPBOARD_CONTENT_RESULT");
    ClipboardContentResult m;
    m.req_id = r.u32();
    if (m.req_id == 0) throw DecodeError("CLIPBOARD_CONTENT_RESULT reqId must not be 0");
    m.result = r.u8();
    require_result(m.result, "CLIPBOARD_CONTENT_RESULT");
    return m;
}

ClipboardTableImport decode_clipboard_table_import(Reader& r) {
    if (r.remaining() < clipboard_table::ImportHeaderBytes) {
        throw DecodeError("CLIPBOARD_TABLE_IMPORT header truncated");
    }
    ClipboardTableImport m;
    m.req_id = r.u32();
    if (m.req_id == 0) throw DecodeError("CLIPBOARD_TABLE_IMPORT reqId must not be 0");
    m.kind = r.u8();
    require_kind(m.kind, "CLIPBOARD_TABLE_IMPORT");
    m.created_at_ms = r.u64();
    m.total = r.u32();
    if (m.total == 0 || m.total > clipboard_table::max_total_for(m.kind)) {
        throw DecodeError("CLIPBOARD_TABLE_IMPORT total out of range");
    }
    const auto hash = r.take(32);
    std::copy(hash.begin(), hash.end(), m.sha256.begin());
    const auto flags = r.u8();
    if ((flags & ~clipboard_table::ImportFlagFin) != 0) {
        throw DecodeError("CLIPBOARD_TABLE_IMPORT flags reserved");
    }
    m.fin = (flags & clipboard_table::ImportFlagFin) != 0;
    if (r.remaining() > clipboard_table::ImportChunkDataBytes) {
        throw DecodeError("CLIPBOARD_TABLE_IMPORT chunk exceeds 4046");
    }
    m.data = decode_rest(r);
    return m;
}

ClipboardTableImportResult decode_clipboard_table_import_result(Reader& r) {
    r.expect_size(13, "CLIPBOARD_TABLE_IMPORT_RESULT");
    ClipboardTableImportResult m;
    m.req_id = r.u32();
    if (m.req_id == 0) throw DecodeError("CLIPBOARD_TABLE_IMPORT_RESULT reqId must not be 0");
    m.result = r.u8();
    require_result(m.result, "CLIPBOARD_TABLE_IMPORT_RESULT");
    m.id = r.u64();
    return m;
}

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

TileSync decode_tile_sync(Reader& r) {
    if (r.remaining() < tile::SyncHeaderBytes) throw DecodeError("TILE_SYNC too short");
    TileSync m;
    m.revision = r.u32();
    m.total = r.u32();
    m.offset = r.u16();
    const auto flags = r.u8();
    if ((flags & ~tile::SyncFlagFin) != 0) throw DecodeError("TILE_SYNC reserved flags set");
    if (m.total < 1 || m.total > tile::MaxSyncBytes) throw DecodeError("TILE_SYNC total out of range");
    if (m.offset >= m.total) throw DecodeError("TILE_SYNC offset exceeds total");
    m.fin = (flags & tile::SyncFlagFin) != 0;
    m.data = decode_rest(r);
    if (m.data.size() > tile::SyncChunkDataBytes) throw DecodeError("TILE_SYNC chunk too large");
    if (static_cast<std::uint32_t>(m.offset + m.data.size()) > m.total) {
        throw DecodeError("TILE_SYNC offset+size exceeds total");
    }
    const bool complete = m.offset + m.data.size() == m.total;
    if (m.fin != complete) throw DecodeError("TILE_SYNC FIN/total mismatch");
    return m;
}

TileAction decode_tile_action(Reader& r) {
    r.expect_size(18, "TILE_ACTION");
    TileAction m;
    m.board_id = r.hex16();
    m.tile_id = r.u16();
    if (m.tile_id == 0) throw DecodeError("TILE_ACTION tileId must be non-zero");
    return m;
}

TileResult decode_tile_result(Reader& r) {
    r.expect_size(19, "TILE_RESULT");
    TileResult m;
    m.board_id = r.hex16();
    m.tile_id = r.u16();
    if (m.tile_id == 0) throw DecodeError("TILE_RESULT tileId must be non-zero");
    m.result = r.u8();
    if (!tile::result::is_valid(m.result)) throw DecodeError("TILE_RESULT result out of range");
    return m;
}

TileIconRequest decode_tile_icon_req(Reader& r) {
    r.expect_size(tile::IconIdBytes, "TILE_ICON_REQ");
    return TileIconRequest{r.hex16()};
}

TileIcon decode_tile_icon(Reader& r) {
    if (r.remaining() < tile::IconHeaderBytes) throw DecodeError("TILE_ICON truncated");
    TileIcon m;
    m.icon_id = r.hex16();
    m.total = r.u32();
    const auto flags = r.u8();
    if ((flags & ~(tile::IconFlagFin | tile::IconFlagError)) != 0) {
        throw DecodeError("TILE_ICON reserved flags set");
    }
    m.fin = (flags & tile::IconFlagFin) != 0;
    m.error = (flags & tile::IconFlagError) != 0;
    m.data = decode_rest(r);
    if (m.data.size() > tile::IconChunkDataBytes) throw DecodeError("TILE_ICON chunk too large");
    if (m.total > tile::MaxIconBytes) throw DecodeError("TILE_ICON total out of range");
    if (m.error) {
        if (!m.fin) throw DecodeError("TILE_ICON ERROR must be FIN");
        if (m.total != 0 || !m.data.empty()) {
            throw DecodeError("TILE_ICON ERROR must have total=0 and no data");
        }
    } else {
        if (m.total == 0) throw DecodeError("TILE_ICON total must be non-zero");
        if (m.data.empty()) throw DecodeError("TILE_ICON data must be non-empty");
    }
    return m;
}

MsgText decode_msg_text(Reader& r) {
    constexpr std::size_t kFixed = 8 + 8 + 4 + 1;
    if (r.remaining() < kFixed) throw DecodeError("MSG_TEXT too short");
    MsgText m;
    m.id = r.u64();
    if (m.id == 0) throw DecodeError("MSG_TEXT id must be non-zero");
    m.sent_at_ms = r.u64();
    m.total = r.u32();
    if (m.total < 1 || m.total > message::MaxTextBytes) {
        throw DecodeError("MSG_TEXT total out of range");
    }
    const auto flags = r.u8();
    m.fin = (flags & message::FlagFin) != 0;
    m.data = decode_rest(r);
    if (m.data.size() > message::MaxTextChunkBytes) {
        throw DecodeError("MSG_TEXT chunk too large");
    }
    if (m.data.size() > m.total) throw DecodeError("MSG_TEXT chunk exceeds total");
    return m;
}

MsgDelivered decode_msg_delivered(Reader& r) {
    if (r.remaining() < 1) throw DecodeError("MSG_DELIVERED missing count");
    const auto count = r.u8();
    if (count < 1 || count > message::MaxDeliveredPerFrame) {
        throw DecodeError("MSG_DELIVERED count out of range");
    }
    if (r.remaining() != static_cast<std::size_t>(count) * 8) {
        throw DecodeError("MSG_DELIVERED length mismatch");
    }
    MsgDelivered m;
    m.ids.reserve(count);
    for (std::uint8_t i = 0; i < count; ++i) {
        const auto id = r.u64();
        if (id == 0) throw DecodeError("MSG_DELIVERED id must be non-zero");
        m.ids.push_back(id);
    }
    return m;
}

MsgFileOffer decode_msg_file_offer(Reader& r) {
    constexpr std::size_t kMinFixed = 8 + 4 + 8 + 1 + 1 + 8 + attachment::Sha256Bytes + 1;
    if (r.remaining() < kMinFixed) throw DecodeError("MSG_FILE_OFFER too short");
    MsgFileOffer m;
    m.message_id = r.u64();
    m.transfer_id = r.u32();
    m.sent_at_ms = r.u64();
    m.purpose = r.u8();
    if (m.purpose < attachment::purpose::Chat ||
        m.purpose > attachment::purpose::FolderDownload) {
        throw DecodeError("MSG_FILE_OFFER purpose out of range");
    }
    const auto name_len = r.u8();
    if (name_len == 0) throw DecodeError("MSG_FILE_OFFER nameLen out of range");
    if (r.remaining() < static_cast<std::size_t>(name_len) + 8 +
                            attachment::Sha256Bytes + 1) {
        throw DecodeError("MSG_FILE_OFFER name truncated");
    }
    m.name = r.str(name_len);
    const auto size = r.u64();
    if (size > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        throw DecodeError("MSG_FILE_OFFER size exceeds int64");
    }
    m.size = static_cast<std::int64_t>(size);
    const auto sha = r.take(attachment::Sha256Bytes);
    std::copy(sha.begin(), sha.end(), m.sha256.begin());
    const auto caption_len = r.u8();
    if (r.remaining() != caption_len) throw DecodeError("MSG_FILE_OFFER length mismatch");
    m.caption = r.str(caption_len);
    return m;
}

MsgFileAccept decode_msg_file_accept(Reader& r) {
    r.expect_size(5, "MSG_FILE_ACCEPT");
    MsgFileAccept m{r.u32(), r.u8()};
    if (m.result > attachment::accept_result::Busy) {
        throw DecodeError("MSG_FILE_ACCEPT result out of range");
    }
    return m;
}

MsgFileData decode_msg_file_data(Reader& r) {
    if (r.remaining() < 5) throw DecodeError("MSG_FILE_DATA missing tid");
    MsgFileData m;
    m.transfer_id = r.u32();
    m.data = decode_rest(r);
    if (m.data.size() > attachment::MaxChunkDataBytes) {
        throw DecodeError("MSG_FILE_DATA chunk too large");
    }
    return m;
}

MsgFileCancel decode_msg_file_cancel(Reader& r) {
    r.expect_size(5, "MSG_FILE_CANCEL");
    MsgFileCancel m{r.u32(), r.u8()};
    if (m.reason > attachment::cancel_reason::Timeout) {
        throw DecodeError("MSG_FILE_CANCEL reason out of range");
    }
    return m;
}

MsgFileResult decode_msg_file_result(Reader& r) {
    r.expect_size(5, "MSG_FILE_RESULT");
    MsgFileResult m{r.u32(), r.u8()};
    if (m.result > attachment::result::SizeMismatch) {
        throw DecodeError("MSG_FILE_RESULT result out of range");
    }
    return m;
}

MsgTyping decode_msg_typing(Reader& r) {
    r.expect_size(1, "MSG_TYPING");
    const auto typing = r.u8();
    if (typing > 1) throw DecodeError("MSG_TYPING value must be 0/1");
    return MsgTyping{typing == 1};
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
        constexpr std::uint8_t allowed = folder::RootFlagAvailable | folder::RootFlagWritable |
                                         folder::RootFlagSyncReady;
        if ((flags & ~allowed) != 0) {
            throw DecodeError("FOLDER_SYNC flags reserved bits set");
        }
        root.available = (flags & folder::RootFlagAvailable) != 0;
        root.writable = (flags & folder::RootFlagWritable) != 0;
        root.sync_ready = (flags & folder::RootFlagSyncReady) != 0;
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

SyncChanged decode_sync_changed(Reader& r) {
    r.expect_size(20, "SYNC_CHANGED");
    SyncChanged m;
    m.root_id = r.hex16();
    m.generation = r.u32();
    return m;
}

SyncBegin decode_sync_begin(Reader& r) {
    r.expect_size(21, "SYNC_BEGIN");
    SyncBegin m;
    m.session_id = r.u32();
    m.root_id = r.hex16();
    m.flags = r.u8();
    if (m.flags != 0) throw DecodeError("SYNC_BEGIN flags V1 must be 0");
    return m;
}

SyncBeginAck decode_sync_begin_ack(Reader& r) {
    r.expect_size(25, "SYNC_BEGIN_ACK");
    SyncBeginAck m;
    m.session_id = r.u32();
    m.root_id = r.hex16();
    m.result = r.u8();
    if (!sync::begin_result::is_valid(m.result)) {
        throw DecodeError("SYNC_BEGIN_ACK result invalid");
    }
    m.generation = r.u32();
    return m;
}

SyncManifest decode_sync_manifest(Reader& r) {
    if (r.remaining() < sync::ManifestHeaderBytes) {
        throw DecodeError("SYNC_MANIFEST header truncated");
    }
    SyncManifest m;
    m.session_id = r.u32();
    m.generation = r.u32();
    m.seq = r.u16();
    m.total = r.u16();
    if (m.total > sync::MaxEntries) throw DecodeError("SYNC_MANIFEST total exceeds 20000");
    const auto flags = r.u8();
    if ((flags & ~(sync::ManifestFlagFin | sync::ManifestFlagTruncated |
                   sync::ManifestFlagCaseCollision)) != 0) {
        throw DecodeError("SYNC_MANIFEST flags reserved bits set");
    }
    m.fin = (flags & sync::ManifestFlagFin) != 0;
    m.truncated = (flags & sync::ManifestFlagTruncated) != 0;
    m.case_collision = (flags & sync::ManifestFlagCaseCollision) != 0;
    const auto count = r.u16();
    if (count > sync::MaxEntries) throw DecodeError("SYNC_MANIFEST count exceeds 20000");
    m.entries.reserve(count);
    for (std::uint16_t n = 0; n < count; ++n) {
        SyncManifestEntry entry;
        entry.path = read_sync_path(r, "SYNC_MANIFEST");
        const auto entry_flags = r.u8();
        if ((entry_flags & ~sync::EntryFlagDir) != 0) {
            throw DecodeError("SYNC_MANIFEST entry flags reserved bits set");
        }
        entry.is_dir = (entry_flags & sync::EntryFlagDir) != 0;
        const auto size = r.u64();
        const auto mtime = r.u64();
        if (size > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) ||
            mtime > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
            throw DecodeError("SYNC_MANIFEST size/mtime overflow");
        }
        entry.size = static_cast<std::int64_t>(size);
        entry.mtime_ms = static_cast<std::int64_t>(mtime);
        m.entries.push_back(std::move(entry));
    }
    r.end("SYNC_MANIFEST");
    return m;
}

SyncHashReq decode_sync_hash_req(Reader& r) {
    auto batch = decode_path_batch(r, "SYNC_HASH_REQ");
    return SyncHashReq{batch.session_id, batch.req_id, std::move(batch.paths)};
}

SyncHash decode_sync_hash(Reader& r) {
    if (r.remaining() < 8) throw DecodeError("SYNC_HASH header truncated");
    SyncHash m;
    m.session_id = r.u32();
    m.req_id = r.u16();
    const auto count = r.u16();
    m.items.reserve(count);
    for (std::uint16_t n = 0; n < count; ++n) {
        SyncHashItem item;
        item.path = read_sync_path(r, "SYNC_HASH");
        const auto sha = r.take(32);
        std::copy(sha.begin(), sha.end(), item.sha256.begin());
        m.items.push_back(std::move(item));
    }
    r.end("SYNC_HASH");
    return m;
}

SyncMkdir decode_sync_mkdir(Reader& r) {
    auto batch = decode_path_batch(r, "SYNC_MKDIR");
    return SyncMkdir{batch.session_id, batch.req_id, std::move(batch.paths)};
}

SyncDelete decode_sync_delete(Reader& r) {
    auto batch = decode_path_batch(r, "SYNC_DELETE");
    return SyncDelete{batch.session_id, batch.req_id, std::move(batch.paths)};
}

SyncOpResult decode_sync_op_result(Reader& r) {
    r.expect_size(10, "SYNC_OP_RESULT");
    SyncOpResult m;
    m.session_id = r.u32();
    m.req_id = r.u16();
    m.op = r.u8();
    m.result = r.u8();
    m.failed = r.u16();
    if (!sync::op::is_valid(m.op)) throw DecodeError("SYNC_OP_RESULT op invalid");
    if (!sync::op_result::is_valid(m.result)) throw DecodeError("SYNC_OP_RESULT result invalid");
    return m;
}

SyncPullReq decode_sync_pull_req(Reader& r) {
    if (r.remaining() < 8) throw DecodeError("SYNC_PULL_REQ header truncated");
    SyncPullReq m;
    m.session_id = r.u32();
    m.xfer_id = r.u32();
    m.path = read_sync_path(r, "SYNC_PULL_REQ");
    const auto expected_size = r.u64();
    const auto expected_mtime = r.u64();
    if (expected_size > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) ||
        expected_mtime > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        throw DecodeError("SYNC_PULL_REQ expected value overflow");
    }
    m.expected_size = static_cast<std::int64_t>(expected_size);
    m.expected_mtime_ms = static_cast<std::int64_t>(expected_mtime);
    r.end("SYNC_PULL_REQ");
    return m;
}

SyncPullBegin decode_sync_pull_begin(Reader& r) {
    if (r.remaining() < 8) throw DecodeError("SYNC_PULL_BEGIN header truncated");
    SyncPullBegin m;
    m.session_id = r.u32();
    m.xfer_id = r.u32();
    m.path = read_sync_path(r, "SYNC_PULL_BEGIN");
    const auto size = r.u64();
    const auto mtime = r.u64();
    if (size > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) ||
        mtime > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        throw DecodeError("SYNC_PULL_BEGIN metadata overflow");
    }
    const auto sha = r.take(32);
    std::copy(sha.begin(), sha.end(), m.sha256.begin());
    const auto offset = r.u64();
    if (offset > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        throw DecodeError("SYNC_PULL_BEGIN offset overflow");
    }
    m.size = static_cast<std::int64_t>(size);
    m.mtime_ms = static_cast<std::int64_t>(mtime);
    m.offset = static_cast<std::int64_t>(offset);
    r.end("SYNC_PULL_BEGIN");
    return m;
}

SyncPushBegin decode_sync_push_begin(Reader& r) {
    if (r.remaining() < 8) throw DecodeError("SYNC_PUSH_BEGIN header truncated");
    SyncPushBegin m;
    m.session_id = r.u32();
    m.xfer_id = r.u32();
    m.path = read_sync_path(r, "SYNC_PUSH_BEGIN");
    const auto size = r.u64();
    const auto mtime = r.u64();
    if (size > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) ||
        mtime > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        throw DecodeError("SYNC_PUSH_BEGIN metadata overflow");
    }
    const auto sha = r.take(32);
    std::copy(sha.begin(), sha.end(), m.sha256.begin());
    m.flags = r.u8();
    if ((m.flags & ~sync::PushFlagOverwrite) != 0) {
        throw DecodeError("SYNC_PUSH_BEGIN flags reserved bits set");
    }
    m.size = static_cast<std::int64_t>(size);
    m.mtime_ms = static_cast<std::int64_t>(mtime);
    r.end("SYNC_PUSH_BEGIN");
    return m;
}

SyncFileAccept decode_sync_file_accept(Reader& r) {
    r.expect_size(9, "SYNC_FILE_ACCEPT");
    SyncFileAccept m;
    m.session_id = r.u32();
    m.xfer_id = r.u32();
    m.result = r.u8();
    if (!sync::file_accept::is_valid(m.result)) {
        throw DecodeError("SYNC_FILE_ACCEPT result invalid");
    }
    return m;
}

SyncFileData decode_sync_file_data(Reader& r) {
    if (r.remaining() < sync::FileDataHeaderBytes) {
        throw DecodeError("SYNC_FILE_DATA header truncated");
    }
    SyncFileData m;
    m.session_id = r.u32();
    m.xfer_id = r.u32();
    const auto offset = r.u64();
    if (offset > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        throw DecodeError("SYNC_FILE_DATA offset overflow");
    }
    m.offset = static_cast<std::int64_t>(offset);
    const auto flags = r.u8();
    if ((flags & ~sync::FileDataFlagFin) != 0) {
        throw DecodeError("SYNC_FILE_DATA flags reserved bits set");
    }
    m.fin = (flags & sync::FileDataFlagFin) != 0;
    m.data = decode_rest(r);
    if (m.data.size() > sync::MaxFileChunkBytes) {
        throw DecodeError("SYNC_FILE_DATA chunk exceeds 4079");
    }
    return m;
}

SyncFileResult decode_sync_file_result(Reader& r) {
    if (r.remaining() < 10) throw DecodeError("SYNC_FILE_RESULT header truncated");
    SyncFileResult m;
    m.session_id = r.u32();
    m.xfer_id = r.u32();
    m.result = r.u8();
    if (!sync::file_result::is_valid(m.result)) throw DecodeError("SYNC_FILE_RESULT result invalid");
    const auto detail_len = r.u8();
    m.detail = r.str(detail_len);
    r.end("SYNC_FILE_RESULT");
    return m;
}

SyncEnd decode_sync_end(Reader& r) {
    r.expect_size(25, "SYNC_END");
    SyncEnd m;
    m.session_id = r.u32();
    m.result = r.u8();
    if (!sync::end_result::is_valid(m.result)) throw DecodeError("SYNC_END result invalid");
    m.added = r.u32();
    m.updated = r.u32();
    m.deleted = r.u32();
    m.conflicts = r.u32();
    m.failed = r.u32();
    return m;
}

SyncCancel decode_sync_cancel(Reader& r) {
    r.expect_size(4, "SYNC_CANCEL");
    return SyncCancel{r.u32()};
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
#include "codec_detail.h"

#include <algorithm>
#include <utility>

namespace fennec::protocol::codec_detail {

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

    Bytes path_batch(std::uint32_t session_id, std::uint16_t req_id,
                     const std::vector<std::string>& paths, std::string_view what) {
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


}  // namespace fennec::protocol::codec_detail

#include "fennec/protocol/tile_document.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <set>
#include <stdexcept>
#include <string_view>
#include <unordered_set>

#include "fennec/protocol/codec.h"
#include "fennec/protocol/constants.h"

namespace fennec::protocol {
namespace {

class DocWriter {
public:
    void u8(std::uint8_t v) { b_.push_back(v); }
    void u16(std::uint16_t v) {
        b_.push_back(static_cast<std::uint8_t>(v & 0xFF));
        b_.push_back(static_cast<std::uint8_t>((v >> 8) & 0xFF));
    }
    void u32(std::uint32_t v) {
        for (int i = 0; i < 4; ++i) b_.push_back(static_cast<std::uint8_t>((v >> (8 * i)) & 0xFF));
    }
    void raw(std::span<const std::uint8_t> data) { b_.insert(b_.end(), data.begin(), data.end()); }
    void str(std::string_view s) {
        b_.insert(b_.end(), reinterpret_cast<const std::uint8_t*>(s.data()),
                  reinterpret_cast<const std::uint8_t*>(s.data()) + s.size());
    }
    const std::vector<std::uint8_t>& bytes() const noexcept { return b_; }
    std::vector<std::uint8_t> take() { return std::move(b_); }

private:
    std::vector<std::uint8_t> b_;
};

class DocReader {
public:
    explicit DocReader(std::span<const std::uint8_t> data) : data_(data) {}

    [[nodiscard]] std::size_t remaining() const noexcept { return data_.size() - pos_; }
    [[nodiscard]] bool at_end() const noexcept { return pos_ == data_.size(); }

    std::uint8_t u8(std::string_view what) {
        need(1, what);
        return data_[pos_++];
    }
    std::uint16_t u16(std::string_view what) {
        need(2, what);
        const auto v = static_cast<std::uint16_t>(
            static_cast<std::uint16_t>(data_[pos_]) |
            (static_cast<std::uint16_t>(data_[pos_ + 1]) << 8));
        pos_ += 2;
        return v;
    }
    std::uint32_t u32(std::string_view what) {
        need(4, what);
        std::uint32_t v = 0;
        for (int i = 0; i < 4; ++i) v |= static_cast<std::uint32_t>(data_[pos_ + i]) << (8 * i);
        pos_ += 4;
        return v;
    }
    std::string str(std::size_t count, std::string_view what) {
        need(count, what);
        const std::string out(reinterpret_cast<const char*>(data_.data() + pos_), count);
        pos_ += count;
        return out;
    }
    std::span<const std::uint8_t> bytes(std::size_t count, std::string_view what) {
        need(count, what);
        const auto out = data_.subspan(pos_, count);
        pos_ += count;
        return out;
    }

private:
    void need(std::size_t count, std::string_view what) const {
        if (remaining() < count) throw std::runtime_error(std::string(what) + " truncated");
    }
    std::span<const std::uint8_t> data_;
    std::size_t pos_ = 0;
};

bool overlaps(const TileInfo& a, const TileInfo& b) {
    return a.col < b.col + b.span_w && b.col < a.col + a.span_w &&
           a.row < b.row + b.span_h && b.row < a.row + a.span_h;
}

std::string encode_hex_or_zero(const std::string& hex, std::string_view what) {
    if (hex.empty()) return std::string(16, '\0');
    auto parsed = hex_to_16(hex, what);
    if (!parsed.ok()) throw std::runtime_error(parsed.error());
    return std::string(reinterpret_cast<const char*>(parsed.value().data()), 16);
}

void validate_tile(const TileInfo& tile, std::uint8_t columns) {
    if (tile.id == 0) throw std::runtime_error("TILE_SYNC tile id must be non-zero");
    if (tile.row > tile::MaxRow) throw std::runtime_error("TILE_SYNC row out of range");
    if (tile.col >= columns) throw std::runtime_error("TILE_SYNC col out of range");
    if (tile.span_w < 1 || tile.span_w > tile::MaxSpanW || tile.span_h < 1 ||
        tile.span_h > tile::MaxSpanH) {
        throw std::runtime_error("TILE_SYNC span out of range");
    }
    if (tile.col + tile.span_w > columns) {
        throw std::runtime_error("TILE_SYNC col+spanW exceeds columns");
    }
    if (!tile::live_kind::is_valid(tile.live_kind)) {
        throw std::runtime_error("TILE_SYNC liveKind out of range");
    }
    if (!tile::live_style::is_valid(tile.live_style)) {
        throw std::runtime_error("TILE_SYNC liveStyle out of range");
    }
    if (tile.label.size() > tile::MaxLabelBytes) {
        throw std::runtime_error("TILE_SYNC label exceeds 48 bytes");
    }
}

}  // namespace

Result<std::vector<std::uint8_t>> encode_tile_document(const TileDocument& document) {
    try {
        if (document.version != kTileDocumentVersion) {
            throw std::runtime_error("TILE_SYNC document version must be 2");
        }
        if (document.boards.size() > tile::MaxBoards) {
            throw std::runtime_error("TILE_SYNC board count exceeds 8");
        }
        DocWriter w;
        w.u8(document.version);
        const auto default_id = encode_hex_or_zero(document.default_board_id, "defaultBoardId");
        w.raw(std::span<const std::uint8_t>(
            reinterpret_cast<const std::uint8_t*>(default_id.data()), default_id.size()));
        w.u8(static_cast<std::uint8_t>(document.boards.size()));
        std::set<std::string> board_ids;
        for (const auto& board : document.boards) {
            const auto board_id = encode_hex_or_zero(board.id, "boardId");
            const auto board_hex = bytes_to_hex(std::span<const std::uint8_t>(
                reinterpret_cast<const std::uint8_t*>(board_id.data()), board_id.size()));
            if (!board_ids.insert(board_hex).second) {
                throw std::runtime_error("TILE_SYNC duplicate board id");
            }
            w.raw(std::span<const std::uint8_t>(
                reinterpret_cast<const std::uint8_t*>(board_id.data()), board_id.size()));
            if (board.name.size() > tile::MaxNameBytes) {
                throw std::runtime_error("TILE_SYNC board name exceeds 64 bytes");
            }
            w.u8(static_cast<std::uint8_t>(board.name.size()));
            w.str(board.name);
            if (board.columns < tile::MinColumns || board.columns > tile::MaxColumns) {
                throw std::runtime_error("TILE_SYNC columns out of range");
            }
            w.u8(board.columns);
            if (board.tiles.size() > tile::MaxTilesPerBoard) {
                throw std::runtime_error("TILE_SYNC tile count exceeds 64");
            }
            w.u16(static_cast<std::uint16_t>(board.tiles.size()));
            std::set<std::uint16_t> tile_ids;
            std::vector<TileInfo> placed;
            placed.reserve(board.tiles.size());
            for (const auto& tile : board.tiles) {
                validate_tile(tile, board.columns);
                if (!tile_ids.insert(tile.id).second) {
                    throw std::runtime_error("TILE_SYNC duplicate tile id in board");
                }
                for (const auto& other : placed) {
                    if (overlaps(tile, other)) {
                        throw std::runtime_error("TILE_SYNC overlapping tiles in board");
                    }
                }
                placed.push_back(tile);
                w.u16(tile.id);
                w.u8(tile.row);
                w.u8(tile.col);
                w.u8(tile.span_w);
                w.u8(tile.span_h);
                w.u32(tile.color_argb);
                const auto icon = encode_hex_or_zero(tile.icon_id, "iconId");
                w.raw(std::span<const std::uint8_t>(
                    reinterpret_cast<const std::uint8_t*>(icon.data()), icon.size()));
                w.u8(static_cast<std::uint8_t>(tile.label.size()));
                w.str(tile.label);
                w.u8(tile.live_kind);
                w.u8(tile.live_style);
                w.u8(tile.live_flags);
                w.u8(tile.live_aux);
            }
        }
        auto bytes = w.take();
        if (bytes.size() > tile::MaxSyncBytes) {
            throw std::runtime_error("TILE_SYNC document exceeds 128KiB");
        }
        return bytes;
    } catch (const std::exception& e) {
        return make_error(e.what());
    }
}

Result<TileDocument> decode_tile_document(std::span<const std::uint8_t> payload) {
    try {
        DocReader r(payload);
        TileDocument document;
        document.version = r.u8("TILE_SYNC version");
        if (document.version != kTileDocumentVersion) {
            throw std::runtime_error("TILE_SYNC unsupported document version");
        }
        const auto default_bytes = r.bytes(tile::IconIdBytes, "TILE_SYNC defaultBoardId");
        const auto default_hex = bytes_to_hex(default_bytes);
        document.default_board_id =
            default_hex == std::string(32, '0') ? std::string() : default_hex;
        const auto board_count = r.u8("TILE_SYNC boardCount");
        if (board_count > tile::MaxBoards) throw std::runtime_error("TILE_SYNC boardCount exceeds 8");
        std::set<std::string> board_ids;
        for (std::uint8_t bi = 0; bi < board_count; ++bi) {
            const auto id_bytes = r.bytes(tile::IconIdBytes, "TILE_SYNC board id");
            TileBoardInfo board;
            board.id = bytes_to_hex(id_bytes);
            if (!board_ids.insert(board.id).second) {
                throw std::runtime_error("TILE_SYNC duplicate board id");
            }
            const auto name_len = r.u8("TILE_SYNC board nameLen");
            if (name_len > tile::MaxNameBytes) {
                throw std::runtime_error("TILE_SYNC board name exceeds 64 bytes");
            }
            board.name = r.str(name_len, "TILE_SYNC board name");
            board.columns = r.u8("TILE_SYNC columns");
            if (board.columns < tile::MinColumns || board.columns > tile::MaxColumns) {
                throw std::runtime_error("TILE_SYNC columns out of range");
            }
            const auto tile_count = r.u16("TILE_SYNC tileCount");
            if (tile_count > tile::MaxTilesPerBoard) {
                throw std::runtime_error("TILE_SYNC board tileCount exceeds 64");
            }
            board.tiles.reserve(tile_count);
            std::set<std::uint16_t> tile_ids;
            for (std::uint16_t ti = 0; ti < tile_count; ++ti) {
                TileInfo tile;
                tile.id = r.u16("TILE_SYNC tile id");
                if (tile.id == 0) throw std::runtime_error("TILE_SYNC tile id must be non-zero");
                if (!tile_ids.insert(tile.id).second) {
                    throw std::runtime_error("TILE_SYNC duplicate tile id in board");
                }
                tile.row = r.u8("TILE_SYNC row");
                tile.col = r.u8("TILE_SYNC col");
                tile.span_w = r.u8("TILE_SYNC spanW");
                tile.span_h = r.u8("TILE_SYNC spanH");
                if (tile.row > tile::MaxRow || tile.col >= board.columns ||
                    tile.span_w < 1 || tile.span_w > tile::MaxSpanW || tile.span_h < 1 ||
                    tile.span_h > tile::MaxSpanH || tile.col + tile.span_w > board.columns) {
                    throw std::runtime_error("TILE_SYNC tile geometry out of range");
                }
                tile.color_argb = r.u32("TILE_SYNC color");
                const auto icon_bytes = r.bytes(tile::IconIdBytes, "TILE_SYNC iconId");
                const auto icon_hex = bytes_to_hex(icon_bytes);
                tile.icon_id = icon_hex == std::string(32, '0') ? std::string() : icon_hex;
                const auto label_len = r.u8("TILE_SYNC labelLen");
                if (label_len > tile::MaxLabelBytes) {
                    throw std::runtime_error("TILE_SYNC label exceeds 48 bytes");
                }
                tile.label = r.str(label_len, "TILE_SYNC label");
                tile.live_kind = r.u8("TILE_SYNC liveKind");
                tile.live_style = r.u8("TILE_SYNC liveStyle");
                tile.live_flags = r.u8("TILE_SYNC liveFlags");
                tile.live_aux = r.u8("TILE_SYNC liveAux");
                if (!tile::live_kind::is_valid(tile.live_kind) ||
                    !tile::live_style::is_valid(tile.live_style)) {
                    throw std::runtime_error("TILE_SYNC live kind/style out of range");
                }
                for (const auto& other : board.tiles) {
                    if (overlaps(tile, other)) {
                        throw std::runtime_error("TILE_SYNC overlapping tiles in board");
                    }
                }
                if (tile.color_argb >> 24 != 0xFF) {
                    tile.color_argb |= 0xFF000000u;
                }
                board.tiles.push_back(std::move(tile));
            }
            document.boards.push_back(std::move(board));
        }
        if (!r.at_end()) throw std::runtime_error("TILE_SYNC trailing bytes");
        return document;
    } catch (const std::exception& e) {
        return make_error(e.what());
    }
}

}  // namespace fennec::protocol
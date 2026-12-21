// Tile-board layout document carried by TILE_SYNC (protocol v2.2, doc version 2).
// Qt-free, wire-oriented: strings are UTF-8 bytes, ids are 32 lowercase hex chars.
// 0.42.0 起板为扁平磁贴列表（自由画布 + 网格吸附），每 tile 带绝对 row/col/span；
// 无分组层。PC builds it from TileLayoutStore; Android parses it read-only.
// Action targets never appear here.
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "fennec/result.h"

namespace fennec::protocol {

inline constexpr std::uint8_t kTileDocumentVersion = 2;

struct TileInfo {
    std::uint16_t id = 0;
    std::uint8_t row = 0;
    std::uint8_t col = 0;
    std::uint8_t span_w = 1;
    std::uint8_t span_h = 1;
    std::uint32_t color_argb = 0xFF000000u;
    std::string icon_id;  // empty = no icon
    std::string label;    // UTF-8, <=48 bytes
    std::uint8_t live_kind = 0;
    std::uint8_t live_style = 0;
    std::uint8_t live_flags = 0;
    std::uint8_t live_aux = 0;
};

struct TileBoardInfo {
    std::string id;    // 32 lowercase hex
    std::string name;  // UTF-8, <=64 bytes
    std::uint8_t columns = 4;
    std::vector<TileInfo> tiles;
};

struct TileDocument {
    std::uint8_t version = kTileDocumentVersion;
    std::string default_board_id;  // empty = no default
    std::vector<TileBoardInfo> boards;
};

// Encodes the document payload (without TILE_SYNC framing header).
Result<std::vector<std::uint8_t>> encode_tile_document(const TileDocument& document);

// Parses and validates a complete document payload.
Result<TileDocument> decode_tile_document(std::span<const std::uint8_t> payload);

}  // namespace fennec::protocol
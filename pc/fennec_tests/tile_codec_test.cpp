#include <ostream>
#include "doctest/doctest.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "fennec/protocol/codec.h"
#include "fennec/protocol/constants.h"
#include "fennec/protocol/messages.h"
#include "fennec/protocol/tile_document.h"

namespace {

using Bytes = std::vector<std::uint8_t>;
using fennec::protocol::TileBoardInfo;
using fennec::protocol::TileDocument;
using fennec::protocol::TileInfo;

constexpr std::string_view kBoardId = "00112233445566778899aabbccddeeff";
constexpr std::string_view kIconId = "0123456789abcdef0123456789abcdef";

const fennec::protocol::ParsedFrame& decode_ok(const fennec::protocol::Message& m, std::uint8_t seq = 0x5A) {
    static fennec::protocol::ParsedFrame frame;
    const auto encoded = fennec::protocol::encode(m, seq);
    REQUIRE(encoded.ok());
    const auto decoded = fennec::protocol::decode(encoded.value());
    REQUIRE(decoded.ok());
    frame = decoded.value();
    return frame;
}

TileDocument sample_document() {
    TileDocument document;
    document.default_board_id = std::string(kBoardId);
    TileBoardInfo board;
    board.id = std::string(kBoardId);
    board.name = "办公";
    board.columns = 4;
    board.tiles.push_back(TileInfo{
        1, 0, 0, 2, 1, 0xFF0078D4u, std::string(kIconId), "代码", 0, 0, 0, 0});
    board.tiles.push_back(TileInfo{
        2, 0, 2, 1, 2, 0xFF8764B8u, "ffeeddccbbaa99887766554433221100", "浏览器", 0, 0, 0, 0});
    document.boards.push_back(std::move(board));
    return document;
}

std::string hex_of(const Bytes& bytes) {
    return fennec::protocol::bytes_to_hex(std::span<const std::uint8_t>(bytes.data(), bytes.size()));
}

}  // namespace

TEST_SUITE("tile_protocol") {
    TEST_CASE("TILE_SYNC exact bytes and fields") {
        const auto document = fennec::protocol::encode_tile_document(sample_document());
        REQUIRE(document.ok());
        const Bytes data(document.value().begin(), document.value().begin() + 64);
        const auto encoded = fennec::protocol::encode(
            fennec::protocol::TileSync{7, 121, 0, false, data}, 0x3E);
        REQUIRE(encoded.ok());
        CHECK(hex_of(encoded.value()) ==
              "4b00793e07000000790000000000000200112233445566778899aabbccddeeff0100112233445566778899"
              "aabbccddeeff06e58a9ee585ac040200010000000201d47800ff0123456789abcdef0123");
        const auto decoded = fennec::protocol::decode(encoded.value());
        REQUIRE(decoded.ok());
        const auto& m = std::get<fennec::protocol::TileSync>(decoded.value().message);
        CHECK(m.revision == 7);
        CHECK(m.total == 121);
        CHECK(m.offset == 0);
        CHECK_FALSE(m.fin);
        CHECK(m.data == data);
    }

    TEST_CASE("TILE_ACTION / TILE_RESULT exact bytes") {
        const auto action = fennec::protocol::encode(
            fennec::protocol::TileAction{std::string(kBoardId), 1}, 0x40);
        REQUIRE(action.ok());
        CHECK(hex_of(action.value()) ==
              "12007a4000112233445566778899aabbccddeeff0100");
        const auto action_decoded = fennec::protocol::decode(action.value());
        REQUIRE(action_decoded.ok());
        const auto& a = std::get<fennec::protocol::TileAction>(action_decoded.value().message);
        CHECK(a.board_id == kBoardId);
        CHECK(a.tile_id == 1);

        const auto result = fennec::protocol::encode(
            fennec::protocol::TileResult{std::string(kBoardId), 1, fennec::protocol::tile::result::Failed},
            0x41);
        REQUIRE(result.ok());
        CHECK(hex_of(result.value()) ==
              "13007b4100112233445566778899aabbccddeeff010003");
        const auto result_decoded = fennec::protocol::decode(result.value());
        REQUIRE(result_decoded.ok());
        CHECK(std::get<fennec::protocol::TileResult>(result_decoded.value().message).result ==
              fennec::protocol::tile::result::Failed);
    }

    TEST_CASE("TILE_ICON request/normal/error") {
        const auto req = fennec::protocol::encode(
            fennec::protocol::TileIconRequest{std::string(kIconId)}, 0x42);
        REQUIRE(req.ok());
        CHECK(hex_of(req.value()) == "10007c420123456789abcdef0123456789abcdef");

        const auto icon = fennec::protocol::encode(
            fennec::protocol::TileIcon{std::string(kIconId), 8, true, false,
                                   {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A}},
            0x43);
        REQUIRE(icon.ok());
        CHECK(hex_of(icon.value()) ==
              "1d007d430123456789abcdef0123456789abcdef080000000189504e470d0a1a0a");
        const auto decoded = fennec::protocol::decode(icon.value());
        REQUIRE(decoded.ok());
        const auto& i = std::get<fennec::protocol::TileIcon>(decoded.value().message);
        CHECK(i.total == 8);
        CHECK(i.fin);
        CHECK_FALSE(i.error);
        CHECK(i.data.size() == 8);

        const auto error = fennec::protocol::encode(
            fennec::protocol::TileIcon{std::string(kIconId), 0, true, true, {}}, 0x44);
        REQUIRE(error.ok());
        const auto error_decoded = fennec::protocol::decode(error.value());
        REQUIRE(error_decoded.ok());
        CHECK(std::get<fennec::protocol::TileIcon>(error_decoded.value().message).error);
    }

    TEST_CASE("TILE_ICON validation") {
        CHECK_FALSE(fennec::protocol::encode(
                        fennec::protocol::TileIcon{std::string(kIconId), 0, false, true, {}}, 0)
                        .ok());
        CHECK_FALSE(fennec::protocol::encode(
                        fennec::protocol::TileIcon{std::string(kIconId), 1, true, false, {}}, 0)
                        .ok());
        CHECK_FALSE(fennec::protocol::encode(
                        fennec::protocol::TileIcon{
                            std::string(kIconId), 1, true, false,
                            Bytes(fennec::protocol::tile::IconChunkDataBytes + 1, 0x41)},
                        0)
                        .ok());
    }

    TEST_CASE("TILE_SYNC validation") {
        CHECK_FALSE(fennec::protocol::encode(fennec::protocol::TileSync{1, 0, 0, false, {0}}, 0).ok());
        CHECK_FALSE(fennec::protocol::encode(fennec::protocol::TileSync{1, 10, 0, true, Bytes(9)}, 0).ok());
        CHECK_FALSE(fennec::protocol::encode(fennec::protocol::TileSync{1, 10, 5, false, Bytes(5)}, 0).ok());
        CHECK_FALSE(fennec::protocol::encode(
                        fennec::protocol::TileSync{
                            1, 10, 0, false,
                            Bytes(fennec::protocol::tile::SyncChunkDataBytes + 1, 0)},
                        0)
                        .ok());
    }

    TEST_CASE("tile document exact bytes, roundtrip") {
        const auto bytes = fennec::protocol::encode_tile_document(sample_document());
        REQUIRE(bytes.ok());
        CHECK(bytes.value().size() == 121);
        CHECK(hex_of(bytes.value()) ==
              "0200112233445566778899aabbccddeeff0100112233445566778899aabbccddeeff06e58a9ee585ac"
              "040200010000000201d47800ff0123456789abcdef0123456789abcdef06e4bba3e7a081"
              "00000000020000020102b86487ffffeeddccbbaa9988776655443322110009e6b58fe8a788e599a800000000");
        const auto decoded = fennec::protocol::decode_tile_document(bytes.value());
        REQUIRE(decoded.ok());
        const auto& d = decoded.value();
        CHECK(d.default_board_id == kBoardId);
        REQUIRE(d.boards.size() == 1);
        CHECK(d.boards[0].name == "办公");
        CHECK(d.boards[0].columns == 4);
        REQUIRE(d.boards[0].tiles.size() == 2);
        CHECK(d.boards[0].tiles[0].color_argb == 0xFF0078D4u);
        CHECK(d.boards[0].tiles[1].label == "浏览器");
        const auto reencoded = fennec::protocol::encode_tile_document(d);
        REQUIRE(reencoded.ok());
        CHECK(reencoded.value() == bytes.value());
    }

    TEST_CASE("tile document empty and null default") {
        auto bytes = fennec::protocol::encode_tile_document(TileDocument{});
        REQUIRE(bytes.ok());
        CHECK(bytes.value().size() == 18);
        const auto decoded = fennec::protocol::decode_tile_document(bytes.value());
        REQUIRE(decoded.ok());
        CHECK(decoded.value().boards.empty());
        CHECK(decoded.value().default_board_id.empty());
    }

    TEST_CASE("tile document rejects malformed") {
        const auto valid = fennec::protocol::encode_tile_document(sample_document());
        REQUIRE(valid.ok());
        auto truncated = valid.value();
        truncated.pop_back();
        CHECK_FALSE(fennec::protocol::decode_tile_document(truncated).ok());
        auto trailing = valid.value();
        trailing.push_back(0);
        CHECK_FALSE(fennec::protocol::decode_tile_document(trailing).ok());
        auto bad_version = valid.value();
        bad_version[0] = 1;
        CHECK_FALSE(fennec::protocol::decode_tile_document(bad_version).ok());
    }

    TEST_CASE("tile document rejects overlap, duplicate tiles, span overflow") {
        auto overlap = sample_document();
        overlap.boards[0].tiles[1].col = 1;  // overlaps tile 1 (col 0..1)
        CHECK_FALSE(fennec::protocol::encode_tile_document(overlap).ok());
        auto duplicate = sample_document();
        duplicate.boards[0].tiles[1].id = 1;
        CHECK_FALSE(fennec::protocol::encode_tile_document(duplicate).ok());
        auto span = sample_document();
        span.boards[0].tiles[1].col = 3;
        span.boards[0].tiles[1].span_w = 2;
        CHECK_FALSE(fennec::protocol::encode_tile_document(span).ok());
    }

    TEST_CASE("tile document preserves live fields and null icon") {
        auto doc = sample_document();
        doc.boards[0].tiles[0].icon_id.clear();
        doc.boards[0].tiles[0].live_kind = fennec::protocol::tile::live_kind::Stats;
        doc.boards[0].tiles[0].live_style = fennec::protocol::tile::live_style::Progress;
        doc.boards[0].tiles[0].live_flags = 1;
        doc.boards[0].tiles[0].live_aux = 2;
        const auto bytes = fennec::protocol::encode_tile_document(doc);
        REQUIRE(bytes.ok());
        const auto decoded = fennec::protocol::decode_tile_document(bytes.value());
        REQUIRE(decoded.ok());
        const auto& tile = decoded.value().boards[0].tiles[0];
        CHECK(tile.icon_id.empty());
        CHECK(tile.live_kind == fennec::protocol::tile::live_kind::Stats);
        CHECK(tile.live_style == fennec::protocol::tile::live_style::Progress);
        CHECK(tile.live_flags == 1);
        CHECK(tile.live_aux == 2);
    }
}
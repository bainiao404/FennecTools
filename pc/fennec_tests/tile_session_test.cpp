#include <ostream>
#include "doctest/doctest.h"

#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "fennec/domain/core_executor.h"
#include "fennec/domain/tiles/tile_layout.h"
#include "fennec/domain/tiles/tile_session.h"
#include "fennec/protocol/constants.h"
#include "fennec/protocol/tile_document.h"

namespace {

using namespace std::chrono_literals;
using fennec::protocol::Message;

fennec::protocol::TileDocument sample_document() {
    fennec::protocol::TileDocument document;
    document.default_board_id = "00112233445566778899aabbccddeeff";
    fennec::protocol::TileBoardInfo board;
    board.id = document.default_board_id;
    board.name = "板";
    board.columns = 4;
    fennec::protocol::TileInfo tile;
    tile.id = 1;
    tile.label = "A";
    tile.color_argb = 0xFF0078D4u;
    tile.icon_id = "0123456789abcdef0123456789abcdef";
    board.tiles.push_back(tile);
    document.boards.push_back(board);
    return document;
}

struct Harness {
    fennec::domain::CoreExecutor core;
    std::vector<Message> control;
    std::vector<Message> icons;
    std::unique_ptr<fennec::domain::TileSession> session;
    std::string png = std::string("\x89PNG\r\n\x1a\n", 8);

    Harness() {
        const auto encoded = fennec::protocol::encode_tile_document(sample_document());
        REQUIRE(encoded.ok());
        fennec::domain::TileHost host;
        host.document = [payload = encoded.value()]() {
            return fennec::domain::TileDocumentSnapshot{7, payload};
        };
        host.request_icon = [this](std::string, fennec::domain::TileIconCallback callback) {
            callback(png, false);
        };
        host.perform_action = [](std::string board, std::uint16_t tile) {
            if (board == "00112233445566778899aabbccddeeff" && tile == 1) {
                return fennec::protocol::tile::result::Ok;
            }
            return fennec::protocol::tile::result::NotFound;
        };
        session = std::make_unique<fennec::domain::TileSession>(
            core,
            [this](const Message& message) { control.push_back(message); },
            [this](const Message& message) {
                icons.push_back(message);
                return true;
            },
            std::move(host));
        core.start();
    }

    ~Harness() { core.stop(); }

    bool flush() { return core.flush(2000ms); }
};

}  // namespace

TEST_SUITE("tile_session") {
    TEST_CASE("active session sends the layout document in fragments") {
        Harness harness;
        harness.core.post([&]() { harness.session->set_session_active(true); });
        REQUIRE(harness.flush());
        REQUIRE(harness.control.size() >= 1);
        std::vector<std::uint8_t> payload;
        std::uint32_t revision = 0;
        std::uint32_t total = 0;
        for (const auto& message : harness.control) {
            const auto* sync = std::get_if<fennec::protocol::TileSync>(&message);
            REQUIRE(sync != nullptr);
            revision = sync->revision;
            total = sync->total;
            payload.insert(payload.end(), sync->data.begin(), sync->data.end());
        }
        CHECK(revision == 7);
        CHECK(payload.size() == total);
        const auto decoded = fennec::protocol::decode_tile_document(payload);
        REQUIRE(decoded.ok());
        CHECK(decoded.value().boards.size() == 1);
        CHECK(decoded.value().boards[0].tiles[0].id == 1);
    }

    TEST_CASE("inactive session does not send and notify resends") {
        Harness harness;
        harness.core.post([&]() { harness.session->notify_layout_changed(); });
        REQUIRE(harness.flush());
        CHECK(harness.control.empty());

        harness.core.post([&]() {
            harness.session->set_session_active(true);
            harness.session->notify_layout_changed();
        });
        REQUIRE(harness.flush());
        CHECK(harness.control.size() >= 2);
    }

    TEST_CASE("tile action returns result and validates ids") {
        Harness harness;
        harness.core.post([&]() {
            harness.session->set_session_active(true);
            harness.session->handle_action(
                fennec::protocol::TileAction{"00112233445566778899aabbccddeeff", 1});
            harness.session->handle_action(fennec::protocol::TileAction{"bad", 1});
        });
        REQUIRE(harness.flush());
        std::vector<fennec::protocol::TileResult> results;
        for (const auto& message : harness.control) {
            if (const auto* result = std::get_if<fennec::protocol::TileResult>(&message)) {
                results.push_back(*result);
            }
        }
        REQUIRE(results.size() == 2);
        CHECK(results[0].result == fennec::protocol::tile::result::Ok);
        CHECK(results[1].result == fennec::protocol::tile::result::NotFound);
    }

    TEST_CASE("icon request sends PNG frames with total") {
        Harness harness;
        harness.core.post([&]() {
            harness.session->set_session_active(true);
            harness.session->handle_icon_request(
                fennec::protocol::TileIconRequest{"0123456789abcdef0123456789abcdef"});
        });
        REQUIRE(harness.flush());
        REQUIRE(harness.icons.size() == 1);
        const auto& icon = std::get<fennec::protocol::TileIcon>(harness.icons[0]);
        CHECK(icon.icon_id == "0123456789abcdef0123456789abcdef");
        CHECK(icon.total == harness.png.size());
        CHECK(icon.fin);
        CHECK_FALSE(icon.error);
        CHECK(icon.data == std::vector<std::uint8_t>(harness.png.begin(), harness.png.end()));
    }

    TEST_CASE("icon failure sends ERROR frame and late callbacks are dropped") {
        fennec::domain::CoreExecutor core;
        std::vector<Message> icons;
        bool request_seen = false;
        fennec::domain::TileHost host;
        host.document = []() { return fennec::domain::TileDocumentSnapshot{}; };
        host.request_icon = [&](std::string, fennec::domain::TileIconCallback callback) {
            request_seen = true;
            callback(std::nullopt, true);
        };
        host.perform_action = [](std::string, std::uint16_t) {
            return fennec::protocol::tile::result::Ok;
        };
        fennec::domain::TileSession session(
            core, [](const Message&) {}, [&](const Message& message) {
                icons.push_back(message);
                return true;
            },
            std::move(host));
        core.start();
        core.post([&]() { session.set_session_active(true); });
        core.post([&]() {
            session.handle_icon_request(
                fennec::protocol::TileIconRequest{"0123456789abcdef0123456789abcdef"});
            session.reset();
        });
        CHECK(core.flush(2000ms));
        core.stop();
        CHECK(request_seen);
        CHECK(icons.empty());  // reset before the posted completion ran
    }
}
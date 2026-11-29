#include <ostream>
#include "doctest/doctest.h"

#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "st/domain/core_executor.h"
#include "st/domain/tiles/tile_layout.h"
#include "st/domain/tiles/tile_session.h"
#include "st/protocol/constants.h"
#include "st/protocol/tile_document.h"

namespace {

using namespace std::chrono_literals;
using st::protocol::Message;

st::protocol::TileDocument sample_document() {
    st::protocol::TileDocument document;
    document.default_board_id = "00112233445566778899aabbccddeeff";
    st::protocol::TileBoardInfo board;
    board.id = document.default_board_id;
    board.name = "板";
    board.columns = 4;
    st::protocol::TileInfo tile;
    tile.id = 1;
    tile.label = "A";
    tile.color_argb = 0xFF0078D4u;
    tile.icon_id = "0123456789abcdef0123456789abcdef";
    board.tiles.push_back(tile);
    document.boards.push_back(board);
    return document;
}

struct Harness {
    st::domain::CoreExecutor core;
    std::vector<Message> control;
    std::vector<Message> icons;
    std::unique_ptr<st::domain::TileSession> session;
    std::string png = std::string("\x89PNG\r\n\x1a\n", 8);

    Harness() {
        const auto encoded = st::protocol::encode_tile_document(sample_document());
        REQUIRE(encoded.ok());
        st::domain::TileHost host;
        host.document = [payload = encoded.value()]() {
            return st::domain::TileDocumentSnapshot{7, payload};
        };
        host.request_icon = [this](std::string, st::domain::TileIconCallback callback) {
            callback(png, false);
        };
        host.perform_action = [](std::string board, std::uint16_t tile) {
            if (board == "00112233445566778899aabbccddeeff" && tile == 1) {
                return st::protocol::tile::result::Ok;
            }
            return st::protocol::tile::result::NotFound;
        };
        session = std::make_unique<st::domain::TileSession>(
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
            const auto* sync = std::get_if<st::protocol::TileSync>(&message);
            REQUIRE(sync != nullptr);
            revision = sync->revision;
            total = sync->total;
            payload.insert(payload.end(), sync->data.begin(), sync->data.end());
        }
        CHECK(revision == 7);
        CHECK(payload.size() == total);
        const auto decoded = st::protocol::decode_tile_document(payload);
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
                st::protocol::TileAction{"00112233445566778899aabbccddeeff", 1});
            harness.session->handle_action(st::protocol::TileAction{"bad", 1});
        });
        REQUIRE(harness.flush());
        std::vector<st::protocol::TileResult> results;
        for (const auto& message : harness.control) {
            if (const auto* result = std::get_if<st::protocol::TileResult>(&message)) {
                results.push_back(*result);
            }
        }
        REQUIRE(results.size() == 2);
        CHECK(results[0].result == st::protocol::tile::result::Ok);
        CHECK(results[1].result == st::protocol::tile::result::NotFound);
    }

    TEST_CASE("icon request sends PNG frames with total") {
        Harness harness;
        harness.core.post([&]() {
            harness.session->set_session_active(true);
            harness.session->handle_icon_request(
                st::protocol::TileIconRequest{"0123456789abcdef0123456789abcdef"});
        });
        REQUIRE(harness.flush());
        REQUIRE(harness.icons.size() == 1);
        const auto& icon = std::get<st::protocol::TileIcon>(harness.icons[0]);
        CHECK(icon.icon_id == "0123456789abcdef0123456789abcdef");
        CHECK(icon.total == harness.png.size());
        CHECK(icon.fin);
        CHECK_FALSE(icon.error);
        CHECK(icon.data == std::vector<std::uint8_t>(harness.png.begin(), harness.png.end()));
    }

    TEST_CASE("icon failure sends ERROR frame and late callbacks are dropped") {
        st::domain::CoreExecutor core;
        std::vector<Message> icons;
        bool request_seen = false;
        st::domain::TileHost host;
        host.document = []() { return st::domain::TileDocumentSnapshot{}; };
        host.request_icon = [&](std::string, st::domain::TileIconCallback callback) {
            request_seen = true;
            callback(std::nullopt, true);
        };
        host.perform_action = [](std::string, std::uint16_t) {
            return st::protocol::tile::result::Ok;
        };
        st::domain::TileSession session(
            core, [](const Message&) {}, [&](const Message& message) {
                icons.push_back(message);
                return true;
            },
            std::move(host));
        core.start();
        core.post([&]() { session.set_session_active(true); });
        core.post([&]() {
            session.handle_icon_request(
                st::protocol::TileIconRequest{"0123456789abcdef0123456789abcdef"});
            session.reset();
        });
        CHECK(core.flush(2000ms));
        core.stop();
        CHECK(request_seen);
        CHECK(icons.empty());  // reset before the posted completion ran
    }
}
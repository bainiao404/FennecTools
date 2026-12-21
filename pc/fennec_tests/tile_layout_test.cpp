#include <ostream>
#include "doctest/doctest.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include "fennec/domain/tiles/tile_layout.h"
#include "fennec/protocol/tile_document.h"

namespace {

fennec::domain::TileLayout sample_layout() {
    fennec::domain::TileLayout layout;
    fennec::domain::TileBoard board;
    board.id = "00112233445566778899aabbccddeeff";
    board.name = "办公";
    board.columns = 4;
    fennec::domain::TileItem tile;
    tile.id = 1;
    tile.label = "代码";
    tile.color_argb = 0xFF0078D4u;
    tile.row = 0;
    tile.col = 0;
    tile.span_w = 2;
    tile.span_h = 1;
    tile.action.kind = "app";
    tile.action.target = "C:\\Windows\\notepad.exe";
    board.tiles.push_back(tile);
    fennec::domain::TileItem second;
    second.id = 2;
    second.label = "浏览器";
    second.color_argb = 0xFF8764B8u;
    second.row = 0;
    second.col = 2;
    second.span_w = 1;
    second.span_h = 2;
    second.action.kind = "url";
    second.action.target = "https://example.com";
    board.tiles.push_back(second);
    layout.default_board_id = board.id;
    layout.boards.push_back(board);
    return layout;
}

}  // namespace

TEST_SUITE("tile_layout") {
    TEST_CASE("missing tiles.json creates a default free-canvas board") {
        QTemporaryDir dir;
        REQUIRE(dir.isValid());
        const auto path = dir.filePath(QStringLiteral("tiles.json"));
        QString error;
        auto store = fennec::domain::TileLayoutStore::loadOrCreate(path, &error);
        CHECK(error.isEmpty());
        CHECK(QFile::exists(path));
        REQUIRE(store.layout().boards.size() == 1);
        CHECK(store.layout().boards[0].columns == 4);
        CHECK(store.layout().boards[0].tiles.isEmpty());
        CHECK(store.layout().default_board_id == store.layout().boards[0].id);
        CHECK(store.revision() >= 1);
    }

    TEST_CASE("save/load roundtrip preserves absolute positions and fields") {
        QTemporaryDir dir;
        REQUIRE(dir.isValid());
        const auto path = dir.filePath(QStringLiteral("tiles.json"));
        fennec::domain::TileLayoutStore store(path);
        store.set_layout(sample_layout());
        QString error;
        REQUIRE(store.save(&error));
        CHECK(error.isEmpty());
        const auto revision = store.revision();
        CHECK(revision == 1);

        auto loaded = fennec::domain::TileLayoutStore::loadOrCreate(path, &error);
        CHECK(error.isEmpty());
        REQUIRE(loaded.layout().boards.size() == 1);
        const auto& board = loaded.layout().boards[0];
        CHECK(board.id == "00112233445566778899aabbccddeeff");
        CHECK(board.name == "办公");
        REQUIRE(board.tiles.size() == 2);
        CHECK(board.tiles[0].label == "代码");
        CHECK(board.tiles[0].row == 0);
        CHECK(board.tiles[0].col == 0);
        CHECK(board.tiles[0].span_w == 2);
        CHECK(board.tiles[0].action.kind == "app");
        CHECK(board.tiles[0].action.target == "C:\\Windows\\notepad.exe");
        CHECK(board.tiles[1].row == 0);
        CHECK(board.tiles[1].col == 2);
        CHECK(board.tiles[1].span_h == 2);
        CHECK(board.tiles[1].action.kind == "url");
    }

    TEST_CASE("draft save writes without bumping published revision") {
        QTemporaryDir dir;
        REQUIRE(dir.isValid());
        const auto path = dir.filePath(QStringLiteral("tiles.json"));
        fennec::domain::TileLayoutStore store(path);
        store.set_layout(sample_layout());
        QString error;
        REQUIRE(store.save(&error));
        CHECK(store.revision() == 1);

        auto draft = store.layout();
        draft.boards[0].tiles[0].label = "草稿标题";
        store.set_layout(draft);
        REQUIRE(store.save_draft(&error));
        CHECK(store.revision() == 1);

        auto loaded = fennec::domain::TileLayoutStore::loadOrCreate(path, &error);
        REQUIRE(loaded.layout().boards.size() == 1);
        CHECK(loaded.layout().boards[0].tiles[0].label == "草稿标题");
        CHECK(loaded.revision() == 1);
    }

    TEST_CASE("document carries flat tiles with absolute cells and no action targets") {
        auto layout = sample_layout();
        const auto document = fennec::domain::build_tile_document(layout);
        REQUIRE(document.boards.size() == 1);
        const auto& tiles = document.boards[0].tiles;
        REQUIRE(tiles.size() == 2);
        CHECK(tiles[0].row == 0);
        CHECK(tiles[0].col == 0);
        CHECK(tiles[1].row == 0);
        CHECK(tiles[1].col == 2);
        CHECK(tiles[0].icon_id.size() == 32);
        CHECK(tiles[0].icon_id != std::string(32, '0'));
        CHECK(tiles[0].live_kind == 0);

        const auto encoded = fennec::protocol::encode_tile_document(document);
        REQUIRE(encoded.ok());
        const std::string haystack(encoded.value().begin(), encoded.value().end());
        CHECK(haystack.find("notepad.exe") == std::string::npos);
        CHECK(haystack.find("example.com") == std::string::npos);
    }

    TEST_CASE("custom gaps are preserved and only overlaps are repaired") {
        auto layout = sample_layout();
        layout.boards[0].tiles[0].row = 2;
        layout.boards[0].tiles[0].col = 3;
        layout.boards[0].tiles[0].span_w = 1;
        layout.boards[0].tiles[1].row = 5;
        layout.boards[0].tiles[1].col = 0;
        fennec::domain::normalize_tile_layout(layout);
        CHECK(layout.boards[0].tiles[0].row == 2);
        CHECK(layout.boards[0].tiles[0].col == 3);
        CHECK(layout.boards[0].tiles[1].row == 5);
        CHECK(layout.boards[0].tiles[1].col == 0);

        // 第 2 块移到 (0,0) 与第 1 块（1×1 @ 2,3 不重叠）无关；直接制造重叠：
        layout.boards[0].tiles[0].row = 0;
        layout.boards[0].tiles[0].col = 0;
        layout.boards[0].tiles[0].span_w = 2;
        layout.boards[0].tiles[1].row = 0;
        layout.boards[0].tiles[1].col = 0;
        layout.boards[0].tiles[1].span_w = 1;
        layout.boards[0].tiles[1].span_h = 1;
        fennec::domain::normalize_tile_layout(layout);
        CHECK(layout.boards[0].tiles[0].row == 0);
        CHECK(layout.boards[0].tiles[0].col == 0);
        CHECK(layout.boards[0].tiles[1].row == 0);
        CHECK(layout.boards[0].tiles[1].col == 2);
    }

    TEST_CASE("grid helpers respect spans, bounds and occupied cells") {
        auto layout = sample_layout();
        const auto& board = layout.boards[0];
        CHECK(fennec::domain::tile_area_free(board, 0, 3, 1, 1));
        CHECK_FALSE(fennec::domain::tile_area_free(board, 0, 0, 1, 1));
        CHECK_FALSE(fennec::domain::tile_area_free(board, 0, 3, 2, 1));  // col+span > columns
        CHECK_FALSE(fennec::domain::tile_area_free(board, 63, 0, 1, 2)); // row+span > MaxRow
        CHECK(fennec::domain::tile_area_free(board, 0, 0, 2, 1, 1));     // ignore self
        const auto slot = fennec::domain::first_free_slot(board, 1, 1);
        CHECK(slot == QPoint(3, 0));
        CHECK(fennec::domain::first_free_slot(board, 3, 2) == QPoint(0, 2));
    }

    TEST_CASE("move_tile_to accepts free cells and rejects occupied/out-of-bounds") {
        auto layout = sample_layout();
        auto& board = layout.boards[0];
        CHECK(fennec::domain::move_tile_to(board, 1, 3, 0));
        CHECK(board.tiles[0].row == 3);
        CHECK(board.tiles[0].col == 0);
        CHECK_FALSE(fennec::domain::move_tile_to(board, 1, 0, 2));  // 与 tile2 重叠
        CHECK_FALSE(fennec::domain::move_tile_to(board, 1, 0, 3));  // 2×1 越界
        CHECK_FALSE(fennec::domain::move_tile_to(board, 99, 0, 0)); // 不存在
        CHECK(board.tiles[0].row == 3);
        CHECK(board.tiles[0].col == 0);
    }

    TEST_CASE("normalization fixes duplicate ids, spans, colors and default board") {
        auto layout = sample_layout();
        layout.boards[0].tiles[1].id = 1;
        layout.boards[0].tiles[1].span_w = 9;
        layout.boards[0].tiles[1].color_argb = 0x00112233u;
        layout.default_board_id = "ffffffffffffffffffffffffffffffff";
        fennec::domain::normalize_tile_layout(layout);
        CHECK(layout.boards[0].tiles[1].id == 2);
        CHECK(layout.boards[0].tiles[1].span_w <= 3);
        CHECK((layout.boards[0].tiles[1].color_argb >> 24) == 0xFF);
        CHECK(layout.default_board_id == layout.boards[0].id);
    }

    TEST_CASE("unknown keys are preserved and legacy groups are dropped on save") {
        QTemporaryDir dir;
        REQUIRE(dir.isValid());
        const auto path = dir.filePath(QStringLiteral("tiles.json"));
        QFile file(path);
        REQUIRE(file.open(QIODevice::WriteOnly));
        const QByteArray json = R"({
            "version": 2,
            "revision": 0,
            "futureTop": 7,
            "boards": [{
                "id": "00112233445566778899aabbccddeeff",
                "name": "板",
                "columns": 4,
                "futureBoard": "keep",
                "groups": [{"title": "旧分组", "tiles": []}],
                "tiles": [{
                    "id": 1, "label": "A", "row": 2, "col": 3, "futureTile": 42,
                    "action": {"kind": "none", "target": "", "futureAction": 1},
                    "live": {"kind": "none", "style": "icon"}
                }]
            }]
        })";
        file.write(json);
        file.close();
        QString error;
        auto store = fennec::domain::TileLayoutStore::loadOrCreate(path, &error);
        CHECK(error.isEmpty());
        REQUIRE(store.save(&error));
        CHECK(error.isEmpty());
        REQUIRE(file.open(QIODevice::ReadOnly));
        const auto saved = QJsonDocument::fromJson(file.readAll()).object();
        CHECK(saved.value(QStringLiteral("version")).toInt() == 2);
        CHECK(saved.value(QStringLiteral("futureTop")).toInt() == 7);
        const auto board = saved.value(QStringLiteral("boards")).toArray()[0].toObject();
        CHECK(board.value(QStringLiteral("futureBoard")).toString() == "keep");
        CHECK_FALSE(board.contains(QStringLiteral("groups")));
        const auto tile = board.value(QStringLiteral("tiles")).toArray()[0].toObject();
        CHECK(tile.value(QStringLiteral("futureTile")).toInt() == 42);
        CHECK(tile.value(QStringLiteral("row")).toInt() == 2);
        CHECK(tile.value(QStringLiteral("col")).toInt() == 3);
        CHECK(tile.value(QStringLiteral("action")).toObject().value(QStringLiteral("futureAction")).toInt() == 1);
    }

    TEST_CASE("icon id is stable MD5 of the source") {
        auto layout = sample_layout();
        const auto& tile = layout.boards[0].tiles[0];
        const auto source = fennec::domain::tile_icon_source(tile);
        const auto id = fennec::domain::tile_icon_id(tile);
        CHECK(source == "app:c:\\windows\\notepad.exe");
        CHECK(id.size() == 32);
        CHECK(fennec::domain::tile_icon_id(tile) == id);
        auto second = tile;
        second.icon = "asset:logo.png";
        CHECK(fennec::domain::tile_icon_source(second) == "asset:logo.png");
        CHECK(fennec::domain::tile_icon_id(second) != id);
    }
}
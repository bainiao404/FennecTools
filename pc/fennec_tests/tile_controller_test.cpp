#include "doctest/doctest.h"

#include <QString>
#include <QTemporaryDir>

#include "fennec/host/tiles/tile_controller.h"

TEST_CASE("tile controller: persists layout and rebuilds document snapshot") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    fennec::host::TileController controller(dir.path());
    int changed = 0;
    QObject::connect(&controller, &fennec::host::TileController::changed,
                     [&changed]() { ++changed; });

    CHECK(controller.tilesPath().endsWith(QStringLiteral("tiles.json")));
    CHECK(controller.tileIconPreviewAvailable());
    const auto layout = controller.tileLayout();
    REQUIRE(!layout.boards.isEmpty());

    const auto before = controller.makeHost().document();
    CHECK(!before.payload.empty());
    CHECK(before.revision == controller.tileRevision());

    QString error;
    CHECK(controller.saveTileLayout(layout, &error));
    CHECK(error.isEmpty());
    CHECK(changed == 1);
    const auto after = controller.makeHost().document();
    CHECK(!after.payload.empty());
    CHECK(after.revision == controller.tileRevision());
}
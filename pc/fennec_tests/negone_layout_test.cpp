#include "doctest/doctest.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include "negone_layout.h"

using fennec::negone::NegoneLayout;
using fennec::negone::NegoneLayoutStore;
using fennec::negone::WidgetLayout;

TEST_CASE("negone layout: defaults are valid and use four columns") {
    auto layout = NegoneLayout::defaults();
    REQUIRE(layout.pages.size() == 1);
    CHECK(layout.active_page == 0);
    CHECK(layout.pages.front().items.size() == 4);
    for (const auto& item : layout.pages.front().items) {
        CHECK(item.x >= 0);
        CHECK(item.x + item.w <= layout.columns);
        CHECK(NegoneLayout::valid_size(item.w, item.h));
    }
    CHECK(layout.area_free(0, 0, 0, 1, 1, layout.pages.front().items.front().id));
    CHECK_FALSE(layout.area_free(0, 0, 0, 2, 1));
}

TEST_CASE("negone layout: add finds free slots in row-major order") {
    NegoneLayout layout;
    layout.pages.push_back({});
    QString id;
    int x = -1;
    int y = -1;
    REQUIRE(layout.add_item(0, QStringLiteral("clock"), 2, 1, {}, &id, &x, &y));
    CHECK(x == 0);
    CHECK(y == 0);
    CHECK_FALSE(id.isEmpty());
    REQUIRE(layout.add_item(0, QStringLiteral("note"), 2, 1, {}, &id, &x, &y));
    CHECK(x == 2);
    CHECK(y == 0);
    REQUIRE(layout.add_item(0, QStringLiteral("todo"), 2, 2, {}, &id, &x, &y));
    CHECK(x == 0);
    CHECK(y == 1);
    REQUIRE(layout.add_item(0, QStringLiteral("system"), 4, 1, {}, &id, &x, &y));
    CHECK(x == 0);
    CHECK(y == 3);
    CHECK_FALSE(layout.add_item(0, QStringLiteral("bad"), 0, 1, {}, &id));
}

TEST_CASE("negone layout: move and resize validate bounds and collisions") {
    NegoneLayout layout;
    layout.pages.push_back({});
    QString a;
    QString b;
    REQUIRE(layout.add_item(0, QStringLiteral("clock"), 2, 1, {}, &a));
    REQUIRE(layout.add_item(0, QStringLiteral("note"), 2, 1, {}, &b));
    auto* second = layout.find_item(b);
    REQUIRE(second != nullptr);
    CHECK(second->x == 2);
    CHECK(second->y == 0);

    QString error;
    CHECK_FALSE(layout.move_item(0, b, 1, 0, &error));  // overlaps clock
    CHECK(error.contains(QStringLiteral("不可用")));
    REQUIRE(layout.move_item(0, b, 0, 1, &error));  // below clock
    CHECK(layout.find_item(b)->x == 0);
    CHECK(layout.find_item(b)->y == 1);
    CHECK_FALSE(layout.move_item(1, b, 0, 0, &error));  // wrong page

    REQUIRE(layout.resize_item(0, a, 4, 1, &error));  // clock becomes full row; note is y=1
    CHECK(layout.find_item(a)->w == 4);
    CHECK_FALSE(layout.resize_item(0, a, 4, 2, &error));  // overlaps note
    CHECK(layout.resize_item(0, a, 2, 1, &error));

    CHECK(NegoneLayout::valid_size(4, 6));  // a taller clipboard is allowed
    CHECK_FALSE(NegoneLayout::valid_size(4, 7));
    REQUIRE(layout.resize_item(0, b, 2, 6, &error));
    CHECK(layout.find_item(b)->h == 6);
}

TEST_CASE("negone layout: pages are capped at three and cannot be emptied") {
    NegoneLayout layout;
    layout.pages.push_back({});
    REQUIRE(layout.add_page());
    REQUIRE(layout.add_page());
    CHECK_FALSE(layout.add_page());
    CHECK(layout.pages.size() == 3);
    CHECK(layout.remove_page(2));
    CHECK(layout.pages.size() == 2);
    CHECK(layout.remove_page(0));
    CHECK_FALSE(layout.remove_page(0));
    CHECK(layout.pages.size() == 1);
}

TEST_CASE("negone layout: JSON round trip preserves unknown fields and drops overlap") {
    NegoneLayout layout;
    layout.pages.push_back({});
    QString id;
    REQUIRE(layout.add_item(0, QStringLiteral("clock"), 2, 1, {}, &id));
    auto* item = layout.find_item(id);
    REQUIRE(item != nullptr);
    item->raw[QStringLiteral("futureField")] = 42;
    layout.pages.front().raw[QStringLiteral("pageExtra")] = QStringLiteral("keep");
    layout.raw()[QStringLiteral("topExtra")] = QStringLiteral("keep");

    auto object = layout.to_json();
    CHECK(object.value(QStringLiteral("topExtra")).toString() == QStringLiteral("keep"));
    CHECK(object.value(QStringLiteral("pages"))
              .toArray()
              .at(0)
              .toObject()
              .value(QStringLiteral("pageExtra"))
              .toString() == QStringLiteral("keep"));
    CHECK(object.value(QStringLiteral("pages"))
              .toArray()
              .at(0)
              .toObject()
              .value(QStringLiteral("items"))
              .toArray()
              .at(0)
              .toObject()
              .value(QStringLiteral("futureField"))
              .toInt() == 42);

    // A second overlapping item is dropped, but a future/unknown type is kept.
    auto page = object.value(QStringLiteral("pages")).toArray().at(0).toObject();
    auto items = page.value(QStringLiteral("items")).toArray();
    QJsonObject overlap = items.at(0).toObject();
    overlap[QStringLiteral("id")] = QStringLiteral("overlap");
    items.append(overlap);
    QJsonObject future{
        {QStringLiteral("id"), QStringLiteral("future")},
        {QStringLiteral("type"), QStringLiteral("future.widget")},
        {QStringLiteral("x"), 2},
        {QStringLiteral("y"), 0},
        {QStringLiteral("w"), 1},
        {QStringLiteral("h"), 1},
    };
    items.append(future);
    page[QStringLiteral("items")] = items;
    object[QStringLiteral("pages")] = QJsonArray{page};

    NegoneLayout parsed;
    QString error;
    REQUIRE(parsed.from_json(object, &error));
    REQUIRE(parsed.pages.size() == 1);
    const auto& parsed_items = parsed.pages.front().items;
    REQUIRE(parsed_items.size() == 2);
    CHECK(parsed_items.at(0).raw.value(QStringLiteral("futureField")).toInt() == 42);
    CHECK(parsed_items.at(1).type == QStringLiteral("future.widget"));
}

TEST_CASE("negone layout: folder label and items survive store round trip") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString path = QDir(dir.path()).filePath(QStringLiteral("layout.json"));
    NegoneLayoutStore store(path);
    QString error;
    REQUIRE(store.load(&error));
    store.data().pages.front().items.clear();

    QJsonObject config{
        {QStringLiteral("label"), QStringLiteral("工作")},
        {QStringLiteral("futureKey"), QStringLiteral("keep")},
        {QStringLiteral("items"),
         QJsonArray{
             QJsonObject{{QStringLiteral("path"), QStringLiteral("C:/A")}},
             QJsonObject{{QStringLiteral("path"), QStringLiteral("C:/B")},
                         {QStringLiteral("label"), QStringLiteral("B")}},
         }},
    };
    QString id;
    REQUIRE(store.data().add_item(0, QStringLiteral("folder"), 2, 1, config, &id));
    REQUIRE(store.save(&error));

    NegoneLayoutStore second(path);
    REQUIRE(second.load(&error));
    const auto* item = second.data().find_item(id);
    REQUIRE(item != nullptr);
    CHECK(item->config.value(QStringLiteral("label")).toString() ==
          QStringLiteral("工作"));
    CHECK(item->config.value(QStringLiteral("futureKey")).toString() ==
          QStringLiteral("keep"));
    REQUIRE(item->config.value(QStringLiteral("items")).toArray().size() == 2);
}

TEST_CASE("negone layout: store creates defaults and round trips") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString path = QDir(dir.path()).filePath(QStringLiteral("layout.json"));
    NegoneLayoutStore store(path);
    QString error;
    REQUIRE(store.load(&error));
    CHECK(store.data().pages.front().items.size() == 4);
    CHECK_FALSE(QFile::exists(path));

    QString id;
    store.data().pages.front().items.clear();
    REQUIRE(store.data().add_item(0, QStringLiteral("clock"), 2, 1, {}, &id));
    REQUIRE(store.save(&error));
    CHECK(QFile::exists(path));

    NegoneLayoutStore second(path);
    REQUIRE(second.load(&error));
    REQUIRE(second.data().pages.front().items.size() == 1);
    CHECK(second.data().pages.front().items.front().type == QStringLiteral("clock"));
}

TEST_CASE("negone layout: move item across pages") {
    NegoneLayout layout;
    layout.pages.push_back({});
    REQUIRE(layout.add_page());
    QString id;
    REQUIRE(layout.add_item(0, QStringLiteral("shortcut"), 1, 1, {}, &id));
    REQUIRE(layout.move_item_to_page(0, 1, id, 2, 1));
    CHECK(layout.pages.at(0).items.isEmpty());
    REQUIRE(layout.pages.at(1).items.size() == 1);
    CHECK(layout.pages.at(1).items.front().x == 2);
    CHECK(layout.pages.at(1).items.front().y == 1);
    CHECK_FALSE(layout.move_item_to_page(0, 1, id, 0, 0));
}

TEST_CASE("negone layout: find item at cell") {
    NegoneLayout layout;
    layout.pages.push_back({});
    QString id;
    int x = -1;
    int y = -1;
    REQUIRE(layout.add_item(0, QStringLiteral("shortcut"), 1, 1, {}, &id, &x, &y));
    auto* found = layout.find_item_at(0, x, y);
    REQUIRE(found != nullptr);
    CHECK(found->id == id);
    CHECK(layout.find_item_at(0, x, y, id) == nullptr);
    CHECK(layout.find_item_at(0, x + 1, y) == nullptr);
}

TEST_CASE("negone layout: corrupt store is backed up") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString path = QDir(dir.path()).filePath(QStringLiteral("layout.json"));
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write("{bad");
    file.close();

    NegoneLayoutStore store(path);
    QString error;
    CHECK_FALSE(store.load(&error));
    CHECK(error.contains(QStringLiteral("解析失败")));
    CHECK(QFile::exists(path + QStringLiteral(".bak")));
    CHECK(store.data().pages.front().items.size() == 4);
}
TEST_CASE("negone layout: panel width maps to 4..12 columns") {
    CHECK(NegoneLayout::columns_for_width(360) == 4);
    CHECK(NegoneLayout::columns_for_width(500) == 4);
    CHECK(NegoneLayout::columns_for_width(501) == 5);
    CHECK(NegoneLayout::columns_for_width(593) == 5);
    CHECK(NegoneLayout::columns_for_width(594) == 6);
    CHECK(NegoneLayout::columns_for_width(686) == 6);
    CHECK(NegoneLayout::columns_for_width(687) == 7);
    CHECK(NegoneLayout::columns_for_width(1151) == 11);
    CHECK(NegoneLayout::columns_for_width(1152) == 12);
    CHECK(NegoneLayout::columns_for_width(1200) == 12);
    CHECK(NegoneLayout::columns_for_width(2000) == 12);
}

TEST_CASE("negone layout: minimum width is inverse of density") {
    CHECK(NegoneLayout::minimum_width_for_columns(4) == 360);
    for (int columns = 5; columns <= NegoneLayout::kMaxColumns; ++columns) {
        const int width = NegoneLayout::minimum_width_for_columns(columns);
        CHECK(NegoneLayout::columns_for_width(width) == columns);
        CHECK(NegoneLayout::columns_for_width(width - 1) == columns - 1);
    }
}

TEST_CASE("negone layout: required columns considers every page") {
    NegoneLayout layout;
    layout.pages.push_back({});
    layout.columns = 6;
    WidgetLayout high;
    high.id = QStringLiteral("high");
    high.type = QStringLiteral("shortcut");
    high.x = 5;
    high.y = 0;
    high.w = 1;
    high.h = 1;
    REQUIRE(layout.add_item_at(0, high));
    CHECK(layout.required_columns() == 6);
    CHECK(layout.area_free(0, 0, 0, 1, 1));
    CHECK_FALSE(layout.area_free(0, 5, 0, 1, 1));

    layout.pages.push_back({});
    WidgetLayout other;
    other.id = QStringLiteral("other");
    other.type = QStringLiteral("shortcut");
    other.x = 3;
    other.y = 0;
    other.w = 1;
    other.h = 1;
    REQUIRE(layout.add_item_at(1, other));
    CHECK(layout.required_columns() == 6);
    REQUIRE(layout.remove_item(0, QStringLiteral("high")));
    CHECK(layout.required_columns() == 4);

    NegoneLayout narrow;
    narrow.pages.push_back({});
    narrow.columns = 4;
    WidgetLayout out_of_range = high;
    CHECK_FALSE(narrow.add_item_at(0, out_of_range));
}

TEST_CASE("negone layout: columns persist and high-column items load") {
    const QJsonObject item{{QStringLiteral("id"), QStringLiteral("wide")},
                           {QStringLiteral("type"), QStringLiteral("shortcut")},
                           {QStringLiteral("x"), 5},
                           {QStringLiteral("y"), 0},
                           {QStringLiteral("w"), 1},
                           {QStringLiteral("h"), 1}};
    const QJsonArray items{item};
    const QJsonObject page{{QStringLiteral("items"), items}};
    const QJsonArray pages{page};
    const QJsonObject root{{QStringLiteral("version"), 1},
                           {QStringLiteral("columns"), 6},
                           {QStringLiteral("activePage"), 0},
                           {QStringLiteral("pages"), pages}};
    NegoneLayout layout;
    QString error;
    REQUIRE(layout.from_json(root, &error));
    CHECK(layout.columns == 6);
    REQUIRE(layout.pages.front().items.size() == 1);
    CHECK(layout.pages.front().items.front().x == 5);
    CHECK(layout.to_json().value(QStringLiteral("columns")).toInt() == 6);

    NegoneLayout old;
    REQUIRE(old.from_json(QJsonObject{{QStringLiteral("version"), 1},
                                      {QStringLiteral("pages"), QJsonArray{}}}));
    CHECK(old.columns == 4);
}

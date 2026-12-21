#include "doctest/doctest.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include "negone_settings.h"

using fennec::negone::NegoneSettingsStore;

namespace {

void write_json(const QString& path, const QJsonObject& object) {
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write(QJsonDocument(object).toJson(QJsonDocument::Indented));
}

QJsonObject read_json(const QString& path) {
    QFile file(path);
    REQUIRE(file.open(QIODevice::ReadOnly));
    return QJsonDocument::fromJson(file.readAll()).object();
}

}  // namespace

TEST_CASE("negone settings: background defaults when file is missing") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    NegoneSettingsStore store(dir.filePath(QStringLiteral("settings.json")));
    REQUIRE(store.load());
    CHECK(store.data().background.isEmpty());
    CHECK(store.data().background_fit == QStringLiteral("cover"));
    CHECK(store.data().background_dim == 35);
    CHECK(store.data().background_blur == 0);
    CHECK(store.data().background_edge_fade == 92);
    CHECK_FALSE(store.data().tile_glass);
    CHECK(store.data().tile_glass_opacity == 60);
    CHECK(store.data().site_icons);
}

TEST_CASE("negone settings: background values load and clamp") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("settings.json"));
    write_json(path,
               QJsonObject{{QStringLiteral("version"), 1},
                           {QStringLiteral("background"), QStringLiteral("C:/pics/bg.png")},
                           {QStringLiteral("backgroundFit"), QStringLiteral("stretch")},
                           {QStringLiteral("backgroundDim"), 200},
                           {QStringLiteral("backgroundBlur"), 99},
                           {QStringLiteral("backgroundEdgeFade"), 150},
                           {QStringLiteral("tileGlass"), true},
                           {QStringLiteral("tileGlassOpacity"), 500},
                           {QStringLiteral("siteIcons"), false},
                           {QStringLiteral("width"), 5000}});
    NegoneSettingsStore store(path);
    REQUIRE(store.load());
    CHECK(store.data().background == QStringLiteral("C:/pics/bg.png"));
    CHECK(store.data().background_fit == QStringLiteral("stretch"));
    CHECK(store.data().background_dim == 80);
    CHECK(store.data().background_blur == 30);
    CHECK(store.data().background_edge_fade == 100);
    CHECK(store.data().tile_glass);
    CHECK(store.data().tile_glass_opacity == 100);
    CHECK_FALSE(store.data().site_icons);
    CHECK(store.data().width == 1200);
}

TEST_CASE("negone settings: invalid fit falls back and save round-trips") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("settings.json"));
    write_json(path,
               QJsonObject{{QStringLiteral("version"), 1},
                           {QStringLiteral("backgroundFit"), QStringLiteral("zoom")},
                           {QStringLiteral("backgroundDim"), -5},
                           {QStringLiteral("futureKey"), 42}});
    NegoneSettingsStore store(path);
    REQUIRE(store.load());
    CHECK(store.data().background_fit == QStringLiteral("cover"));
    CHECK(store.data().background_dim == 0);

    store.data().background = QStringLiteral("D:/wallpapers/aurora.webp");
    store.data().background_fit = QStringLiteral("contain");
    store.data().background_dim = 40;
    store.data().background_blur = 12;
    store.data().background_edge_fade = 70;
    store.data().tile_glass = true;
    store.data().tile_glass_opacity = 70;
    store.data().site_icons = false;
    QString error;
    REQUIRE(store.save(&error));
    CHECK(error.isEmpty());

    const QJsonObject saved = read_json(path);
    CHECK(saved.value(QStringLiteral("background")).toString() ==
          QStringLiteral("D:/wallpapers/aurora.webp"));
    CHECK(saved.value(QStringLiteral("backgroundFit")).toString() ==
          QStringLiteral("contain"));
    CHECK(saved.value(QStringLiteral("backgroundDim")).toInt() == 40);
    CHECK(saved.value(QStringLiteral("backgroundBlur")).toInt() == 12);
    CHECK(saved.value(QStringLiteral("backgroundEdgeFade")).toInt() == 70);
    CHECK(saved.value(QStringLiteral("tileGlass")).toBool());
    CHECK(saved.value(QStringLiteral("tileGlassOpacity")).toInt() == 70);
    CHECK_FALSE(saved.value(QStringLiteral("siteIcons")).toBool(true));
    CHECK(saved.value(QStringLiteral("futureKey")).toInt() == 42);
}
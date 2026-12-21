#include "doctest/doctest.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include "fennec/domain/config/app_paths.h"
#include "fennec/domain/config/hotkey_map.h"

using fennec::domain::HotkeyMap;
using fennec::domain::hotkey_preset::Esc;
using fennec::domain::hotkey_preset::F5;
using fennec::domain::hotkey_preset::VolumeDown;
using fennec::domain::hotkey_preset::VolumeUp;
using fennec::domain::hotkey_preset::WinD;

TEST_CASE("hotkey map: defaults cover the M2 preset set") {
    auto map = HotkeyMap::loadOrCreate(QString());
    REQUIRE(map.size() == 11);

    const auto* up = map.find(VolumeUp);
    REQUIRE(up != nullptr);
    CHECK(up->vk == 0xAF);
    CHECK(up->mods == 0);
    CHECK(up->hold_ms == 30);

    const auto* down = map.find(VolumeDown);
    REQUIRE(down != nullptr);
    CHECK(down->vk == 0xB0);

    const auto* wind = map.find(WinD);
    REQUIRE(wind != nullptr);
    CHECK(wind->vk == 0x44);
    CHECK(wind->mods == 0x08);
    CHECK(map.find(Esc)->vk == 0x1B);
    CHECK(map.find(F5)->vk == 0x74);
    CHECK(map.find(0x7777) == nullptr);
}

TEST_CASE("hotkey map: missing file is created with defaults on disk") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const auto path = QDir(dir.path()).filePath(QStringLiteral("hotkeys.json"));
    REQUIRE(!QFile::exists(path));

    QString error;
    const auto map = HotkeyMap::loadOrCreate(path, &error);
    CHECK(error.isEmpty());
    CHECK(map.size() == 11);
    CHECK(QFile::exists(path));

    // The generated file must be loadable and semantically identical.
    QString reload_error;
    const auto reloaded = HotkeyMap::loadOrCreate(path, &reload_error);
    CHECK(reload_error.isEmpty());
    CHECK(reloaded.size() == 11);
    CHECK(reloaded.find(VolumeUp)->vk == 0xAF);

    QFile file(path);
    REQUIRE(file.open(QIODevice::ReadOnly));
    const auto json = file.readAll();
    CHECK(json.contains("\"presets\""));
    CHECK(json.contains("\"holdMs\""));
}

TEST_CASE("hotkey map: user file overrides preset fields") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const auto path = QDir(dir.path()).filePath(QStringLiteral("hotkeys.json"));
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write(R"({"version":1,"presets":{
        "0001":{"name":"X","vk":123,"mods":1,"holdMs":42},
        "000B":{"name":"WinD","vk":68,"mods":8}
    }})");
    file.close();

    QString error;
    const auto map = HotkeyMap::loadOrCreate(path, &error);
    CHECK(error.isEmpty());
    REQUIRE(map.size() == 2);
    const auto* up = map.find(VolumeUp);
    REQUIRE(up != nullptr);
    CHECK(up->name == "X");
    CHECK(up->vk == 123);
    CHECK(up->mods == 1);
    CHECK(up->hold_ms == 42);
    const auto* wind = map.find(WinD);
    REQUIRE(wind != nullptr);
    CHECK(wind->hold_ms == 30);  // default when missing
}

TEST_CASE("hotkey map: invalid JSON or empty preset set falls back to defaults") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const auto path = QDir(dir.path()).filePath(QStringLiteral("hotkeys.json"));
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write("{not json");
    file.close();

    QString error;
    const auto map = HotkeyMap::loadOrCreate(path, &error);
    CHECK(!error.isEmpty());
    CHECK(map.size() == 11);

    QFile empty(path);
    REQUIRE(empty.open(QIODevice::WriteOnly | QIODevice::Truncate));
    empty.write(R"({"version":1,"presets":{}})");
    empty.close();

    QString empty_error;
    const auto fallback = HotkeyMap::loadOrCreate(path, &empty_error);
    CHECK(!empty_error.isEmpty());
    CHECK(fallback.size() == 11);
}

TEST_CASE("config paths: default dir is under LocalAppData/FennecTools/Agent") {
    const auto dir = fennec::domain::defaultConfigDir();
    CHECK(dir.contains(QStringLiteral("FennecTools")));
    CHECK(dir.endsWith(QStringLiteral("Agent")));

    QTemporaryDir explicit_dir;
    REQUIRE(explicit_dir.isValid());
    QString error;
    const auto resolved =
        fennec::domain::resolveConfigDir(QDir(explicit_dir.path()).filePath("nested"), &error);
    CHECK(error.isEmpty());
    CHECK(QDir(resolved).exists());
}
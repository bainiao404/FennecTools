#include "doctest/doctest.h"

#include <QDir>
#include <QFile>
#include <QJsonObject>
#include <QTemporaryDir>

#include "widget_package_state.h"

using fennec::negone::WidgetPackageState;
using fennec::negone::WidgetPackageStateStore;

TEST_CASE("widget package state: round trip preserves fields and unknown keys") {
    QTemporaryDir temp;
    REQUIRE(temp.isValid());
    const QString path = QDir(temp.path()).filePath(QStringLiteral("widgets.json"));
    {
        WidgetPackageStateStore store(path);
        QString error;
        REQUIRE(store.load(&error));
        CHECK(store.all().isEmpty());
        WidgetPackageState state;
        state.id = QStringLiteral("com.example.demo");
        state.version = QStringLiteral("1.0.0");
        state.enabled = true;
        state.trusted = true;
        state.permissions = {QStringLiteral("host.query.device.status")};
        state.roots = {QStringLiteral("C:/data")};
        state.raw = QJsonObject{{QStringLiteral("custom"), 7}};
        store.upsert(state);
        REQUIRE(store.save(&error));
    }
    WidgetPackageStateStore reloaded(path);
    QString error;
    REQUIRE(reloaded.load(&error));
    REQUIRE(reloaded.all().size() == 1);
    const auto* state = reloaded.find(QStringLiteral("com.example.demo"));
    REQUIRE(state != nullptr);
    CHECK(state->enabled);
    CHECK(state->trusted);
    CHECK(state->version == QStringLiteral("1.0.0"));
    CHECK(state->permissions == QStringList{QStringLiteral("host.query.device.status")});
    CHECK(state->roots == QStringList{QStringLiteral("C:/data")});
    CHECK(state->raw.value(QStringLiteral("custom")).toInt() == 7);

    WidgetPackageState updated = *state;
    updated.enabled = false;
    WidgetPackageStateStore mutable_store(path);
    REQUIRE(mutable_store.load(&error));
    mutable_store.upsert(updated);
    REQUIRE(mutable_store.save(&error));
    mutable_store.remove(QStringLiteral("com.example.demo"));
    REQUIRE(mutable_store.save(&error));
    const auto after = mutable_store.all();
    CHECK(after.isEmpty());
}

TEST_CASE("widget package state: malformed file reports error and empty state") {
    QTemporaryDir temp;
    REQUIRE(temp.isValid());
    const QString path = QDir(temp.path()).filePath(QStringLiteral("widgets.json"));
    QFile file(path);
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write("{ not json");
    file.close();
    WidgetPackageStateStore store(path);
    QString error;
    CHECK_FALSE(store.load(&error));
    CHECK_FALSE(error.isEmpty());
    CHECK(store.all().isEmpty());
}
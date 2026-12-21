#include "doctest/doctest.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QSize>

#include "widget_catalog.h"
#include "widget_descriptor_store.h"

using fennec::negone::WidgetCatalog;
using fennec::negone::WidgetDescriptor;
using fennec::negone::WidgetDescriptorStore;
using fennec::negone::WidgetSource;

TEST_CASE("widget catalog: built-in descriptors preserve chrome and sizes") {
    const auto all = WidgetCatalog::all();
    REQUIRE(all.size() == 20);
    for (const auto& descriptor : all) {
        CHECK(descriptor.source == WidgetSource::Builtin);
        CHECK_FALSE(descriptor.type.isEmpty());
        CHECK_FALSE(descriptor.title.isEmpty());
        CHECK_FALSE(descriptor.allowed_sizes.isEmpty());
        REQUIRE(WidgetCatalog::find(descriptor.type) != nullptr);
    }
    CHECK(WidgetCatalog::title_for(QStringLiteral("shortcut")) == QStringLiteral("快捷方式"));
    const auto* shortcut = WidgetCatalog::find(QStringLiteral("shortcut"));
    REQUIRE(shortcut != nullptr);
    CHECK(shortcut->compact);
    CHECK_FALSE(shortcut->show_header);
    const auto* folder = WidgetCatalog::find(QStringLiteral("folder"));
    REQUIRE(folder != nullptr);
    CHECK(folder->compact);
    CHECK_FALSE(folder->show_header);
    CHECK_FALSE(folder->configurable());
    CHECK(WidgetCatalog::supports_size(QStringLiteral("folder"), 1, 1));
    CHECK(WidgetCatalog::supports_size(QStringLiteral("folder"), 2, 1));
    CHECK(WidgetCatalog::supports_size(QStringLiteral("folder"), 2, 2));
    CHECK_FALSE(WidgetCatalog::supports_size(QStringLiteral("folder"), 4, 2));
    const auto* weather = WidgetCatalog::find(QStringLiteral("weather"));
    REQUIRE(weather != nullptr);
    CHECK_FALSE(weather->compact);
    CHECK_FALSE(weather->show_header);
    CHECK(WidgetCatalog::supports_size(QStringLiteral("weather"), 4, 2));
    CHECK_FALSE(WidgetCatalog::supports_size(QStringLiteral("weather"), 1, 1));
    const auto* resources = WidgetCatalog::find(QStringLiteral("resources"));
    REQUIRE(resources != nullptr);
    CHECK(resources->configurable());
    CHECK(WidgetCatalog::supports_size(QStringLiteral("resources"), 4, 2));
    CHECK(WidgetCatalog::supports_size(QStringLiteral("resources"), 2, 4));
    CHECK_FALSE(WidgetCatalog::supports_size(QStringLiteral("resources"), 4, 1));

    const auto* websearch = WidgetCatalog::find(QStringLiteral("websearch"));
    REQUIRE(websearch != nullptr);
    CHECK(websearch->configurable());
    CHECK(WidgetCatalog::supports_size(QStringLiteral("websearch"), 4, 1));
    CHECK(WidgetCatalog::supports_size(QStringLiteral("websearch"), 4, 2));
    CHECK_FALSE(WidgetCatalog::supports_size(QStringLiteral("websearch"), 2, 2));
    bool found_suggestions = false;
    for (const QJsonValue& value :
         websearch->config_schema.value(QStringLiteral("fields")).toArray()) {
        const QJsonObject field = value.toObject();
        if (field.value(QStringLiteral("key")).toString() !=
            QStringLiteral("suggestions")) {
            continue;
        }
        found_suggestions = true;
        CHECK(field.value(QStringLiteral("type")).toString() ==
              QStringLiteral("bool"));
        CHECK(field.value(QStringLiteral("default")).toBool(false));
    }
    CHECK(found_suggestions);

    const auto* bookmarks = WidgetCatalog::find(QStringLiteral("bookmarks"));
    REQUIRE(bookmarks != nullptr);
    CHECK(bookmarks->configurable());
    CHECK(WidgetCatalog::supports_size(QStringLiteral("bookmarks"), 4, 2));
    CHECK(WidgetCatalog::supports_size(QStringLiteral("bookmarks"), 4, 6));
    CHECK_FALSE(WidgetCatalog::supports_size(QStringLiteral("bookmarks"), 2, 2));

    bool found_view_mode = false;
    for (const QJsonValue& value :
         bookmarks->config_schema.value(QStringLiteral("fields")).toArray()) {
        const QJsonObject field = value.toObject();
        if (field.value(QStringLiteral("key")).toString() !=
            QStringLiteral("viewMode")) {
            continue;
        }
        found_view_mode = true;
        CHECK(field.value(QStringLiteral("type")).toString() ==
              QStringLiteral("select"));
        CHECK(field.value(QStringLiteral("label")).toString() ==
              QStringLiteral("显示方式"));
        const QJsonArray options = field.value(QStringLiteral("options")).toArray();
        CHECK(options.contains(QJsonValue(QStringLiteral("列表"))));
        CHECK(options.contains(QJsonValue(QStringLiteral("树状图"))));
        CHECK(field.value(QStringLiteral("default")).toString() ==
              QStringLiteral("列表"));
    }
    CHECK(found_view_mode);
}

TEST_CASE("widget descriptor store: rejects duplicate and empty types") {
    WidgetDescriptorStore store;
    WidgetDescriptor descriptor;
    descriptor.type = QStringLiteral("demo.one");
    descriptor.title = QStringLiteral("One");
    QString error;
    REQUIRE(store.add(descriptor, &error));
    CHECK(error.isEmpty());
    CHECK_FALSE(store.add(descriptor, &error));
    CHECK_FALSE(error.isEmpty());

    WidgetDescriptor empty;
    CHECK_FALSE(store.add(empty, &error));

    WidgetDescriptor duplicate_a;
    duplicate_a.type = QStringLiteral("demo.two");
    WidgetDescriptor duplicate_b = duplicate_a;
    CHECK_FALSE(store.add_all({duplicate_a, duplicate_b}, &error));
    // A failed transaction must not leave the first item behind.
    CHECK(store.find(QStringLiteral("demo.one")) != nullptr);
    CHECK(store.find(QStringLiteral("demo.two")) == nullptr);
}

TEST_CASE("widget descriptor store: fallback and size helpers") {
    WidgetDescriptorStore store;
    WidgetDescriptor external;
    external.type = QStringLiteral("com.example.demo.status");
    external.package_id = QStringLiteral("com.example.demo");
    external.source = WidgetSource::DeclarativePackage;
    external.title = QStringLiteral("Demo");
    external.default_size = QSize(2, 2);
    external.allowed_sizes = {QSize(2, 2), QSize(4, 2)};
    REQUIRE(store.add(external));

    CHECK(store.title_for(external.type) == QStringLiteral("Demo"));
    CHECK(store.supports_size(external.type, 4, 2));
    CHECK_FALSE(store.supports_size(external.type, 1, 1));

    const auto fallback = store.descriptor_for(QStringLiteral("missing.widget"));
    CHECK(fallback.type == QStringLiteral("missing.widget"));
    CHECK(fallback.title == QStringLiteral("未知组件"));
    CHECK(fallback.allowed_sizes == WidgetDescriptorStore::fallback_sizes());
    CHECK(store.title_for(QStringLiteral("missing.widget")) ==
          QStringLiteral("未知组件"));
}

TEST_CASE("widget descriptor store: package removal preserves builtins") {
    WidgetDescriptorStore store;
    QString error;
    REQUIRE(store.add_all(WidgetCatalog::all(), &error));
    WidgetDescriptor external;
    external.type = QStringLiteral("com.example.demo.status");
    external.package_id = QStringLiteral("com.example.demo");
    external.source = WidgetSource::DeclarativePackage;
    external.title = QStringLiteral("Demo");
    external.allowed_sizes = {QSize(2, 2)};
    REQUIRE(store.add(external));

    store.remove_package(QStringLiteral("com.example.demo"));
    CHECK(store.find(external.type) == nullptr);
    CHECK(store.find(QStringLiteral("clock")) != nullptr);

    WidgetDescriptor external_two = external;
    external_two.type = QStringLiteral("com.example.demo.other");
    external_two.source = WidgetSource::NativePackage;
    REQUIRE(store.add(external_two));
    store.clear_external();
    CHECK(store.find(external_two.type) == nullptr);
    CHECK(store.find(QStringLiteral("github")) != nullptr);
}
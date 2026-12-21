#include "doctest/doctest.h"

#include <QByteArray>
#include <QJsonObject>
#include <QSize>
#include <QString>

#include "widget_package_manifest.h"

using fennec::negone::WidgetPackageManifest;

namespace {

const char* kDemoManifest = R"JSON({
  "apiVersion": 1,
  "id": "com.example.demo",
  "name": "Demo 组件",
  "version": "1.0.0",
  "kind": "declarative",
  "permissions": [
    "host.query.device.status",
    "host.subscribe.device",
    "host.invoke.app.openPage",
    "net.https.api.open-meteo.com"
  ],
  "widgets": [{
    "type": "com.example.demo.status",
    "title": "示例状态",
    "description": "宿主数据 + JS",
    "category": "自定义",
    "defaultSize": [2, 2],
    "sizes": [[2, 2], [4, 2]],
    "script": "widget.js",
    "config": {
      "fields": [
        {"key": "label", "type": "text", "label": "标题", "default": "设备"},
        {"key": "refreshMin", "type": "number", "label": "刷新分钟", "default": 10,
         "min": 1, "max": 120},
        {"key": "compact", "type": "bool", "label": "紧凑", "default": false},
        {"key": "mode", "type": "select", "label": "模式", "default": "a",
         "options": ["a", "b"]}
      ]
    },
    "data": [{
      "id": "device",
      "type": "host",
      "query": "device.status",
      "events": ["device"]
    }],
    "actions": ["app.openPage"]
  }]
})JSON";

bool parse_text(const QByteArray& text, WidgetPackageManifest* manifest,
                QString* error = nullptr) {
    return fennec::negone::parse_widget_package_manifest(text, manifest, error);
}

}  // namespace

TEST_CASE("widget manifest: valid declarative package") {
    WidgetPackageManifest manifest;
    QString error;
    REQUIRE(parse_text(QByteArray(kDemoManifest), &manifest, &error));
    CHECK(error.isEmpty());
    CHECK(manifest.api_version == 1);
    CHECK(manifest.id == QStringLiteral("com.example.demo"));
    CHECK(manifest.widgets.size() == 1);
    const auto& widget = manifest.widgets.front();
    CHECK(widget.type == QStringLiteral("com.example.demo.status"));
    CHECK(widget.default_size == QSize(2, 2));
    CHECK(widget.sizes == QVector<QSize>({QSize(2, 2), QSize(4, 2)}));
    CHECK(widget.fields.size() == 4);
    CHECK(widget.data.size() == 1);
    CHECK(widget.data.front().query == QStringLiteral("device.status"));
    CHECK(widget.data.front().events == QStringList{QStringLiteral("device")});
    CHECK(widget.actions == QStringList{QStringLiteral("app.openPage")});

    const auto descriptors = fennec::negone::descriptors_for_manifest(manifest);
    REQUIRE(descriptors.size() == 1);
    CHECK(descriptors.front().source == fennec::negone::WidgetSource::DeclarativePackage);
    CHECK(descriptors.front().package_id == manifest.id);
    CHECK(descriptors.front().configurable());
    CHECK(descriptors.front().title == QStringLiteral("示例状态"));
}

TEST_CASE("widget manifest: permission, type, size and script validation") {
    WidgetPackageManifest manifest;
    QString error;

    QString text = QString::fromUtf8(kDemoManifest);
    text.replace(QStringLiteral("\"host.query.device.status\",\n    "), QString());
    CHECK_FALSE(parse_text(text.toUtf8(), &manifest, &error));
    CHECK(error.contains(QStringLiteral("host.query")));

    text = QString::fromUtf8(kDemoManifest);
    text.replace(QStringLiteral("\"host.invoke.app.openPage\",\n    "), QString());
    CHECK_FALSE(parse_text(text.toUtf8(), &manifest, &error));
    CHECK(error.contains(QStringLiteral("host.invoke")));

    text = QString::fromUtf8(kDemoManifest);
    text.replace(QStringLiteral("\"type\": \"com.example.demo.status\""),
                 QStringLiteral("\"type\": \"demo.status\""));
    CHECK_FALSE(parse_text(text.toUtf8(), &manifest, &error));
    CHECK(error.contains(QStringLiteral("type")));

    text = QString::fromUtf8(kDemoManifest);
    text.replace(QStringLiteral("\"defaultSize\": [2, 2]"),
                 QStringLiteral("\"defaultSize\": [5, 2]"));
    CHECK_FALSE(parse_text(text.toUtf8(), &manifest, &error));

    text = QString::fromUtf8(kDemoManifest);
    text.replace(QStringLiteral("\"script\": \"widget.js\""),
                 QStringLiteral("\"script\": \"C:/evil.js\""));
    CHECK_FALSE(parse_text(text.toUtf8(), &manifest, &error));

    text = QString::fromUtf8(kDemoManifest);
    text.replace(QStringLiteral("\"type\": \"text\""),
                 QStringLiteral("\"type\": \"color\""));
    CHECK_FALSE(parse_text(text.toUtf8(), &manifest, &error));
    CHECK(error.contains(QStringLiteral("不受支持")));
}

TEST_CASE("widget manifest: HTTP sources require HTTPS host permission") {
    const char* manifest_text = R"JSON({
      "apiVersion": 1,
      "id": "com.example.http",
      "name": "HTTP",
      "version": "1.0.0",
      "permissions": ["net.https.api.example.com"],
      "widgets": [{
        "type": "com.example.http.data",
        "title": "HTTP",
        "defaultSize": [2, 2],
        "script": "widget.js",
        "data": [{
          "id": "api",
          "type": "http",
          "url": "https://api.example.com/v1?q={{config.q}}",
          "refreshSeconds": 60
        }]
      }]
    })JSON";
    WidgetPackageManifest manifest;
    QString error;
    REQUIRE(parse_text(QByteArray(manifest_text), &manifest, &error));
    REQUIRE(manifest.widgets.size() == 1);
    CHECK(manifest.widgets.front().data.front().refresh_seconds == 60);

    QString text = QString::fromUtf8(manifest_text);
    text.replace(QStringLiteral("https://api.example.com"), QStringLiteral("http://api.example.com"));
    CHECK_FALSE(parse_text(text.toUtf8(), &manifest, &error));
    CHECK(error.contains(QStringLiteral("HTTPS")));

    text = QString::fromUtf8(manifest_text);
    text.replace(QStringLiteral("\"net.https.api.example.com\""),
                 QStringLiteral("\"net.https.other.example.com\""));
    CHECK_FALSE(parse_text(text.toUtf8(), &manifest, &error));
    CHECK(error.contains(QStringLiteral("net.https")));

    text = QString::fromUtf8(manifest_text);
    text.replace(QStringLiteral("https://api.example.com"),
                 QStringLiteral("https://{{config.host}}"));
    CHECK_FALSE(parse_text(text.toUtf8(), &manifest, &error));
    CHECK(error.contains(QStringLiteral("主机")));
}

TEST_CASE("widget manifest: effective config fills defaults and clamps") {
    WidgetPackageManifest manifest;
    QString error;
    REQUIRE(parse_text(QByteArray(kDemoManifest), &manifest, &error));
    REQUIRE(manifest.widgets.size() == 1);
    const auto& widget = manifest.widgets.front();

    const QJsonObject defaults = fennec::negone::effective_widget_config(widget, {});
    CHECK(defaults.value(QStringLiteral("label")).toString() == QStringLiteral("设备"));
    CHECK(defaults.value(QStringLiteral("refreshMin")).toDouble() == 10.0);
    CHECK_FALSE(defaults.value(QStringLiteral("compact")).toBool(true));
    CHECK(defaults.value(QStringLiteral("mode")).toString() == QStringLiteral("a"));

    QJsonObject user{{QStringLiteral("label"), QStringLiteral("手机")},
                     {QStringLiteral("refreshMin"), 30.0},
                     {QStringLiteral("compact"), true},
                     {QStringLiteral("mode"), QStringLiteral("b")}};
    const QJsonObject merged = fennec::negone::effective_widget_config(widget, user);
    CHECK(merged.value(QStringLiteral("label")).toString() == QStringLiteral("手机"));
    CHECK(merged.value(QStringLiteral("refreshMin")).toDouble() == 30.0);
    CHECK(merged.value(QStringLiteral("compact")).toBool());

    QJsonObject invalid{{QStringLiteral("refreshMin"), QStringLiteral("bad")},
                        {QStringLiteral("mode"), QStringLiteral("z")}};
    const QJsonObject repaired = fennec::negone::effective_widget_config(widget, invalid);
    CHECK(repaired.value(QStringLiteral("refreshMin")).toDouble() == 10.0);
    CHECK(repaired.value(QStringLiteral("mode")).toString() == QStringLiteral("a"));
}

TEST_CASE("widget manifest: native package requires provider DLL") {
    const char* native_text = R"JSON({
      "apiVersion": 1,
      "id": "com.example.native",
      "name": "Native",
      "version": "1.0.0",
      "kind": "native",
      "provider": "provider.dll",
      "permissions": [],
      "widgets": [{
        "type": "com.example.native.hello",
        "title": "原生示例",
        "defaultSize": [2, 2],
        "sizes": [[2, 2]]
      }]
    })JSON";
    WidgetPackageManifest manifest;
    QString error;
    REQUIRE(parse_text(QByteArray(native_text), &manifest, &error));
    CHECK(manifest.kind == QStringLiteral("native"));
    CHECK(manifest.provider == QStringLiteral("provider.dll"));
    REQUIRE(manifest.widgets.size() == 1);
    CHECK(manifest.widgets.front().script.isEmpty());
    const auto descriptors = fennec::negone::descriptors_for_manifest(manifest);
    REQUIRE(descriptors.size() == 1);
    CHECK(descriptors.front().source == fennec::negone::WidgetSource::NativePackage);

    QString text = QString::fromUtf8(native_text);
    text.replace(QStringLiteral("\"provider\": \"provider.dll\""),
                 QStringLiteral("\"provider\": \"../provider.dll\""));
    CHECK_FALSE(parse_text(text.toUtf8(), &manifest, &error));
    CHECK(error.contains(QStringLiteral("provider")));
}

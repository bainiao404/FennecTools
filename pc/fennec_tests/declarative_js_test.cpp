#include "doctest/doctest.h"

#include <QDir>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>

#include "declarative_file_bridge.h"
#include "declarative_js_runtime.h"

using fennec::negone::DeclarativeFileBridge;
using fennec::negone::DeclarativeJsRuntime;

TEST_CASE("declarative JS: render receives config/data and returns a UI tree") {
    DeclarativeJsRuntime runtime;
    const QJsonObject context{
        {QStringLiteral("config"),
         QJsonObject{{QStringLiteral("label"), QStringLiteral("设备")}}},
        {QStringLiteral("data"),
         QJsonObject{{QStringLiteral("device"),
                      QJsonObject{{QStringLiteral("ok"), true},
                                  {QStringLiteral("state"), QStringLiteral("已连接")}}}}}};
    const auto result = runtime.render(
        QStringLiteral(R"JS(
function render(ctx) {
  var rows = [];
  for (var i = 0; i < 3; ++i) {
    rows.push({type: "text", role: "body", text: ctx.config.label + ":" + i});
  }
  rows.push({type: "text", text: ctx.data.device.state});
  return {type: "column", gap: 6, children: rows};
}
)JS"),
        context);
    REQUIRE(result.ok);
    CHECK_FALSE(result.timed_out);
    CHECK(result.tree.value(QStringLiteral("type")).toString() ==
          QStringLiteral("column"));
    const auto children = result.tree.value(QStringLiteral("children")).toArray();
    REQUIRE(children.size() == 4);
    CHECK(children.at(0).toObject().value(QStringLiteral("text")).toString() ==
          QStringLiteral("设备:0"));
    CHECK(children.at(3).toObject().value(QStringLiteral("text")).toString() ==
          QStringLiteral("已连接"));
}

TEST_CASE("declarative JS: syntax, missing entry point and non-object results") {
    DeclarativeJsRuntime runtime;
    auto result = runtime.render(QStringLiteral("function render( {"), {});
    CHECK_FALSE(result.ok);
    CHECK_FALSE(result.error.isEmpty());

    result = runtime.render(QStringLiteral("function not_render(ctx) { return {}; }"), {});
    CHECK_FALSE(result.ok);
    CHECK(result.error.contains(QStringLiteral("render")));

    result = runtime.render(QStringLiteral("function render(ctx) { return 42; }"), {});
    CHECK_FALSE(result.ok);
    CHECK(result.error.contains(QStringLiteral("JSON")));
}

TEST_CASE("declarative JS: runaway scripts are interrupted by the watchdog") {
    DeclarativeJsRuntime runtime;
    QElapsedTimer timer;
    timer.start();
    const auto result = runtime.render(
        QStringLiteral("function render(ctx) { while (true) {} }"), {}, 120);
    const qint64 elapsed = timer.elapsed();
    CHECK_FALSE(result.ok);
    CHECK(result.timed_out);
    CHECK(result.error.contains(QStringLiteral("超时")));
    CHECK(elapsed < 2000);

    // The engine must remain usable after an interruption.
    const auto recovered = runtime.render(
        QStringLiteral("function render(ctx) { return {type: \"text\", text: \"ok\"}; }"),
        {});
    CHECK(recovered.ok);
}

TEST_CASE("declarative JS: ctx.files bridge exposes sandboxed file IO") {
    QTemporaryDir temp;
    REQUIRE(temp.isValid());
    const QString package = QDir(temp.path()).filePath(QStringLiteral("package"));
    const QString data = QDir(temp.path()).filePath(QStringLiteral("data"));
    REQUIRE(QDir().mkpath(package));
    DeclarativeFileBridge files(package, data, true, true);
    DeclarativeJsRuntime runtime;
    const auto result = runtime.render(
        QStringLiteral(R"JS(
function render(ctx) {
  if (!ctx.files.writeText("note.md", "from js")) {
    return {type: "text", text: "write-failed:" + ctx.files.lastError()};
  }
  return {type: "text", text: ctx.files.readText("data:note.md")};
}
)JS"),
        {}, 150, &files);
    REQUIRE(result.ok);
    CHECK(result.tree.value(QStringLiteral("text")).toString() ==
          QStringLiteral("from js"));
}


TEST_CASE("declarative JS: QuickJS heap limit rejects runaway allocation") {
    DeclarativeJsRuntime runtime;
    const auto result = runtime.render(
        QStringLiteral(R"JS(
function render(ctx) {
  var rows = [];
  for (var i = 0; i < 2000000; ++i) {
    rows.push({id: i, name: "item-" + i, flags: [1, 2, 3, 4]});
  }
  return {type: "text", text: "unreachable"};
}
)JS"),
        {}, 1500);
    CHECK_FALSE(result.ok);
    CHECK_FALSE(result.error.isEmpty());
}

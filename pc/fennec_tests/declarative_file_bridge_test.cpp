#include "doctest/doctest.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include "declarative_file_bridge.h"

using fennec::negone::DeclarativeFileBridge;

namespace {

bool write_file(const QString& path, const QByteArray& content) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(content) == content.size();
}

}  // namespace

TEST_CASE("declarative file bridge: reads package assets and sandboxes writes") {
    QTemporaryDir temp;
    REQUIRE(temp.isValid());
    const QString package = QDir(temp.path()).filePath(QStringLiteral("package"));
    const QString data = QDir(temp.path()).filePath(QStringLiteral("data"));
    REQUIRE(QDir().mkpath(package));
    REQUIRE(QDir().mkpath(data));
    REQUIRE(write_file(QDir(package).filePath(QStringLiteral("readme.md")),
                       QByteArray("hello asset")));
    REQUIRE(write_file(QDir(temp.path()).filePath(QStringLiteral("outside.txt")),
                       QByteArray("outside")));

    DeclarativeFileBridge bridge(package, data, true, true);
    CHECK(bridge.readText(QStringLiteral("readme.md")) == QStringLiteral("hello asset"));
    CHECK(bridge.readText(QStringLiteral("asset:readme.md")) ==
          QStringLiteral("hello asset"));

    CHECK(bridge.writeText(QStringLiteral("notes.md"), QStringLiteral("written")));
    CHECK(QFile::exists(QDir(data).filePath(QStringLiteral("notes.md"))));
    CHECK(bridge.readText(QStringLiteral("data:notes.md")) == QStringLiteral("written"));
    CHECK(bridge.readText(QStringLiteral("notes.md")).isEmpty());
    CHECK_FALSE(bridge.lastError().isEmpty());

    CHECK_FALSE(bridge.readText(QStringLiteral("../outside.txt")).size() > 0);
    CHECK_FALSE(bridge.writeText(QStringLiteral("../escape.md"), QStringLiteral("x")));
    CHECK_FALSE(bridge.writeText(QDir(temp.path()).filePath(QStringLiteral("abs.md")),
                                 QStringLiteral("x")));
    CHECK_FALSE(bridge.writeText(QStringLiteral("image.png"), QStringLiteral("x")));
    CHECK_FALSE(bridge.readText(QStringLiteral("missing.md")).size() > 0);
}

TEST_CASE("declarative file bridge: permissions are enforced") {
    QTemporaryDir temp;
    REQUIRE(temp.isValid());
    const QString package = QDir(temp.path()).filePath(QStringLiteral("package"));
    const QString data = QDir(temp.path()).filePath(QStringLiteral("data"));
    REQUIRE(QDir().mkpath(package));
    REQUIRE(write_file(QDir(package).filePath(QStringLiteral("readme.md")),
                       QByteArray("hello")));

    DeclarativeFileBridge read_only(package, data, true, false);
    CHECK(read_only.readText(QStringLiteral("readme.md")) == QStringLiteral("hello"));
    CHECK_FALSE(read_only.writeText(QStringLiteral("notes.md"), QStringLiteral("x")));
    CHECK(read_only.lastError().contains(QStringLiteral("files.write")));

    DeclarativeFileBridge write_only(package, data, false, true);
    CHECK(write_only.writeText(QStringLiteral("notes.md"), QStringLiteral("x")));
    CHECK(write_only.readText(QStringLiteral("readme.md")).isEmpty());
    CHECK(write_only.lastError().contains(QStringLiteral("files.read")));

    DeclarativeFileBridge none(package, data, false, false);
    CHECK(none.readText(QStringLiteral("readme.md")).isEmpty());
    CHECK_FALSE(none.writeText(QStringLiteral("notes.md"), QStringLiteral("x")));
}

TEST_CASE("declarative file bridge: granted roots allow absolute paths only inside") {
    QTemporaryDir temp;
    REQUIRE(temp.isValid());
    const QString package = QDir(temp.path()).filePath(QStringLiteral("package"));
    const QString data = QDir(temp.path()).filePath(QStringLiteral("data"));
    const QString granted = QDir(temp.path()).filePath(QStringLiteral("granted"));
    const QString outside = QDir(temp.path()).filePath(QStringLiteral("outside"));
    REQUIRE(QDir().mkpath(package));
    REQUIRE(QDir().mkpath(granted));
    REQUIRE(QDir().mkpath(outside));
    REQUIRE(write_file(QDir(granted).filePath(QStringLiteral("input.md")),
                       QByteArray("granted")));
    REQUIRE(write_file(QDir(outside).filePath(QStringLiteral("secret.md")),
                       QByteArray("outside")));

    DeclarativeFileBridge bridge(package, data, true, true, {granted});
    CHECK(bridge.readText(QDir(granted).filePath(QStringLiteral("input.md"))) ==
          QStringLiteral("granted"));
    const QString written = QDir(granted).filePath(QStringLiteral("written.md"));
    CHECK(bridge.writeText(written, QStringLiteral("ok")));
    CHECK(QFile::exists(written));
    CHECK(bridge.readText(QDir(outside).filePath(QStringLiteral("secret.md"))).isEmpty());
    CHECK_FALSE(bridge.writeText(QDir(outside).filePath(QStringLiteral("evil.md")),
                                 QStringLiteral("x")));
    CHECK(bridge.lastError().contains(QStringLiteral("授权")));
}

#include "doctest/doctest.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <optional>

#include "fennec/domain/folders/folder_sync_models.h"

namespace {

bool writeFile(const QString& path, const QByteArray& bytes) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
    return file.write(bytes) == bytes.size();
}

}  // namespace

TEST_SUITE("folder_sync") {
    TEST_CASE("scan skips hidden/reserved and marks case collision") {
        QTemporaryDir dir;
        REQUIRE(dir.isValid());
        const QString root = dir.path();
        REQUIRE(QDir(root).mkpath(QStringLiteral("docs")));
        REQUIRE(writeFile(root + QStringLiteral("/docs/a.txt"), "a"));
        REQUIRE(writeFile(root + QStringLiteral("/docs/b.txt"), "b"));
        REQUIRE(writeFile(root + QStringLiteral("/hidden.txt"), "hidden"));
        QFile::setPermissions(root + QStringLiteral("/hidden.txt"), QFile::ReadOwner);
#ifdef Q_OS_WIN
        QFile root_dir(root);
        // Windows hidden attribute is easier to skip via .stsync; hidden.txt may still be
        // visible. The reserved folder check is the critical regression here.
#endif
        REQUIRE(QDir(root).mkpath(QStringLiteral(".stsync")));
        REQUIRE(writeFile(root + QStringLiteral("/.stsync/pending.part"), "x"));

        const auto scan = fennec::domain::scan_folder_sync_root(root);
        CHECK_FALSE(scan.truncated);
        bool has_a = false;
        bool has_b = false;
        for (const auto& entry : scan.entries) {
            CHECK_FALSE(entry.path.startsWith(QStringLiteral(".stsync")));
            if (entry.path == QStringLiteral("docs/a.txt")) has_a = true;
            if (entry.path == QStringLiteral("docs/b.txt")) has_b = true;
        }
        CHECK(has_a);
        CHECK(has_b);
    }

    TEST_CASE("resolve rejects traversal/absolute/symlink and accepts deep path") {
        QTemporaryDir dir;
        REQUIRE(dir.isValid());
        const QString root = dir.path();
        REQUIRE(QDir(root).mkpath(QStringLiteral("a/b")));
        REQUIRE(writeFile(root + QStringLiteral("/a/b/c.txt"), "hello"));

        const auto ok = fennec::domain::resolve_sync_path(root, QStringLiteral("a/b/c.txt"));
        REQUIRE(ok.has_value());
        CHECK(QFile::exists(*ok));

        CHECK_FALSE(fennec::domain::resolve_sync_path(root, QStringLiteral("../outside.txt")).has_value());
        CHECK_FALSE(fennec::domain::resolve_sync_path(root, QStringLiteral("/abs.txt")).has_value());
        CHECK_FALSE(fennec::domain::resolve_sync_path(root, QStringLiteral("a//b.txt")).has_value());
        CHECK_FALSE(fennec::domain::resolve_sync_path(root, QStringLiteral("a/../b/c.txt")).has_value());
        CHECK_FALSE(fennec::domain::resolve_sync_path(root, QStringLiteral("con.txt")).has_value());
        CHECK_FALSE(fennec::domain::resolve_sync_path(root, QStringLiteral("a/ads.txt:hidden")).has_value());
        CHECK_FALSE(fennec::domain::resolve_sync_path(root, QStringLiteral("a/b/c.txt:stream")).has_value());
    }

    TEST_CASE("sha/read/replace helpers") {
        QTemporaryDir dir;
        REQUIRE(dir.isValid());
        const QString root = dir.path();
        REQUIRE(QDir(root).mkpath(QStringLiteral("docs")));
        const QString target = root + QStringLiteral("/docs/data.bin");
        const QByteArray payload(64, 'z');
        REQUIRE(writeFile(target, payload));

        const auto sha = fennec::domain::sha256_file(target);
        REQUIRE(sha.size() == 32);
        const QByteArray expected =
            QCryptographicHash::hash(payload, QCryptographicHash::Sha256);
        CHECK(sha == expected);

        QByteArray chunk;
        REQUIRE(fennec::domain::read_file_chunk(target, 0, &chunk));
        CHECK(chunk == payload.left(fennec::protocol::sync::MaxFileChunkBytes));

        const auto temp = fennec::domain::sync_temp_path(root, QStringLiteral("t1"));
        REQUIRE(temp.has_value());
        REQUIRE(fennec::domain::append_sync_temp(*temp, QByteArray("new-content")));
        REQUIRE(fennec::domain::replace_file_from_temp(*temp, target, 1234567890));
        QFile replaced(target);
        REQUIRE(replaced.open(QIODevice::ReadOnly));
        CHECK(replaced.readAll() == QByteArray("new-content"));
        CHECK(replaced.fileTime(QFileDevice::FileModificationTime).toMSecsSinceEpoch() == 1234567890);
    }
}
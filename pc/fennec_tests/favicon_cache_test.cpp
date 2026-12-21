#include "doctest/doctest.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

#include "fennec/favicon/favicon_cache.h"

using fennec::favicon::FaviconCache;

namespace {

QString cache_path(const FaviconCache& cache, const QString& key) {
    const QByteArray digest = QCryptographicHash::hash(
        key.toUtf8(), QCryptographicHash::Sha256);
    return QDir(cache.directory())
        .filePath(QString::fromLatin1(digest.toHex()) + QStringLiteral(".png"));
}

}  // namespace

TEST_CASE("favicon cache: store, load, stats and clear") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    FaviconCache cache(dir.filePath(QStringLiteral("icons")));
    const QString key = QStringLiteral("example.com");
    const QByteArray png("fake-png-data");

    CHECK(cache.load(key).isEmpty());
    CHECK(cache.store(key, png));
    CHECK(cache.load(key) == png);
    CHECK(cache.is_fresh(key, 30));

    const auto stats = cache.stats();
    CHECK(stats.entries == 1);
    CHECK(stats.bytes == png.size());

    CHECK(cache.remove(key));
    CHECK(cache.load(key).isEmpty());
    CHECK(cache.stats().entries == 0);

    REQUIRE(cache.store(key, png));
    cache.clear();
    CHECK(cache.stats().entries == 0);
    CHECK(cache.load(key).isEmpty());
    CHECK_FALSE(cache.store({}, png));
    CHECK_FALSE(cache.store(key, {}));
}

TEST_CASE("favicon cache: TTL and cleanup remove old/extra entries") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    FaviconCache cache(dir.filePath(QStringLiteral("icons")));
    REQUIRE(cache.store(QStringLiteral("old.example"), QByteArray("old")));
    REQUIRE(cache.store(QStringLiteral("new.example"), QByteArray("new")));
    REQUIRE(cache.store(QStringLiteral("third.example"), QByteArray("third")));

    const QFileInfoList files = QDir(cache.directory())
                                    .entryInfoList({QStringLiteral("*.png")},
                                                   QDir::Files);
    REQUIRE(files.size() == 3);
    const QDateTime old_time = QDateTime::currentDateTime().addDays(-40);
    QFile old_file(cache_path(cache, QStringLiteral("old.example")));
    REQUIRE(old_file.open(QIODevice::ReadWrite));
    REQUIRE(old_file.setFileTime(old_time, QFileDevice::FileModificationTime));
    old_file.close();

    CHECK_FALSE(cache.is_fresh(QStringLiteral("old.example"), 30));
    CHECK(cache.is_fresh(QStringLiteral("new.example"), 30));

    cache.cleanup(8, 8 * 1024 * 1024, 30);
    CHECK(cache.stats().entries == 2);
    CHECK(cache.load(QStringLiteral("old.example")).isEmpty());

    cache.cleanup(1, 8 * 1024 * 1024, 30);
    CHECK(cache.stats().entries == 1);
    CHECK(cache.stats().bytes > 0);
}
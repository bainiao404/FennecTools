#include "doctest/doctest.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QTemporaryDir>

#include "fennec/host/chat/thumbnail_service.h"

TEST_CASE("thumbnails: large images are scaled and cached") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString source = QDir(dir.path()).filePath(QStringLiteral("large.png"));
    QImage image(800, 400, QImage::Format_ARGB32);
    image.fill(Qt::red);
    REQUIRE(image.save(source, "PNG"));

    fennec::host::ThumbnailService service(QDir(dir.path()).filePath(QStringLiteral("cache")));
    const QString thumb = service.ensureThumbnail(source);
    REQUIRE(!thumb.isEmpty());
    CHECK(QFileInfo::exists(thumb));
    CHECK(QFileInfo(thumb).absolutePath() ==
          QDir(dir.path()).filePath(QStringLiteral("cache")));

    QImage scaled(thumb);
    REQUIRE(!scaled.isNull());
    CHECK(scaled.width() <= fennec::host::ThumbnailService::MaxEdge);
    CHECK(scaled.height() <= fennec::host::ThumbnailService::MaxEdge);
    CHECK(scaled.width() == 256);
    CHECK(scaled.height() == 128);

    const QDateTime first_mtime = QFileInfo(thumb).lastModified();
    const QString again = service.ensureThumbnail(source);
    CHECK(again == thumb);
    CHECK(QFileInfo(again).lastModified() == first_mtime);
}

TEST_CASE("thumbnails: small images keep their size and non-images return empty") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString source = QDir(dir.path()).filePath(QStringLiteral("small.png"));
    QImage image(64, 32, QImage::Format_RGB32);
    image.fill(Qt::blue);
    REQUIRE(image.save(source, "PNG"));

    fennec::host::ThumbnailService service(QDir(dir.path()).filePath(QStringLiteral("cache")));
    const QString thumb = service.ensureThumbnail(source);
    REQUIRE(!thumb.isEmpty());
    QImage cached(thumb);
    CHECK(cached.size() == QSize(64, 32));

    const QString text = QDir(dir.path()).filePath(QStringLiteral("note.txt"));
    QFile file(text);
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write("not an image");
    file.close();
    CHECK(service.ensureThumbnail(text).isEmpty());
    CHECK(service.ensureThumbnail(QDir(dir.path()).filePath(QStringLiteral("missing.png")))
              .isEmpty());
}
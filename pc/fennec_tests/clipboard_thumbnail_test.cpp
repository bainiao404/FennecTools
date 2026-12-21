#include "doctest/doctest.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QImage>

#include "fennec/host/clipboard/clipboard_thumbnail_cache.h"

namespace {

QByteArray makePng(int width, int height, const QColor& color) {
    QImage image(width, height, QImage::Format_RGB32);
    image.fill(color);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return bytes;
}

}  // namespace

TEST_CASE("clipboard thumbnail cache: scale, hit and bad input") {
    const QByteArray png = makePng(400, 300, QColor(QStringLiteral("#3482FF")));
    REQUIRE(!png.isEmpty());
    const QByteArray sha = QCryptographicHash::hash(png, QCryptographicHash::Sha256);

    fennec::host::ClipboardThumbnailCache cache;  // memory-only
    const QByteArray thumb = cache.png(sha, png, 96);
    REQUIRE(!thumb.isEmpty());
    const QImage decoded = QImage::fromData(thumb, "PNG");
    REQUIRE(!decoded.isNull());
    CHECK(decoded.width() <= 96);
    CHECK(decoded.height() <= 72);

    // Second request is served from the in-memory cache unchanged.
    CHECK(cache.png(sha, png, 96) == thumb);
    // A larger request uses a different cache slot and still honours the edge cap.
    const QByteArray large = cache.png(sha, png, 256);
    CHECK(!large.isEmpty());
    CHECK(QImage::fromData(large, "PNG").width() <= 256);

    CHECK(cache.png(sha, {}, 96).isEmpty());
    const QByteArray bad = QByteArrayLiteral("not a png");
    const QByteArray bad_sha = QCryptographicHash::hash(bad, QCryptographicHash::Sha256);
    CHECK(cache.png(bad_sha, bad, 96).isEmpty());
}
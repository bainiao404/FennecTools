#include "doctest/doctest.h"

#include <QBuffer>
#include <QColor>
#include <QImage>
#include <QUrl>

#include "fennec/favicon/favicon_url.h"

using namespace fennec::favicon;

namespace {

QByteArray png_bytes(const QImage& image) {
    QByteArray bytes;
    QBuffer buffer(&bytes);
    REQUIRE(buffer.open(QIODevice::WriteOnly));
    REQUIRE(image.save(&buffer, "PNG"));
    return bytes;
}

}  // namespace

TEST_CASE("favicon: cache key uses host and non-default port only") {
    CHECK(cache_key(QUrl(QStringLiteral("https://Example.COM./a/b?q=1"))) ==
          QStringLiteral("example.com"));
    CHECK(cache_key(QUrl(QStringLiteral("http://example.com:80/"))) ==
          QStringLiteral("example.com"));
    CHECK(cache_key(QUrl(QStringLiteral("https://example.com:443/"))) ==
          QStringLiteral("example.com"));
    CHECK(cache_key(QUrl(QStringLiteral("http://example.com:8080/"))) ==
          QStringLiteral("example.com:8080"));
    CHECK(cache_key(QUrl(QStringLiteral("https://user:pass@example.com/x"))) ==
          QStringLiteral("example.com"));
    CHECK(cache_key(QUrl(QStringLiteral("ftp://example.com/x"))).isEmpty());
    CHECK(cache_key(QUrl(QStringLiteral("file:///C:/x"))).isEmpty());
    CHECK(cache_key(QUrl(QStringLiteral("not a url"))).isEmpty());
}

TEST_CASE("favicon: direct URL keeps the page scheme and port") {
    const QUrl direct = direct_favicon_url(
        QUrl(QStringLiteral("http://localhost:8080/app/page?x=1")));
    CHECK(direct.toString() == QStringLiteral("http://localhost:8080/favicon.ico"));
    CHECK(site_root_url(QUrl(QStringLiteral("http://localhost:8080/app/page")))
              .toString() == QStringLiteral("http://localhost:8080/"));

    const QUrl secure =
        direct_favicon_url(QUrl(QStringLiteral("https://example.com/a")));
    CHECK(secure.scheme() == QStringLiteral("https"));
    CHECK(secure.path() == QStringLiteral("/favicon.ico"));
    CHECK(direct_favicon_url(QUrl(QStringLiteral("file:///C:/x"))).isEmpty());
}

TEST_CASE("favicon: parses link icons, resolves relative URLs and ranks sizes") {
    const QByteArray html = R"HTML(
        <html><head>
        <link rel="stylesheet" href="site.css">
        <link rel='icon' href='small.ico' sizes='16x16'>
        <link sizes="32x32" href="/icons/32.png" rel="icon">
        <link rel="shortcut icon" href="/legacy.ico">
        <link rel="apple-touch-icon" href="https://cdn.example.net/touch.png">
        <link rel="icon" href="//cdn.example.net/64.png" sizes="64x64">
        <link rel="mask-icon" href="/mask.svg">
        <link rel="icon" href="data:image/png;base64,AAAA">
        </head></html>
    )HTML";
    const QUrl base(QStringLiteral("https://example.com/folder/page.html"));
    const QStringList links = parse_icon_links(html, base, 8);
    REQUIRE(links.size() >= 4);

    CHECK(links.contains(QStringLiteral("https://cdn.example.net/64.png")));
    CHECK(links.contains(QStringLiteral("https://example.com/icons/32.png")));
    CHECK(links.contains(QStringLiteral("https://example.com/folder/small.ico")));
    CHECK(links.contains(QStringLiteral("https://cdn.example.net/touch.png")));
    CHECK(links.contains(QStringLiteral("https://example.com/legacy.ico")));
    CHECK_FALSE(links.contains(QStringLiteral("https://example.com/site.css")));
    CHECK_FALSE(links.contains(QStringLiteral("https://example.com/mask.svg")));
    CHECK(links.first() == QStringLiteral("https://cdn.example.net/64.png"));
    CHECK(links.size() == 5);

    CHECK(parse_icon_links(html, base, 2).size() == 2);
    CHECK(parse_icon_links({}, base, 4).isEmpty());
    CHECK(parse_icon_links(html, QUrl(), 4).isEmpty());
}

TEST_CASE("favicon: normalizes images to a 64px transparent PNG") {
    QImage wide(2, 1, QImage::Format_ARGB32_Premultiplied);
    wide.fill(QColor(220, 40, 40));
    const QByteArray normalized = normalize_favicon_png(png_bytes(wide));
    REQUIRE_FALSE(normalized.isEmpty());

    QImage result;
    REQUIRE(result.loadFromData(normalized, "PNG"));
    CHECK(result.size() == QSize(64, 64));
    const bool premultiplied =
        result.format() == QImage::Format_ARGB32_Premultiplied;
    const bool argb = result.format() == QImage::Format_ARGB32;
    CHECK((premultiplied || argb));
    CHECK(result.pixelColor(32, 32).red() > 180);
    CHECK(result.pixelColor(0, 0).alpha() == 0);
    CHECK(result.pixelColor(63, 63).alpha() == 0);

    CHECK(normalize_favicon_png({}).isEmpty());
    CHECK(normalize_favicon_png(QByteArray("not an image")).isEmpty());
    CHECK(normalize_favicon_png(QByteArray(1024 * 1024 + 1, '\0')).isEmpty());
}
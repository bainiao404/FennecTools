// Pure URL/HTML/image helpers for the host favicon service. No network access.
#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QUrl>

namespace fennec::favicon {

// Domain-level cache key: lowercase host plus a non-default port. Full paths,
// queries and credentials are intentionally dropped so favicons are shared by
// host and bookmark content is not put into the cache namespace.
[[nodiscard]] QString cache_key(const QUrl& page_url);

// scheme://host[:port]/
[[nodiscard]] QUrl site_root_url(const QUrl& page_url);

// scheme://host[:port]/favicon.ico (never downgrades https to http)
[[nodiscard]] QUrl direct_favicon_url(const QUrl& page_url);

// Extracts <link rel="icon|shortcut icon|apple-touch-icon" href="..."> from
// HTML, resolves relative URLs against `base_url`, deduplicates and sorts the
// largest/most explicit candidates first.
[[nodiscard]] QStringList parse_icon_links(const QByteArray& html,
                                           const QUrl& base_url,
                                           int max_results = 4);

// Decodes an untrusted ICO/PNG/JPEG/SVG image and returns a 64x64 transparent
// PNG. Invalid, oversized or empty input returns an empty QByteArray.
[[nodiscard]] QByteArray normalize_favicon_png(const QByteArray& raw);

}  // namespace fennec::favicon
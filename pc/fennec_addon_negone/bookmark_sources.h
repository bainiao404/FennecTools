// Local read-only browser bookmark source discovery and loading.
#pragma once

#include <QString>
#include <QVector>

#include "bookmark_model.h"
#include "browser_catalog.h"

namespace fennec::negone {

enum class BookmarkSourceKind {
    Chromium,
    Firefox,
    Favorites,
};

struct BookmarkProfileSource {
    QString id;
    QString browser_id;
    QString browser_name;
    QString profile_name;
    // Chromium: Bookmarks file; Firefox: places.sqlite; IE: Favorites directory.
    QString path;
    QString browser_exe;
    QString icon_exe;
    BookmarkSourceKind kind = BookmarkSourceKind::Chromium;
    bool active = false;
    bool registered = true;
};

struct BookmarkBrowserGroup {
    QString id;
    QString name;
    QString exe;
    QVector<BookmarkProfileSource> profiles;
};

struct BookmarkSourceCatalog {
    QVector<BookmarkBrowserGroup> groups;
    QString error;
};

[[nodiscard]] BookmarkSourceCatalog discover_bookmark_sources(
    const QVector<BrowserEntry>& browsers);

// Reads one profile only. cache_dir is the per-add-on disposable cache dir;
// Firefox fallback snapshots are created there and deleted before return.
[[nodiscard]] bool load_bookmark_source(const BookmarkProfileSource& source,
                                        const QString& cache_dir,
                                        BookmarkTree* out,
                                        QString* error = nullptr);

}  // namespace fennec::negone
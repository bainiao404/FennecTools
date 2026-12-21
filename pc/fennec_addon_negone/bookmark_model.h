// Read-only browser bookmark tree model and pure parsers.
//
// No bookmark content is ever written to disk or logged by this module. The
// only consumers are the negative-one bookmark widget and synthetic tests.
#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

namespace fennec::negone {

inline constexpr int kBookmarkMaxNodes = 10000;
inline constexpr int kBookmarkMaxDepth = 32;
inline constexpr int kBookmarkSearchLimit = 300;

enum class BookmarkNodeKind {
    Folder,
    Url,
};

struct BookmarkNode {
    BookmarkNodeKind kind = BookmarkNodeKind::Folder;
    QString title;
    QString url;
    QVector<BookmarkNode> children;
};

struct BookmarkTree {
    BookmarkNode root;
    int url_count = 0;
    int folder_count = 0;
    bool truncated = false;
};

struct BookmarkSearchHit {
    QString title;
    QString url;
    QString folder_path;
};

struct FirefoxBookmarkRow {
    qint64 id = 0;
    qint64 parent = 0;
    int type = 0;  // 1 = url, 2 = folder
    int position = 0;
    QString title;
    QString url;
    QString guid;
};

// Chromium/Chromium-variant Bookmarks JSON. Handles roots.bookmark_bar/other/
// synced and arbitrary nested children. Returns false only when the document is
// unusable; an empty but valid bookmarks file returns true.
bool parse_chromium_bookmarks(const QByteArray& data, BookmarkTree* out,
                              QString* error = nullptr);

// Firefox places.sqlite rows (already joined with moz_places). Rows with
// type != 1/2 are ignored; parent=0 roots are shown as top-level folders.
bool build_firefox_bookmark_tree(const QVector<FirefoxBookmarkRow>& rows,
                                 BookmarkTree* out, QString* error = nullptr);

// Read-only Firefox places.sqlite loader (uses Qt SQLite, never writes).
bool load_firefox_places_file(const QString& path, BookmarkTree* out,
                              QString* error = nullptr);

// Parses one IE/.url InternetShortcut payload. The returned URL is trimmed but
// is not otherwise validated; callers use is_web_bookmark_url before opening.
QString parse_ie_url_shortcut(const QByteArray& data);

// Recursively reads a Windows Favorites directory. .lnk and desktop.ini files
// are ignored; symlinks are not followed. The root node is a synthetic folder.
bool parse_favorites_directory(const QString& directory, BookmarkTree* out,
                               QString* error = nullptr);

// Search is case-insensitive across title, URL and folder path. Results are
// capped at limit and never include folders.
QVector<BookmarkSearchHit> search_bookmark_tree(const BookmarkNode& root,
                                                const QString& query,
                                                int limit = kBookmarkSearchLimit);

[[nodiscard]] bool is_web_bookmark_url(const QString& url);

[[nodiscard]] QString bookmark_title_or_fallback(const QString& title,
                                                 const QString& url);
[[nodiscard]] int bookmark_direct_child_count(const BookmarkNode& folder);
[[nodiscard]] QString bookmark_join_path(const QString& parent,
                                         const QString& child);

}  // namespace fennec::negone
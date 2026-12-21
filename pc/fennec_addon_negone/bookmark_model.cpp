#include "bookmark_model.h"

#include <QAtomicInt>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QUrl>

#include <algorithm>
#include <utility>

namespace fennec::negone {
namespace {

QString decode_url_shortcut_bytes(const QByteArray& data) {
    if (data.size() >= 2) {
        const auto b0 = static_cast<unsigned char>(data.at(0));
        const auto b1 = static_cast<unsigned char>(data.at(1));
        if (b0 == 0xFF && b1 == 0xFE) {
            return QString::fromUtf16(
                reinterpret_cast<const char16_t*>(data.constData() + 2),
                (data.size() - 2) / 2);
        }
        if (b0 == 0xFE && b1 == 0xFF) {
            QByteArray swapped = data.mid(2);
            for (qsizetype i = 0; i + 1 < swapped.size(); i += 2) {
                std::swap(swapped[i], swapped[i + 1]);
            }
            return QString::fromUtf16(
                reinterpret_cast<const char16_t*>(swapped.constData()),
                swapped.size() / 2);
        }
    }
    if (data.startsWith("\xEF\xBB\xBF")) return QString::fromUtf8(data.mid(3));
    return QString::fromLocal8Bit(data);
}

struct ParseBudget {
    int nodes = 0;
    bool truncated = false;

    bool take() {
        if (nodes >= kBookmarkMaxNodes) {
            truncated = true;
            return false;
        }
        ++nodes;
        return true;
    }
};

BookmarkNode parse_chromium_node(const QJsonObject& object, int depth,
                                 ParseBudget* budget, bool* keep, QString* error) {
    BookmarkNode node;
    *keep = false;
    if (depth > kBookmarkMaxDepth) {
        budget->truncated = true;
        return node;
    }
    if (!budget->take()) return node;
    const QString type = object.value(QStringLiteral("type")).toString();
    node.title = object.value(QStringLiteral("name")).toString().trimmed();
    node.url = object.value(QStringLiteral("url")).toString().trimmed();
    if (type == QStringLiteral("url")) {
        if (node.url.isEmpty()) return node;
        node.kind = BookmarkNodeKind::Url;
        node.title = bookmark_title_or_fallback(node.title, node.url);
        *keep = true;
        return node;
    }
    if (!type.isEmpty() && type != QStringLiteral("folder")) return node;
    node.kind = BookmarkNodeKind::Folder;
    if (node.title.isEmpty()) node.title = QStringLiteral("未命名文件夹");
    const QJsonArray children =
        object.value(QStringLiteral("children")).toArray();
    for (const auto& child_value : children) {
        bool child_keep = false;
        BookmarkNode child =
            parse_chromium_node(child_value.toObject(), depth + 1, budget,
                                &child_keep, error);
        if (child_keep) node.children.push_back(std::move(child));
        if (budget->truncated) break;
    }
    *keep = true;
    return node;
}

void count_tree(const BookmarkNode& node, BookmarkTree* tree) {
    if (node.kind == BookmarkNodeKind::Url) {
        ++tree->url_count;
        return;
    }
    ++tree->folder_count;
    for (const auto& child : node.children) count_tree(child, tree);
}

void append_firefox_folder(qint64 parent,
                           const QHash<qint64, QVector<FirefoxBookmarkRow>>& rows,
                           BookmarkNode* folder, int depth, ParseBudget* budget,
                           QSet<qint64>* visiting) {
    if (depth > kBookmarkMaxDepth || budget->truncated) {
        budget->truncated = true;
        return;
    }
    const auto found = rows.constFind(parent);
    if (found == rows.constEnd()) return;
    if (visiting->contains(parent)) {
        budget->truncated = true;
        return;
    }
    visiting->insert(parent);
    for (const auto& row : *found) {
        if (!budget->take()) break;
        if (row.type == 2) {
            BookmarkNode child;
            child.kind = BookmarkNodeKind::Folder;
            child.title = row.title.trimmed();
            if (child.title.isEmpty()) child.title = QStringLiteral("未命名文件夹");
            append_firefox_folder(row.id, rows, &child, depth + 1, budget,
                                  visiting);
            folder->children.push_back(std::move(child));
        } else if (row.type == 1) {
            if (row.url.trimmed().isEmpty()) continue;
            BookmarkNode child;
            child.kind = BookmarkNodeKind::Url;
            child.url = row.url.trimmed();
            child.title = bookmark_title_or_fallback(row.title, child.url);
            folder->children.push_back(std::move(child));
        }
    }
    visiting->remove(parent);
}

void walk_search(const BookmarkNode& folder, const QString& parent_path,
                 const QString& needle, int limit,
                 QVector<BookmarkSearchHit>* out) {
    if (static_cast<int>(out->size()) >= limit) return;
    for (const auto& child : folder.children) {
        if (static_cast<int>(out->size()) >= limit) return;
        if (child.kind == BookmarkNodeKind::Folder) {
            const QString path = bookmark_join_path(parent_path, child.title);
            walk_search(child, path, needle, limit, out);
            continue;
        }
        const QString haystack =
            (child.title + QLatin1Char('\n') + child.url + QLatin1Char('\n') +
             parent_path)
                .toCaseFolded();
        if (!needle.isEmpty() && !haystack.contains(needle)) continue;
        BookmarkSearchHit hit;
        hit.title = child.title;
        hit.url = child.url;
        hit.folder_path = parent_path;
        out->push_back(std::move(hit));
    }
}

void parse_favorites_entries(const QString& directory,
                             const QString& parent_path, int depth,
                             BookmarkNode* folder, ParseBudget* budget) {
    if (depth > kBookmarkMaxDepth || budget->truncated) {
        budget->truncated = true;
        return;
    }
    QDir dir(directory);
    if (!dir.exists()) return;
    const auto entries = dir.entryInfoList(
        QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot | QDir::NoSymLinks,
        QDir::DirsFirst | QDir::Name);
    for (const auto& info : entries) {
        if (budget->truncated) return;
        if (info.isSymLink()) continue;
        if (info.isDir()) {
            if (!budget->take()) return;
            BookmarkNode child;
            child.kind = BookmarkNodeKind::Folder;
            child.title = info.fileName();
            parse_favorites_entries(info.absoluteFilePath(),
                                    bookmark_join_path(parent_path, child.title),
                                    depth + 1, &child, budget);
            folder->children.push_back(std::move(child));
            continue;
        }
        if (info.suffix().compare(QStringLiteral("url"),
                                  Qt::CaseInsensitive) != 0) {
            continue;
        }
        QFile file(info.absoluteFilePath());
        if (!file.open(QIODevice::ReadOnly)) continue;
        const QString url = parse_ie_url_shortcut(file.readAll());
        if (url.isEmpty()) continue;
        if (!budget->take()) return;
        BookmarkNode child;
        child.kind = BookmarkNodeKind::Url;
        child.url = url;
        child.title = info.completeBaseName().trimmed();
        child.title = bookmark_title_or_fallback(child.title, child.url);
        folder->children.push_back(std::move(child));
    }
}

QString unique_firefox_connection() {
    static QAtomicInt counter;
    return QStringLiteral("negone-firefox-%1").arg(counter.fetchAndAddRelaxed(1));
}

bool run_firefox_query(QSqlDatabase& db, bool with_guid,
                       QVector<FirefoxBookmarkRow>* rows, QString* error) {
    QString query_text = QStringLiteral(
        "SELECT b.id, b.parent, b.type, b.position, b.title, p.url, %1 "
        "FROM moz_bookmarks b LEFT JOIN moz_places p ON b.fk = p.id "
        "WHERE b.type IN (1, 2) ORDER BY b.parent, b.position, b.id");
    query_text = query_text.arg(with_guid ? QStringLiteral("b.guid")
                                          : QStringLiteral("''"));
    QSqlQuery query(db);
    query.setForwardOnly(true);
    if (!query.exec(query_text)) {
        if (error != nullptr) *error = query.lastError().text();
        return false;
    }
    while (query.next()) {
        FirefoxBookmarkRow row;
        row.id = query.value(0).toLongLong();
        row.parent = query.value(1).toLongLong();
        row.type = query.value(2).toInt();
        row.position = query.value(3).toInt();
        row.title = query.value(4).toString();
        row.url = query.value(5).toString();
        row.guid = query.value(6).toString();
        rows->push_back(std::move(row));
    }
    return true;
}

}  // namespace

QString bookmark_title_or_fallback(const QString& title, const QString& url) {
    const QString trimmed = title.trimmed();
    if (!trimmed.isEmpty()) return trimmed;
    const QUrl parsed(url, QUrl::TolerantMode);
    if (!parsed.host().isEmpty()) return parsed.host();
    if (!url.trimmed().isEmpty()) return url.trimmed();
    return QStringLiteral("未命名书签");
}

bool is_web_bookmark_url(const QString& url) {
    const QUrl parsed(url, QUrl::TolerantMode);
    if (!parsed.isValid() || parsed.host().isEmpty()) return false;
    const QString scheme = parsed.scheme().toLower();
    return scheme == QStringLiteral("http") || scheme == QStringLiteral("https");
}

int bookmark_direct_child_count(const BookmarkNode& folder) {
    return static_cast<int>(folder.children.size());
}

QString bookmark_join_path(const QString& parent, const QString& child) {
    if (parent.isEmpty()) return child;
    if (child.isEmpty()) return parent;
    return parent + QStringLiteral(" / ") + child;
}

bool parse_chromium_bookmarks(const QByteArray& data, BookmarkTree* out,
                              QString* error) {
    if (error != nullptr) error->clear();
    if (out == nullptr) return false;
    *out = BookmarkTree{};
    out->root.kind = BookmarkNodeKind::Folder;
    QJsonParseError parse_error;
    const QJsonDocument document = QJsonDocument::fromJson(data, &parse_error);
    if (parse_error.error != QJsonParseError::NoError ||
        !document.isObject()) {
        if (error != nullptr) {
            *error = QStringLiteral("Bookmarks JSON 解析失败: %1")
                         .arg(parse_error.errorString());
        }
        return false;
    }
    const QJsonObject roots =
        document.object().value(QStringLiteral("roots")).toObject();
    if (roots.isEmpty()) {
        if (error != nullptr) *error = QStringLiteral("Bookmarks 缺少 roots");
        return false;
    }
    ParseBudget budget;
    const struct RootName {
        const char* key;
        const char* title;
    } root_names[] = {
        {"bookmark_bar", "书签栏"},
        {"other", "其他书签"},
        {"synced", "移动设备书签"},
    };
    for (const auto& name : root_names) {
        const QJsonObject root_object =
            roots.value(QString::fromLatin1(name.key)).toObject();
        if (root_object.isEmpty()) continue;
        bool keep = false;
        BookmarkNode node = parse_chromium_node(root_object, 0, &budget, &keep,
                                                error);
        if (budget.truncated) break;
        if (!keep) continue;
        node.kind = BookmarkNodeKind::Folder;
        if (node.title.isEmpty() || node.title == QStringLiteral("未命名文件夹")) {
            node.title = QString::fromUtf8(name.title);
        }
        out->root.children.push_back(std::move(node));
    }
    // Unknown Chromium variants sometimes put useful roots under additional
    // keys. Keep only known roots above to avoid importing extension/managed
    // metadata.
    out->truncated = budget.truncated;
    out->url_count = 0;
    out->folder_count = 0;
    count_tree(out->root, out);
    return true;
}

bool build_firefox_bookmark_tree(const QVector<FirefoxBookmarkRow>& rows,
                                 BookmarkTree* out, QString* error) {
    if (error != nullptr) error->clear();
    if (out == nullptr) return false;
    *out = BookmarkTree{};
    out->root.kind = BookmarkNodeKind::Folder;
    out->root.title = QStringLiteral("Firefox");

    QVector<FirefoxBookmarkRow> sorted = rows;
    std::sort(sorted.begin(), sorted.end(),
              [](const FirefoxBookmarkRow& a, const FirefoxBookmarkRow& b) {
                  if (a.parent != b.parent) return a.parent < b.parent;
                  if (a.position != b.position) return a.position < b.position;
                  return a.id < b.id;
              });
    QHash<qint64, QVector<FirefoxBookmarkRow>> by_parent;
    for (const auto& row : sorted) by_parent[row.parent].push_back(row);

    // Hide tag/places roots and their subtrees; unwrap Firefox's virtual root.
    QSet<qint64> skipped_ids;
    QSet<QString> skipped_roots = {QStringLiteral("tags________"),
                                   QStringLiteral("places________")};
    qint64 virtual_root_id = -1;
    for (const auto& row : sorted) {
        if (row.type != 2) continue;
        if (skipped_roots.contains(row.guid)) skipped_ids.insert(row.id);
        if (row.guid == QStringLiteral("root________")) {
            virtual_root_id = row.id;
        }
    }
    bool changed = true;
    while (changed) {
        changed = false;
        for (const auto& row : sorted) {
            if (row.type != 2 || skipped_ids.contains(row.id)) continue;
            if (skipped_ids.contains(row.parent)) {
                skipped_ids.insert(row.id);
                changed = true;
            }
        }
    }

    QVector<FirefoxBookmarkRow> top_rows;
    for (const auto& row : sorted) {
        if (virtual_root_id >= 0) {
            if (row.id == virtual_root_id) continue;
            if (row.parent == virtual_root_id || row.parent == 0) {
                top_rows.push_back(row);
            }
        } else if (row.parent == 0) {
            top_rows.push_back(row);
        }
    }
    std::sort(top_rows.begin(), top_rows.end(),
              [](const FirefoxBookmarkRow& a, const FirefoxBookmarkRow& b) {
                  if (a.position != b.position) return a.position < b.position;
                  return a.id < b.id;
              });

    ParseBudget budget;
    QSet<qint64> visiting;
    const auto root_title = [](const FirefoxBookmarkRow& row) {
        if (row.guid == QStringLiteral("toolbar_____")) {
            return QStringLiteral("书签工具栏");
        }
        if (row.guid == QStringLiteral("menu________")) {
            return QStringLiteral("书签菜单");
        }
        if (row.guid == QStringLiteral("unfiled_____")) {
            return QStringLiteral("其他书签");
        }
        if (row.guid == QStringLiteral("mobile______")) {
            return QStringLiteral("移动设备书签");
        }
        const QString title = row.title.trimmed();
        return title.isEmpty() ? QStringLiteral("未命名文件夹") : title;
    };

    for (const auto& row : top_rows) {
        if (skipped_ids.contains(row.id)) continue;
        if (budget.truncated || !budget.take()) break;
        if (row.type == 2) {
            BookmarkNode node;
            node.kind = BookmarkNodeKind::Folder;
            node.title = root_title(row);
            append_firefox_folder(row.id, by_parent, &node, 0, &budget,
                                  &visiting);
            out->root.children.push_back(std::move(node));
        } else if (row.type == 1 && !row.url.trimmed().isEmpty()) {
            BookmarkNode node;
            node.kind = BookmarkNodeKind::Url;
            node.url = row.url.trimmed();
            node.title = bookmark_title_or_fallback(row.title, node.url);
            out->root.children.push_back(std::move(node));
        }
    }
    out->truncated = budget.truncated;
    out->url_count = 0;
    out->folder_count = 0;
    count_tree(out->root, out);
    return true;
}

bool load_firefox_places_file(const QString& path, BookmarkTree* out,
                              QString* error) {
    if (error != nullptr) error->clear();
    if (out == nullptr) return false;
    *out = BookmarkTree{};
    if (!QSqlDatabase::isDriverAvailable(QStringLiteral("QSQLITE"))) {
        if (error != nullptr) *error = QStringLiteral("Qt SQLite 驱动不可用");
        return false;
    }
    const QString connection = unique_firefox_connection();
    QVector<FirefoxBookmarkRow> rows;
    bool query_ok = false;
    QString query_error;
    {
        QSqlDatabase db =
            QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
        db.setDatabaseName(path);
        db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
        if (!db.open()) {
            if (error != nullptr) *error = db.lastError().text();
            db = QSqlDatabase();
            QSqlDatabase::removeDatabase(connection);
            return false;
        }
        if (!run_firefox_query(db, true, &rows, &query_error)) {
            rows.clear();
            query_ok = run_firefox_query(db, false, &rows, &query_error);
        } else {
            query_ok = true;
        }
        db.close();
    }
    QSqlDatabase::removeDatabase(connection);
    if (!query_ok) {
        if (error != nullptr) *error = query_error;
        return false;
    }
    return build_firefox_bookmark_tree(rows, out, error);
}

QString parse_ie_url_shortcut(const QByteArray& data) {
    const QString text = decode_url_shortcut_bytes(data);
    bool in_shortcut = false;
    const auto lines = text.split(QRegularExpression(QStringLiteral("[\r\n]+")));
    for (const auto& raw : lines) {
        const QString line = raw.trimmed();
        if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
            in_shortcut =
                line.mid(1, line.size() - 2).compare(QStringLiteral("InternetShortcut"),
                                                     Qt::CaseInsensitive) == 0;
            continue;
        }
        if (!in_shortcut) continue;
        const int separator = line.indexOf(QLatin1Char('='));
        if (separator <= 0) continue;
        if (line.left(separator).trimmed().compare(QStringLiteral("URL"),
                                                   Qt::CaseInsensitive) == 0) {
            return line.mid(separator + 1).trimmed();
        }
    }
    return {};
}

bool parse_favorites_directory(const QString& directory, BookmarkTree* out,
                               QString* error) {
    if (error != nullptr) error->clear();
    if (out == nullptr) return false;
    *out = BookmarkTree{};
    out->root.kind = BookmarkNodeKind::Folder;
    out->root.title = QStringLiteral("Windows 收藏夹");
    ParseBudget budget;
    parse_favorites_entries(directory, QString(), 0, &out->root, &budget);
    out->truncated = budget.truncated;
    out->url_count = 0;
    out->folder_count = 0;
    count_tree(out->root, out);
    return true;
}

QVector<BookmarkSearchHit> search_bookmark_tree(const BookmarkNode& root,
                                                const QString& query, int limit) {
    QVector<BookmarkSearchHit> hits;
    if (limit <= 0) return hits;
    walk_search(root, QString(), query.trimmed().toCaseFolded(), limit, &hits);
    return hits;
}

}  // namespace fennec::negone
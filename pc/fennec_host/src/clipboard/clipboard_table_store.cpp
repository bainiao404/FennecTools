#include "fennec/host/clipboard/clipboard_table_store.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSaveFile>

#include <algorithm>
#include <utility>

#include "fennec/protocol/constants.h"

namespace fennec::host {
namespace {

QString tableName(ClipboardTableId table) {
    return table == ClipboardTableId::Android ? QStringLiteral("android") : QStringLiteral("pc");
}

QString u64Text(std::uint64_t value) { return QString::number(static_cast<qulonglong>(value)); }

std::uint64_t readU64(const QJsonValue& value) {
    if (value.isString()) return value.toString().toULongLong();
    if (value.isDouble()) return static_cast<std::uint64_t>(value.toDouble());
    return 0;
}

bool displayLess(const ClipboardTableEntry& a, const ClipboardTableEntry& b) {
    if (a.pinned != b.pinned) return a.pinned;
    if (a.created_at_ms != b.created_at_ms) return a.created_at_ms > b.created_at_ms;
    return a.id > b.id;
}

QString normalizedPreviewText(const QByteArray& utf8) {
    QString text = QString::fromUtf8(utf8);
    text.replace(u'\r', u' ');
    text.replace(u'\n', u' ');
    text.replace(u'\t', u' ');
    text = text.simplified();
    if (text.isEmpty()) return QStringLiteral("文本");
    QString clipped;
    clipped.reserve(text.size());
    for (const QChar ch : text) {
        clipped.append(ch);
        if (clipped.toUtf8().size() > ClipboardTableStore::MaxPreviewBytes) {
            clipped.chop(1);
            break;
        }
    }
    return clipped;
}

}  // namespace

ClipboardTableStore::ClipboardTableStore(QString root) : root_(std::move(root)) {}

ClipboardTableStore::~ClipboardTableStore() = default;

bool ClipboardTableStore::validTable(ClipboardTableId table) {
    return table == ClipboardTableId::Pc || table == ClipboardTableId::Android;
}

bool ClipboardTableStore::validKind(ClipboardEntryKind kind) {
    return kind == ClipboardEntryKind::Text || kind == ClipboardEntryKind::Image;
}

int ClipboardTableStore::maxBytesFor(ClipboardEntryKind kind) {
    return kind == ClipboardEntryKind::Text ? MaxTextBytes : MaxImageBytes;
}

ClipboardTableStore::TableState& ClipboardTableStore::state(ClipboardTableId table) {
    return tables_[static_cast<int>(table)];
}

const ClipboardTableStore::TableState& ClipboardTableStore::state(ClipboardTableId table) const {
    return tables_[static_cast<int>(table)];
}

QString ClipboardTableStore::tableDir(ClipboardTableId table) const {
    if (root_.isEmpty()) return {};
    return QDir(root_).filePath(tableName(table));
}

QString ClipboardTableStore::contentPath(ClipboardTableId table,
                                         const ClipboardTableEntry& entry) const {
    const QString dir = tableDir(table);
    if (dir.isEmpty()) return {};
    const QString kind_dir = entry.kind == ClipboardEntryKind::Image ? QStringLiteral("images")
                                                                     : QStringLiteral("text");
    const QString suffix = entry.kind == ClipboardEntryKind::Image ? QStringLiteral("png")
                                                                   : QStringLiteral("txt");
    return QDir(QDir(dir).filePath(kind_dir))
        .filePath(QStringLiteral("%1.%2").arg(entry.id).arg(suffix));
}

void ClipboardTableStore::sort(TableState& table) {
    std::stable_sort(table.entries.begin(), table.entries.end(), displayLess);
}

QVector<std::uint64_t> ClipboardTableStore::trim(ClipboardTableId table_id, TableState& table) {
    QVector<std::uint64_t> evicted;
    auto bytes = [&table]() {
        qint64 total = 0;
        for (const auto& entry : table.entries) total += entry.content.size();
        return total;
    };
    while ((table.entries.size() > MaxEntries || bytes() > MaxTableBytes) &&
           table.entries.size() > 1) {
        auto victim = table.entries.back();
        table.entries.pop_back();
        deleteContentFilesById(table_id, victim.id);
        evicted.push_back(victim.id);
    }
    return evicted;
}

QByteArray ClipboardTableStore::hashContent(const QByteArray& content) {
    return QCryptographicHash::hash(content, QCryptographicHash::Sha256);
}

QString ClipboardTableStore::makeTextPreview(const QByteArray& utf8) {
    return normalizedPreviewText(utf8);
}

QString ClipboardTableStore::makeImagePreview(int size_bytes, int width, int height) {
    const int kb = (size_bytes + 1023) / 1024;
    if (width > 0 && height > 0) {
        return QStringLiteral("图片 %1 KB · %2×%3").arg(kb).arg(width).arg(height);
    }
    return QStringLiteral("图片 %1 KB").arg(kb);
}

std::uint64_t ClipboardTableStore::revision(ClipboardTableId table) const {
    return validTable(table) ? state(table).revision : 0;
}

const QVector<ClipboardTableEntry>& ClipboardTableStore::entries(ClipboardTableId table) const {
    return state(table).entries;
}

const ClipboardTableEntry* ClipboardTableStore::find(ClipboardTableId table,
                                                     std::uint64_t id) const {
    if (!validTable(table) || id == 0) return nullptr;
    for (const auto& entry : state(table).entries) {
        if (entry.id == id) return &entry;
    }
    return nullptr;
}

const ClipboardTableEntry* ClipboardTableStore::current(ClipboardTableId table) const {
    if (!validTable(table)) return nullptr;
    const ClipboardTableEntry* newest = nullptr;
    for (const auto& entry : state(table).entries) {
        if (newest == nullptr || entry.created_at_ms > newest->created_at_ms ||
            (entry.created_at_ms == newest->created_at_ms && entry.id > newest->id)) {
            newest = &entry;
        }
    }
    return newest;
}

int ClipboardTableStore::pinnedCount(ClipboardTableId table) const {
    int count = 0;
    for (const auto& entry : state(table).entries) {
        if (entry.pinned) ++count;
    }
    return count;
}

qint64 ClipboardTableStore::totalBytes(ClipboardTableId table) const {
    qint64 total = 0;
    for (const auto& entry : state(table).entries) total += entry.content.size();
    return total;
}

bool ClipboardTableStore::hasContent(ClipboardTableId table, std::uint64_t id) const {
    const auto* entry = find(table, id);
    return entry != nullptr && !entry->content.isEmpty();
}

ClipboardTableAddResult ClipboardTableStore::addLocal(ClipboardTableId table,
                                                      ClipboardEntryKind kind,
                                                      const QByteArray& content, int width,
                                                      int height,
                                                      std::uint64_t created_at_ms) {
    ClipboardTableAddResult result;
    if (!validTable(table)) {
        result.error = QStringLiteral("表 id 非法");
        return result;
    }
    if (!validKind(kind) || content.isEmpty()) {
        result.error = QStringLiteral("剪贴板内容为空或类型非法");
        return result;
    }
    if (content.size() > maxBytesFor(kind)) {
        result.error = QStringLiteral("剪贴板内容超过单条上限");
        return result;
    }
    auto& st = state(table);
    const QByteArray digest = hashContent(content);

    ClipboardTableEntry* same = nullptr;
    for (auto& entry : st.entries) {
        if (entry.sha256.size() == static_cast<std::size_t>(digest.size()) &&
            std::equal(entry.sha256.begin(), entry.sha256.end(),
                       reinterpret_cast<const std::uint8_t*>(digest.constData()))) {
            same = &entry;
            break;
        }
    }

    if (same != nullptr) {
        const ClipboardEntryKind old_kind = same->kind;
        same->kind = kind;
        same->created_at_ms = created_at_ms;
        same->size_bytes = static_cast<std::uint32_t>(content.size());
        same->width = static_cast<std::uint16_t>(std::clamp(width, 0, 65535));
        same->height = static_cast<std::uint16_t>(std::clamp(height, 0, 65535));
        same->content = content;
        same->preview = kind == ClipboardEntryKind::Text
                            ? makeTextPreview(content)
                            : makeImagePreview(content.size(), width, height);
        if (old_kind != kind) deleteContentFiles(table, *same);
        if (!writeContentFile(table, *same)) {
            result.error = QStringLiteral("写入剪贴板内容文件失败");
            return result;
        }
        st.revision++;
        sort(st);
        saveMeta(table);
        result.ok = true;
        result.id = same->id;
        result.deduped = true;
        return result;
    }

    ClipboardTableEntry entry;
    entry.id = st.next_id++;
    entry.kind = kind;
    entry.created_at_ms = created_at_ms;
    entry.size_bytes = static_cast<std::uint32_t>(content.size());
    entry.width = static_cast<std::uint16_t>(std::clamp(width, 0, 65535));
    entry.height = static_cast<std::uint16_t>(std::clamp(height, 0, 65535));
    entry.preview = kind == ClipboardEntryKind::Text
                        ? makeTextPreview(content)
                        : makeImagePreview(content.size(), width, height);
    entry.content = content;
    std::copy(digest.begin(), digest.end(),
              reinterpret_cast<char*>(entry.sha256.data()));
    st.entries.push_back(entry);
    st.revision++;
    sort(st);
    // Content is already counted in trim(), so a huge (but legal) PNG is still bounded.
    result.evicted = trim(table, st);
    for (auto& candidate : st.entries) {
        if (candidate.id == entry.id) {
            if (!writeContentFile(table, candidate)) {
                result.error = QStringLiteral("写入剪贴板内容文件失败");
                return result;
            }
            break;
        }
    }
    saveMeta(table);
    result.ok = true;
    result.id = entry.id;
    return result;
}

bool ClipboardTableStore::setPinned(ClipboardTableId table, std::uint64_t id, bool pinned,
                                    QString* error) {
    if (!validTable(table)) return false;
    auto& st = state(table);
    for (auto& entry : st.entries) {
        if (entry.id != id) continue;
        if (pinned == entry.pinned) return true;
        if (pinned && pinnedCount(table) >= MaxPinned) {
            if (error != nullptr) *error = QStringLiteral("置顶条数已达上限 20");
            return false;
        }
        entry.pinned = pinned;
        st.revision++;
        sort(st);
        saveMeta(table);
        return true;
    }
    if (error != nullptr) *error = QStringLiteral("条目不存在");
    return false;
}

bool ClipboardTableStore::remove(ClipboardTableId table, std::uint64_t id) {
    if (!validTable(table)) return false;
    auto& st = state(table);
    for (int i = 0; i < st.entries.size(); ++i) {
        if (st.entries[i].id != id) continue;
        deleteContentFiles(table, st.entries[i]);
        st.entries.removeAt(i);
        st.revision++;
        saveMeta(table);
        return true;
    }
    return false;
}

bool ClipboardTableStore::clear(ClipboardTableId table) {
    if (!validTable(table)) return false;
    auto& st = state(table);
    for (const auto& entry : st.entries) deleteContentFiles(table, entry);
    st.entries.clear();
    st.revision++;
    saveMeta(table);
    return true;
}

bool ClipboardTableStore::replaceMirror(ClipboardTableId table, std::uint64_t revision,
                                        const QVector<ClipboardTableEntry>& metadata,
                                        QString* error) {
    if (!validTable(table)) return false;
    auto& st = state(table);
    const auto old_entries = st.entries;
    QVector<ClipboardTableEntry> next;
    next.reserve(metadata.size());
    for (const auto& meta : metadata) {
        if (meta.id == 0 || !validKind(meta.kind) || meta.size_bytes > static_cast<std::uint32_t>(maxBytesFor(meta.kind))) {
            if (error != nullptr) *error = QStringLiteral("镜像条目元数据非法");
            return false;
        }
        ClipboardTableEntry entry = meta;
        entry.content.clear();
        for (const auto& old : old_entries) {
            if (old.sha256 == entry.sha256 && !old.content.isEmpty()) {
                entry.content = old.content;
                break;
            }
        }
        if (!entry.content.isEmpty()) {
            entry.size_bytes = static_cast<std::uint32_t>(entry.content.size());
        }
        next.push_back(entry);
    }

    // Remove files that no longer match any live id/hash pair. Reused content is
    // rewritten under its new id when needed.
    for (const auto& old : old_entries) {
        bool keep = false;
        for (const auto& entry : next) {
            if (entry.id == old.id && entry.sha256 == old.sha256) {
                keep = true;
                break;
            }
        }
        if (!keep) deleteContentFiles(table, old);
    }
    st.entries = std::move(next);
    st.revision = revision;
    sort(st);
    for (auto& entry : st.entries) {
        if (!entry.content.isEmpty()) writeContentFile(table, entry);
    }
    saveMeta(table);
    return true;
}

bool ClipboardTableStore::applyMirrorDelta(ClipboardTableId table, std::uint64_t revision,
                                           std::uint8_t action, std::uint64_t id,
                                           const ClipboardTableEntry* metadata, QString* error,
                                           bool* need_snapshot) {
    if (!validTable(table)) return false;
    if (need_snapshot != nullptr) *need_snapshot = false;
    auto& st = state(table);
    using namespace fennec::protocol::clipboard_table;
    switch (action) {
        case delta_action::Add:
        case delta_action::Update:
        case delta_action::Pin:
        case delta_action::Unpin: {
            if (metadata == nullptr || id == 0 || metadata->id != id ||
                !validKind(metadata->kind)) {
                if (error != nullptr) *error = QStringLiteral("镜像增量元数据非法");
                return false;
            }
            ClipboardTableEntry* target = nullptr;
            for (auto& entry : st.entries) {
                if (entry.id == id) {
                    target = &entry;
                    break;
                }
            }
            if (target == nullptr) {
                ClipboardTableEntry entry = *metadata;
                entry.content.clear();
                for (const auto& old : st.entries) {
                    if (old.sha256 == entry.sha256 && !old.content.isEmpty()) {
                        entry.content = old.content;
                        break;
                    }
                }
                st.entries.push_back(entry);
                target = &st.entries.last();
            } else {
                const bool hash_changed = target->sha256 != metadata->sha256;
                if (hash_changed) deleteContentFiles(table, *target);
                const QByteArray cached = hash_changed ? QByteArray() : target->content;
                *target = *metadata;
                target->content = cached;
                if (hash_changed && target->content.isEmpty()) {
                    for (const auto& old : st.entries) {
                        if (old.id != target->id && old.sha256 == target->sha256 &&
                            !old.content.isEmpty()) {
                            target->content = old.content;
                            break;
                        }
                    }
                }
            }
            if (action == delta_action::Pin) target->pinned = true;
            if (action == delta_action::Unpin) target->pinned = false;
            if (!target->content.isEmpty()) {
                target->size_bytes = static_cast<std::uint32_t>(target->content.size());
                writeContentFile(table, *target);
            }
            break;
        }
        case delta_action::Remove: {
            if (id == 0) {
                if (error != nullptr) *error = QStringLiteral("REMOVE id 为 0");
                return false;
            }
            for (int i = 0; i < st.entries.size(); ++i) {
                if (st.entries[i].id == id) {
                    deleteContentFiles(table, st.entries[i]);
                    st.entries.removeAt(i);
                    break;
                }
            }
            break;
        }
        case delta_action::Clear:
            for (const auto& entry : st.entries) deleteContentFiles(table, entry);
            st.entries.clear();
            break;
        case delta_action::Trim:
        case delta_action::Reset:
            if (need_snapshot != nullptr) *need_snapshot = true;
            return true;
        default:
            if (error != nullptr) *error = QStringLiteral("未知增量动作");
            return false;
    }
    st.revision = revision;
    sort(st);
    saveMeta(table);
    return true;
}

bool ClipboardTableStore::storeContent(ClipboardTableId table, std::uint64_t id,
                                       const QByteArray& content, QString* error) {
    if (!validTable(table) || content.isEmpty()) {
        if (error != nullptr) *error = QStringLiteral("内容为空");
        return false;
    }
    auto& st = state(table);
    for (auto& entry : st.entries) {
        if (entry.id != id) continue;
        if (content.size() > maxBytesFor(entry.kind)) {
            if (error != nullptr) *error = QStringLiteral("内容超过单条上限");
            return false;
        }
        const QByteArray digest = hashContent(content);
        if (!std::equal(entry.sha256.begin(), entry.sha256.end(),
                        reinterpret_cast<const std::uint8_t*>(digest.constData()))) {
            if (error != nullptr) *error = QStringLiteral("内容 SHA-256 不匹配");
            return false;
        }
        entry.content = content;
        entry.size_bytes = static_cast<std::uint32_t>(content.size());
        if (entry.preview.isEmpty()) {
            entry.preview = entry.kind == ClipboardEntryKind::Text
                                ? makeTextPreview(content)
                                : makeImagePreview(content.size(), entry.width, entry.height);
        }
        if (!writeContentFile(table, entry)) {
            if (error != nullptr) *error = QStringLiteral("写入内容文件失败");
            return false;
        }
        saveMeta(table);
        return true;
    }
    if (error != nullptr) *error = QStringLiteral("条目不存在");
    return false;
}

void ClipboardTableStore::deleteContentFiles(ClipboardTableId table,
                                             const ClipboardTableEntry& entry) {
    deleteContentFilesById(table, entry.id);
}

void ClipboardTableStore::deleteContentFilesById(ClipboardTableId table, std::uint64_t id) {
    const QString dir = tableDir(table);
    if (dir.isEmpty()) return;
    QFile::remove(QDir(QDir(dir).filePath(QStringLiteral("images")))
                      .filePath(QStringLiteral("%1.png").arg(id)));
    QFile::remove(QDir(QDir(dir).filePath(QStringLiteral("text")))
                      .filePath(QStringLiteral("%1.txt").arg(id)));
}

bool ClipboardTableStore::writeContentFile(ClipboardTableId table, ClipboardTableEntry& entry) {
    if (!persistent()) return true;
    const QString path = contentPath(table, entry);
    if (path.isEmpty()) return true;
    const QFileInfo info(path);
    if (!QDir().mkpath(info.absolutePath())) return false;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
    if (file.write(entry.content) != entry.content.size()) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

bool ClipboardTableStore::saveMeta(ClipboardTableId table) {
    if (!persistent()) return true;
    const QString dir_path = tableDir(table);
    if (!QDir().mkpath(dir_path)) return false;
    const auto& st = state(table);
    QJsonArray items;
    for (const auto& entry : st.entries) {
        QJsonObject item;
        item.insert(QStringLiteral("id"), u64Text(entry.id));
        item.insert(QStringLiteral("kind"),
                    entry.kind == ClipboardEntryKind::Image ? QStringLiteral("image")
                                                            : QStringLiteral("text"));
        item.insert(QStringLiteral("pinned"), entry.pinned);
        item.insert(QStringLiteral("createdAtMs"), u64Text(entry.created_at_ms));
        item.insert(QStringLiteral("sizeBytes"), static_cast<double>(entry.size_bytes));
        item.insert(QStringLiteral("width"), static_cast<int>(entry.width));
        item.insert(QStringLiteral("height"), static_cast<int>(entry.height));
        item.insert(QStringLiteral("sha256"),
                    QString::fromLatin1(
                        QByteArray(reinterpret_cast<const char*>(entry.sha256.data()), 32).toHex()));
        item.insert(QStringLiteral("preview"), entry.preview);
        items.append(item);
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("table"), tableName(table));
    root.insert(QStringLiteral("revision"), u64Text(st.revision));
    root.insert(QStringLiteral("nextId"), u64Text(st.next_id));
    root.insert(QStringLiteral("entries"), items);

    QSaveFile file(QDir(dir_path).filePath(QStringLiteral("table.json")));
    if (!file.open(QIODevice::WriteOnly)) return false;
    const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Compact);
    if (file.write(payload) != payload.size()) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

bool ClipboardTableStore::loadTable(ClipboardTableId table, QString* error) {
    auto& st = state(table);
    st = TableState{};
    if (!persistent()) return true;
    const QString dir_path = tableDir(table);
    if (!QDir().mkpath(dir_path)) {
        if (error != nullptr) *error += QStringLiteral("%1: 无法创建目录\n").arg(tableName(table));
        return false;
    }
    QFile file(QDir(dir_path).filePath(QStringLiteral("table.json")));
    if (!file.exists()) return true;
    if (!file.open(QIODevice::ReadOnly)) {
        if (error != nullptr) *error += QStringLiteral("%1: 无法读取 table.json\n").arg(tableName(table));
        return false;
    }
    QJsonParseError parse{};
    const auto document = QJsonDocument::fromJson(file.readAll(), &parse);
    if (parse.error != QJsonParseError::NoError || !document.isObject()) {
        file.close();
        QFile::remove(file.fileName() + QStringLiteral(".bak"));
        QFile::rename(file.fileName(), file.fileName() + QStringLiteral(".bak"));
        if (error != nullptr) {
            *error += QStringLiteral("%1: table.json 损坏，已备份为空表\n").arg(tableName(table));
        }
        return false;
    }
    const auto root = document.object();
    if (root.value(QStringLiteral("version")).toInt() != 1) {
        if (error != nullptr) *error += QStringLiteral("%1: table.json 版本不支持\n").arg(tableName(table));
        return false;
    }
    st.revision = readU64(root.value(QStringLiteral("revision")));
    st.next_id = std::max<std::uint64_t>(1, readU64(root.value(QStringLiteral("nextId"))));
    const auto items = root.value(QStringLiteral("entries")).toArray();
    for (const auto& value : items) {
        if (!value.isObject()) continue;
        const auto obj = value.toObject();
        ClipboardTableEntry entry;
        entry.id = readU64(obj.value(QStringLiteral("id")));
        if (entry.id == 0) continue;
        entry.kind = obj.value(QStringLiteral("kind")).toString() == QStringLiteral("image")
                         ? ClipboardEntryKind::Image
                         : ClipboardEntryKind::Text;
        entry.pinned = obj.value(QStringLiteral("pinned")).toBool();
        entry.created_at_ms = readU64(obj.value(QStringLiteral("createdAtMs")));
        entry.size_bytes = static_cast<std::uint32_t>(
            obj.value(QStringLiteral("sizeBytes")).toDouble());
        entry.width = static_cast<std::uint16_t>(obj.value(QStringLiteral("width")).toInt());
        entry.height = static_cast<std::uint16_t>(obj.value(QStringLiteral("height")).toInt());
        const QByteArray digest =
            QByteArray::fromHex(obj.value(QStringLiteral("sha256")).toString().toLatin1());
        if (digest.size() != 32) continue;
        std::copy(digest.begin(), digest.end(),
                  reinterpret_cast<char*>(entry.sha256.data()));
        entry.preview = obj.value(QStringLiteral("preview")).toString();
        st.next_id = std::max(st.next_id, entry.id + 1);

        const QString path = contentPath(table, entry);
        QFile content(path);
        if (content.exists() && content.open(QIODevice::ReadOnly)) {
            entry.content = content.readAll();
            const QByteArray actual = hashContent(entry.content);
            if (actual != digest) {
                entry.content.clear();
                QFile::remove(path);
            } else {
                entry.size_bytes = static_cast<std::uint32_t>(entry.content.size());
            }
        }
        st.entries.push_back(entry);
        if (st.entries.size() > MaxEntries) break;
    }
    sort(st);
    trim(table, st);
    return true;
}

bool ClipboardTableStore::load(QString* error) {
    if (!persistent()) return true;
    bool ok = true;
    ok = loadTable(ClipboardTableId::Pc, error) && ok;
    ok = loadTable(ClipboardTableId::Android, error) && ok;
    saveMeta(ClipboardTableId::Pc);
    saveMeta(ClipboardTableId::Android);
    return ok;
}

}  // namespace fennec::host
#include "fennec/domain/folders/folder_sync_models.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QSaveFile>
#include <QStorageInfo>

#include <algorithm>
#include <map>
#include <utility>

namespace fennec::domain {
namespace {

constexpr int kMaxDepth = static_cast<int>(fennec::protocol::sync::MaxPathDepth);

const QStringList& executable_extensions() {
    static const QStringList kExt = {
        QStringLiteral("exe"), QStringLiteral("bat"), QStringLiteral("cmd"),
        QStringLiteral("com"), QStringLiteral("msi"), QStringLiteral("ps1"),
        QStringLiteral("vbs"), QStringLiteral("js"),  QStringLiteral("scr"),
        QStringLiteral("lnk"), QStringLiteral("jar"), QStringLiteral("py"),
        QStringLiteral("sh"),  QStringLiteral("reg"), QStringLiteral("dll"),
        QStringLiteral("cpl"), QStringLiteral("hta"), QStringLiteral("wsf")};
    return kExt;
}

const QStringList& reserved_device_names() {
    static const QStringList kNames = {
        QStringLiteral("CON"), QStringLiteral("PRN"), QStringLiteral("AUX"),
        QStringLiteral("NUL"),
        QStringLiteral("COM1"), QStringLiteral("COM2"), QStringLiteral("COM3"),
        QStringLiteral("COM4"), QStringLiteral("COM5"), QStringLiteral("COM6"),
        QStringLiteral("COM7"), QStringLiteral("COM8"), QStringLiteral("COM9"),
        QStringLiteral("LPT1"), QStringLiteral("LPT2"), QStringLiteral("LPT3"),
        QStringLiteral("LPT4"), QStringLiteral("LPT5"), QStringLiteral("LPT6"),
        QStringLiteral("LPT7"), QStringLiteral("LPT8"), QStringLiteral("LPT9")};
    return kNames;
}

bool valid_segment(const QString& segment) {
    if (segment.isEmpty() || segment == QLatin1String(".") ||
        segment == QLatin1String("..")) {
        return false;
    }
    if (segment.contains(QLatin1Char(':')) || segment.contains(QLatin1Char('\\'))) {
        return false;
    }
    if (segment.endsWith(QLatin1Char('.')) || segment.endsWith(QLatin1Char(' ')) ||
        segment.startsWith(QLatin1Char(' '))) {
        return false;
    }
    if (segment.toUtf8().size() >
        static_cast<int>(fennec::protocol::folder::EntryNameMaxBytes)) {
        return false;
    }
    const QString base = segment.section(QLatin1Char('.'), 0, 0).toUpper();
    if (reserved_device_names().contains(base)) return false;
    return true;
}

bool safe_relative(const QString& relative) {
    if (relative.isEmpty()) return false;
    if (relative.startsWith(QLatin1Char('/')) || relative.startsWith(QLatin1Char('\\'))) {
        return false;
    }
    const QStringList segments = relative.split(QLatin1Char('/'), Qt::KeepEmptyParts);
    if (segments.size() > kMaxDepth) return false;
    for (const auto& segment : segments) {
        if (!valid_segment(segment)) return false;
    }
    return true;
}

QString normalize_existing(const QString& path) {
    QFileInfo info(path);
    const QString canonical = info.canonicalFilePath();
    if (!canonical.isEmpty()) return QDir::fromNativeSeparators(canonical);
    return QDir::fromNativeSeparators(QDir::cleanPath(path));
}

}  // namespace

bool is_reserved_sync_name(const QString& name) {
    return name == QLatin1String(".stsync") || name == QLatin1String(".trash");
}

bool is_sync_executable_path(const QString& path) {
    const QString suffix = QFileInfo(path).suffix().toLower();
    return executable_extensions().contains(suffix);
}

FolderSyncScanResult scan_folder_sync_root(const QString& root_path) {
    FolderSyncScanResult result;
    const QFileInfo root_info(root_path);
    if (!root_info.isDir() || root_info.isSymLink()) return result;

    struct StackItem {
        QString absolute;
        QString relative;
        int depth = 0;
    };

    std::map<QString, QString> seen_paths;  // lower-case relative -> actual relative
    QVector<StackItem> stack{{root_info.absoluteFilePath(), QString(), 0}};
    while (!stack.isEmpty()) {
        const auto item = stack.takeLast();
        QDir dir(item.absolute);
        const auto infos = dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot);
        for (const auto& info : infos) {
            const QString name = info.fileName();
            if (info.isHidden() || info.isSymLink() || info.isRoot()) continue;
            if (is_reserved_sync_name(name)) continue;
            if (!valid_segment(name)) continue;

            const QString rel = item.relative.isEmpty()
                                    ? name
                                    : item.relative + QLatin1Char('/') + name;
            const QString lower = rel.toLower();
            auto existing = seen_paths.find(lower);
            if (existing != seen_paths.end() && existing->second != rel) {
                result.case_collision = true;
                continue;
            }
            seen_paths.insert_or_assign(lower, rel);

            FolderSyncEntry entry;
            entry.path = rel;
            entry.is_dir = info.isDir();
            entry.size = entry.is_dir ? 0 : static_cast<qint64>(info.size());
            entry.mtime_ms = entry.is_dir ? 0 : info.lastModified().toMSecsSinceEpoch();
            result.entries.push_back(entry);
            if (result.entries.size() >= fennec::protocol::sync::MaxEntries) {
                result.truncated = true;
                return result;
            }
            if (entry.is_dir && item.depth + 1 < kMaxDepth) {
                stack.push_back({info.absoluteFilePath(), rel, item.depth + 1});
            }
        }
    }

    std::sort(result.entries.begin(), result.entries.end(),
              [](const FolderSyncEntry& a, const FolderSyncEntry& b) {
                  if (a.is_dir != b.is_dir) return a.is_dir;
                  const int cmp = QString::compare(a.path, b.path, Qt::CaseInsensitive);
                  if (cmp != 0) return cmp < 0;
                  return a.path.compare(b.path, Qt::CaseSensitive) < 0;
              });
    return result;
}

std::optional<QString> resolve_sync_path(const QString& root_path, const QString& relative) {
    if (!safe_relative(relative)) return std::nullopt;
    const QFileInfo root_info(root_path);
    if (!root_info.isDir() || root_info.isSymLink()) return std::nullopt;
    const QString root_canonical = root_info.canonicalFilePath();
    if (root_canonical.isEmpty()) return std::nullopt;

    QString walked = root_canonical;
    const QStringList segments = relative.split(QLatin1Char('/'), Qt::KeepEmptyParts);
    for (const auto& segment : segments) {
        walked = QDir(walked).filePath(segment);
        const QFileInfo info(walked);
        if (info.isSymLink()) return std::nullopt;
    }

    const QString candidate = QDir(root_canonical).filePath(relative);
    const QFileInfo info(candidate);
    if (info.exists()) {
        const QString canonical = info.canonicalFilePath();
        if (canonical.isEmpty()) return std::nullopt;
        const QString normalized_root = QDir::fromNativeSeparators(root_canonical);
        const QString normalized = QDir::fromNativeSeparators(canonical);
        const QString prefix = normalized_root + QLatin1Char('/');
        if (normalized.compare(normalized_root, Qt::CaseInsensitive) != 0 &&
            !normalized.startsWith(prefix, Qt::CaseInsensitive)) {
            return std::nullopt;
        }
        return canonical;
    }

    // Non-existing target: validate each existing parent is inside the root and not a link.
    QString existing_parent = QDir::fromNativeSeparators(QDir::cleanPath(candidate));
    while (true) {
        const QFileInfo parent_info(existing_parent);
        if (parent_info.exists()) {
            if (parent_info.isSymLink()) return std::nullopt;
            const QString canonical = parent_info.canonicalFilePath();
            if (canonical.isEmpty()) return std::nullopt;
            const QString normalized_root = QDir::fromNativeSeparators(root_canonical);
            const QString normalized = QDir::fromNativeSeparators(canonical);
            const QString prefix = normalized_root + QLatin1Char('/');
            if (normalized.compare(normalized_root, Qt::CaseInsensitive) != 0 &&
                !normalized.startsWith(prefix, Qt::CaseInsensitive)) {
                return std::nullopt;
            }
            break;
        }
        const QString parent_dir = parent_info.dir().path();
        if (parent_dir == existing_parent) return std::nullopt;
        existing_parent = parent_dir;
    }
    return QDir::fromNativeSeparators(QDir::cleanPath(candidate));
}

QByteArray sha256_file(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    constexpr qint64 kChunk = 1 << 20;
    while (!file.atEnd()) {
        const QByteArray block = file.read(kChunk);
        if (block.isEmpty()) return {};
        hash.addData(block);
    }
    return hash.result();
}

bool read_file_chunk(const QString& path, qint64 offset, QByteArray* out) {
    if (out == nullptr || offset < 0) return false;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return false;
    if (!file.seek(offset)) return false;
    *out = file.read(fennec::protocol::sync::MaxFileChunkBytes);
    return true;
}

std::optional<QString> sync_temp_path(const QString& root_path, const QString& token) {
    QDir root(root_path);
    if (!root.mkpath(QStringLiteral(".stsync"))) return std::nullopt;
    return QDir::fromNativeSeparators(root.filePath(QStringLiteral(".stsync/%1.part").arg(token)));
}

bool append_sync_temp(const QString& path, const QByteArray& data) {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Append)) return false;
    return file.write(data) == data.size();
}

bool replace_file_from_temp(const QString& temp_path, const QString& target_path,
                            qint64 mtime_ms, QString* error) {
    QFileInfo target_info(target_path);
    QString backup;
    if (target_info.exists()) {
        backup = target_path + QStringLiteral(".stbak");
        QFile::remove(backup);
        if (!QFile::rename(target_path, backup)) {
            if (error != nullptr) *error = QStringLiteral("cannot rename old file");
            return false;
        }
    }
    if (!QFile::rename(temp_path, target_path)) {
        if (!backup.isEmpty() && !QFile::rename(backup, target_path)) {
            if (error != nullptr) *error = QStringLiteral("rename failed and backup restore failed");
        } else if (error != nullptr) {
            *error = QStringLiteral("rename failed");
        }
        return false;
    }
    if (!backup.isEmpty()) QFile::remove(backup);
    if (mtime_ms > 0) {
        QFile file(target_path);
        if (file.open(QIODevice::ReadWrite)) {
            file.setFileTime(QDateTime::fromMSecsSinceEpoch(mtime_ms), QFileDevice::FileModificationTime);
        }
    }
    return true;
}

bool delete_sync_path(const QString& path) {
    QFileInfo info(path);
    if (!info.exists()) return true;
    if (info.isDir()) {
        QDir dir(path);
        if (!dir.isEmpty()) return false;
        return dir.rmdir(path);
    }
    return QFile::remove(path);
}

bool ensure_sync_parents(const QString& path, QString* error) {
    QDir dir = QFileInfo(path).dir();
    if (dir.exists()) return true;
    if (!dir.mkpath(QStringLiteral("."))) {
        if (error != nullptr) *error = QStringLiteral("mkdir parents failed");
        return false;
    }
    return true;
}

bool has_enough_disk_space(const QString& root_path, qint64 required_bytes) {
    const QStorageInfo storage(root_path);
    if (!storage.isValid() || storage.bytesAvailable() < 0) return true;
    return storage.bytesAvailable() >= required_bytes + (512LL << 20);
}

}  // namespace fennec::domain
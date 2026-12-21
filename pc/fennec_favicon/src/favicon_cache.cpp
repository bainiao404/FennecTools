#include "fennec/favicon/favicon_cache.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

#include <algorithm>
#include <vector>

namespace fennec::favicon {

FaviconCache::FaviconCache(QString directory)
    : directory_(std::move(directory)) {}

QString FaviconCache::file_path(const QString& cache_key) const {
    if (directory_.isEmpty() || cache_key.isEmpty()) return {};
    const QByteArray digest = QCryptographicHash::hash(
        cache_key.toUtf8(), QCryptographicHash::Sha256);
    return QDir(directory_).filePath(QString::fromLatin1(digest.toHex()) +
                                     QStringLiteral(".png"));
}

QByteArray FaviconCache::load(const QString& cache_key) const {
    const QString path = file_path(cache_key);
    if (path.isEmpty()) return {};
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    if (file.size() <= 0 || file.size() > 1024 * 1024) return {};
    return file.readAll();
}

bool FaviconCache::store(const QString& cache_key, const QByteArray& png) {
    if (cache_key.isEmpty() || png.isEmpty()) return false;
    if (!QDir().mkpath(directory_)) return false;
    const QString path = file_path(cache_key);
    if (path.isEmpty()) return false;

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
    if (file.write(png) != png.size()) {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

bool FaviconCache::remove(const QString& cache_key) {
    const QString path = file_path(cache_key);
    return !path.isEmpty() && QFile::remove(path);
}

void FaviconCache::clear() {
    if (directory_.isEmpty()) return;
    QDir directory(directory_);
    if (directory.exists()) directory.removeRecursively();
    QDir().mkpath(directory_);
}

bool FaviconCache::is_fresh(const QString& cache_key, int ttl_days) const {
    if (ttl_days <= 0) return false;
    const QString path = file_path(cache_key);
    if (path.isEmpty()) return false;
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) return false;
    const qint64 age_seconds =
        info.lastModified().toUTC().secsTo(QDateTime::currentDateTimeUtc());
    // A future timestamp (clock adjustment, copied file) is treated as fresh.
    return age_seconds <= qint64(ttl_days) * 24 * 60 * 60;
}

fennec::addon::FaviconStats FaviconCache::stats() const {
    fennec::addon::FaviconStats result;
    if (directory_.isEmpty()) return result;
    const QDir directory(directory_);
    const QFileInfoList files =
        directory.entryInfoList({QStringLiteral("*.png")}, QDir::Files);
    result.entries = static_cast<int>(files.size());
    for (const QFileInfo& file : files) result.bytes += file.size();
    return result;
}

void FaviconCache::cleanup(int max_entries, qint64 max_bytes,
                           int max_age_days) {
    if (directory_.isEmpty()) return;
    const QDir directory(directory_);
    QFileInfoList files =
        directory.entryInfoList({QStringLiteral("*.png")}, QDir::Files);
    if (files.isEmpty()) return;

    const QDateTime now = QDateTime::currentDateTimeUtc();
    std::vector<QFileInfo> kept;
    kept.reserve(static_cast<size_t>(files.size()));
    qint64 total_bytes = 0;

    for (const QFileInfo& file : files) {
        const qint64 age_seconds =
            file.lastModified().toUTC().secsTo(now);
        if (max_age_days > 0 && age_seconds > qint64(max_age_days) * 24 * 60 * 60) {
            QFile::remove(file.absoluteFilePath());
            continue;
        }
        total_bytes += file.size();
        kept.push_back(file);
    }

    if (max_entries <= 0) max_entries = 1;
    if (max_bytes <= 0) max_bytes = 1;
    if (static_cast<int>(kept.size()) <= max_entries && total_bytes <= max_bytes) {
        return;
    }

    std::sort(kept.begin(), kept.end(),
              [](const QFileInfo& left, const QFileInfo& right) {
                  return left.lastModified() < right.lastModified();
              });
    int remaining = static_cast<int>(kept.size());
    for (const QFileInfo& file : kept) {
        if (remaining <= max_entries && total_bytes <= max_bytes) break;
        if (QFile::remove(file.absoluteFilePath())) {
            total_bytes -= file.size();
            --remaining;
        }
    }
}

}  // namespace fennec::favicon
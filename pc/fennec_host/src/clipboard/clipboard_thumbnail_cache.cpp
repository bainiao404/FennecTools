#include "fennec/host/clipboard/clipboard_thumbnail_cache.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QImageWriter>
#include <QSaveFile>

#include <algorithm>

namespace fennec::host {
namespace {

constexpr int kMaxMemoryEntries = 256;
constexpr int kMaxDiskFiles = 512;

QString shaKey(const QByteArray& sha256, const QByteArray& image_png) {
    QByteArray effective = sha256;
    if (effective.size() != 32) {
        effective = QCryptographicHash::hash(image_png, QCryptographicHash::Sha256);
    }
    return QString::fromLatin1(effective.toHex());
}

}  // namespace

ClipboardThumbnailCache::ClipboardThumbnailCache(QString root) : root_(std::move(root)) {
    if (!root_.isEmpty()) {
        QDir().mkpath(QDir(root_).filePath(QStringLiteral("thumbs")));
        prune();
    }
}

QString ClipboardThumbnailCache::cachePath(const QString& key, int max_edge) const {
    if (root_.isEmpty()) return {};
    return QDir(QDir(root_).filePath(QStringLiteral("thumbs")))
        .filePath(QStringLiteral("%1-%2.png").arg(key, QString::number(max_edge)));
}

QByteArray ClipboardThumbnailCache::png(const QByteArray& sha256, const QByteArray& image_png,
                                        int max_edge) {
    if (image_png.isEmpty()) return {};
    const int edge = std::clamp(max_edge, 32, 1024);
    const QString base_key = shaKey(sha256, image_png);
    const QString key = base_key + QStringLiteral("-") + QString::number(edge);
    if (const auto it = memory_.constFind(key); it != memory_.constEnd()) return it.value();

    const QString path = cachePath(base_key, edge);
    if (!path.isEmpty()) {
        QFile file(path);
        if (file.exists() && file.size() > 0 && file.open(QIODevice::ReadOnly)) {
            const QByteArray cached = file.readAll();
            if (!cached.isEmpty()) {
                if (memory_.size() >= kMaxMemoryEntries) memory_.clear();
                memory_.insert(key, cached);
                return cached;
            }
        }
    }

    QBuffer input;
    input.setData(image_png);
    if (!input.open(QIODevice::ReadOnly)) return {};
    QImageReader reader(&input, "PNG");
    reader.setAutoTransform(true);
    const QSize original = reader.size();
    if (original.isValid() && !original.isEmpty() &&
        (original.width() > edge || original.height() > edge)) {
        reader.setScaledSize(original.scaled(QSize(edge, edge), Qt::KeepAspectRatio));
    }
    const QImage image = reader.read();
    if (image.isNull()) return {};

    QByteArray out_bytes;
    QBuffer output(&out_bytes);
    if (!output.open(QIODevice::WriteOnly)) return {};
    QImageWriter writer(&output, "PNG");
    if (!writer.write(image)) return {};

    if (memory_.size() >= kMaxMemoryEntries) memory_.clear();
    memory_.insert(key, out_bytes);
    if (!path.isEmpty()) {
        QSaveFile file(path);
        if (file.open(QIODevice::WriteOnly)) {
            file.write(out_bytes);
            file.commit();
        }
    }
    return out_bytes;
}

void ClipboardThumbnailCache::prune() {
    if (root_.isEmpty()) return;
    QDir dir(QDir(root_).filePath(QStringLiteral("thumbs")));
    QFileInfoList files = dir.entryInfoList({QStringLiteral("*.png")}, QDir::Files, QDir::Time);
    const int remove_count = files.size() - kMaxDiskFiles;
    for (int i = 0; i < remove_count; ++i) {
        QFile::remove(files.at(files.size() - 1 - i).absoluteFilePath());
    }
}

}  // namespace fennec::host
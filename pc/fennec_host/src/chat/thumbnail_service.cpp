#include "fennec/host/chat/thumbnail_service.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QSaveFile>

#include <algorithm>

namespace fennec::host {
namespace {

QString cache_key(const QString& file_path) {
    const QFileInfo info(file_path);
    const QByteArray material = QDir::cleanPath(info.absoluteFilePath()).toUtf8() + '\n' +
                                QByteArray::number(info.size()) + '\n' +
                                QByteArray::number(info.lastModified().toMSecsSinceEpoch());
    return QString::fromLatin1(
        QCryptographicHash::hash(material, QCryptographicHash::Sha256).toHex().left(40));
}

}  // namespace

ThumbnailService::ThumbnailService(QString cache_dir) : cache_dir_(std::move(cache_dir)) {
    if (!cache_dir_.isEmpty()) QDir().mkpath(cache_dir_);
}

ThumbnailService::~ThumbnailService() = default;

QString ThumbnailService::cachePathFor(const QString& file_path) const {
    if (cache_dir_.isEmpty()) return {};
    return QDir(cache_dir_).filePath(cache_key(file_path) + QStringLiteral(".png"));
}

QString ThumbnailService::ensureThumbnail(const QString& file_path) {
    const QFileInfo info(file_path);
    if (!info.isFile() || !info.isReadable() || cache_dir_.isEmpty()) return {};
    const QString target = cachePathFor(file_path);
    if (target.isEmpty()) return {};
    const QFileInfo cached(target);
    if (cached.exists() && cached.lastModified() >= info.lastModified()) return target;

    QImageReader reader(info.absoluteFilePath());
    reader.setAutoTransform(true);
    const QSize original = reader.size();
    if (!original.isValid() || original.isEmpty()) return {};
    QSize scaled = original;
    if (scaled.width() > MaxEdge || scaled.height() > MaxEdge) {
        scaled.scale(MaxEdge, MaxEdge, Qt::KeepAspectRatio);
    }
    if (scaled != original) reader.setScaledSize(scaled);
    const QImage image = reader.read();
    if (image.isNull()) return {};

    QDir().mkpath(cache_dir_);
    QSaveFile out(target);
    if (!out.open(QIODevice::WriteOnly)) return {};
    if (!image.save(&out, "PNG")) {
        out.cancelWriting();
        return {};
    }
    if (!out.commit()) return {};
    return target;
}

void ThumbnailService::prune(int keep) {
    if (cache_dir_.isEmpty() || keep < 1) return;
    QDir dir(cache_dir_);
    QFileInfoList files = dir.entryInfoList({QStringLiteral("*.png")}, QDir::Files,
                                            QDir::Time | QDir::Reversed);
    const int remove_count = files.size() - keep;
    for (int i = 0; i < remove_count; ++i) {
        QFile::remove(files[i].absoluteFilePath());
    }
}

}  // namespace fennec::host
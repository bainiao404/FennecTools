// Windows shell helpers for the folder feature: open/reveal, image thumbnails/previews.
#pragma once

#include <QByteArray>
#include <QString>

namespace fennec::platform {

void openFolderPath(const QString& path, bool reveal);
QByteArray folderThumbnailPng(const QString& path, int size);
QByteArray folderPreviewJpeg(const QString& path, int max_dim, int quality);

}  // namespace fennec::platform
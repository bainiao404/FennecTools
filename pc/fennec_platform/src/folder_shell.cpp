#include "fennec/platform/folder_shell.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <shellapi.h>

#include <QBuffer>
#include <QDir>
#include <QImage>
#include <QImageReader>

#include <algorithm>

#include "fennec/platform/clipboard_image.h"

namespace fennec::platform {
namespace {

QSize scaled_size(QSize source, int max_dim) {
    if (source.isEmpty() || max_dim <= 0) return {};
    if (source.width() <= max_dim && source.height() <= max_dim) return source;
    if (source.width() >= source.height()) {
        return QSize(max_dim, std::max(1, source.height() * max_dim / source.width()));
    }
    return QSize(std::max(1, source.width() * max_dim / source.height()), max_dim);
}

}  // namespace

void openFolderPath(const QString& path, bool reveal) {
    const QString native = QDir::toNativeSeparators(path);
    if (reveal) {
        const QString args = QStringLiteral("/select,\"%1\"").arg(native);
        ShellExecuteW(nullptr, L"open", L"explorer.exe",
                      reinterpret_cast<LPCWSTR>(args.utf16()), nullptr, SW_SHOWNORMAL);
        return;
    }
    ShellExecuteW(nullptr, L"open", reinterpret_cast<LPCWSTR>(native.utf16()), nullptr,
                  nullptr, SW_SHOWNORMAL);
}

QByteArray folderThumbnailPng(const QString& path, int size) {
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QSize original = reader.size();
    if (original.isEmpty() || size <= 0) return {};
    const QSize target = scaled_size(original, size);
    if (target != original) reader.setScaledSize(target);
    const QImage image = reader.read();
    if (image.isNull()) return {};
    return encodePng(image);
}

QByteArray folderPreviewJpeg(const QString& path, int max_dim, int quality) {
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QSize original = reader.size();
    if (original.isEmpty() || max_dim <= 0) return {};
    const QSize target = scaled_size(original, max_dim);
    if (target != original) reader.setScaledSize(target);
    const QImage image = reader.read();
    if (image.isNull()) return {};
    QByteArray out;
    QBuffer buffer(&out);
    buffer.open(QIODevice::WriteOnly);
    if (!image.save(&buffer, "JPEG", std::clamp(quality, 1, 100))) return {};
    return out;
}

}  // namespace fennec::platform
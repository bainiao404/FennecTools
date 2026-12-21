// Content-addressed thumbnail cache for clipboard images. The source of truth stays the
// original PNG in the clipboard table; this only derives small previews for the PC page
// and the tray add-on, keyed by SHA-256 so deduplicated/updated entries never collide.
#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>

namespace fennec::host {

class ClipboardThumbnailCache {
public:
    // root is the clipboard table store root; empty means memory-only (tests).
    explicit ClipboardThumbnailCache(QString root = {});

    // Returns a PNG scaled to fit max_edge (long edge). Empty source/undecodable data
    // yields an empty array. Results are cached in memory and, when root is set, on disk.
    QByteArray png(const QByteArray& sha256, const QByteArray& image_png, int max_edge);

private:
    QString cachePath(const QString& key, int max_edge) const;
    void prune();

    QString root_;
    QHash<QString, QByteArray> memory_;
};

}  // namespace fennec::host
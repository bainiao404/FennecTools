// Local image thumbnails for chat attachments. Decodes at most 256px on the long edge and
// caches a PNG keyed by source path + size + mtime, so chat scrolling never re-decodes.
#pragma once

#include <QString>

namespace fennec::host {

class ThumbnailService {
public:
    explicit ThumbnailService(QString cache_dir);
    ~ThumbnailService();

    ThumbnailService(const ThumbnailService&) = delete;
    ThumbnailService& operator=(const ThumbnailService&) = delete;

    // Returns the cached thumbnail path, or an empty string when the file is missing,
    // unreadable, not a supported image, or decoding failed.
    [[nodiscard]] QString ensureThumbnail(const QString& file_path);

    // Removes oldest cached thumbnails beyond `keep` (best effort).
    void prune(int keep = 500);

    [[nodiscard]] QString cacheDir() const { return cache_dir_; }

    static constexpr int MaxEdge = 256;

private:
    [[nodiscard]] QString cachePathFor(const QString& file_path) const;

    QString cache_dir_;
};

}  // namespace fennec::host
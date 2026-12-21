// Folder sync shared models and pure filesystem helpers (protocol v2.1 / 0.41.0).
// Keep this header Qt-only and side-effect free where possible; unit tests use the
// scan/resolve/hash helpers directly.
#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

#include <optional>

#include "fennec/protocol/constants.h"

namespace fennec::domain {

struct FolderSyncEntry {
    QString path;      // POSIX-style relative path, no leading/trailing '/'
    bool is_dir = false;
    qint64 size = 0;
    qint64 mtime_ms = 0;
};

struct FolderSyncScanResult {
    QVector<FolderSyncEntry> entries;
    bool truncated = false;
    bool case_collision = false;
};

class FolderSyncError {
public:
    enum class Code { NotFound, Denied, TooLarge, Failed };

    FolderSyncError(Code code, QString detail) : code_(code), detail_(std::move(detail)) {}

    [[nodiscard]] Code code() const noexcept { return code_; }
    [[nodiscard]] const QString& detail() const noexcept { return detail_; }

private:
    Code code_;
    QString detail_;
};

struct FolderSyncSnapshotEntry {
    bool is_dir = false;
    qint64 size = 0;
    qint64 mtime_ms = 0;
};

bool is_reserved_sync_name(const QString& name);
bool is_sync_executable_path(const QString& path);

// Recursively scans a PC shared root for the SYNC_MANIFEST. Hidden/system entries,
// symlinks/reparse points and reserved folders are skipped. Entries are sorted
// directories-first by path (case-insensitive, then ordinal).
FolderSyncScanResult scan_folder_sync_root(const QString& root_path);

// Resolves a validated relative path inside the sync root. Rejects absolute paths, dot
// segments, NUL, ADS, drive letters, reserved device names, symlink parents and any path
// that canonicalizes outside the root.
std::optional<QString> resolve_sync_path(const QString& root_path, const QString& relative);

// SHA-256 of a file; empty QByteArray on error.
QByteArray sha256_file(const QString& path);

// Reads one chunk at an absolute offset; returns false on IO error.
bool read_file_chunk(const QString& path, qint64 offset, QByteArray* out);

// Appends data to a temp file inside `<root>/.stsync/`; parent dirs are created.
std::optional<QString> sync_temp_path(const QString& root_path, const QString& token);
bool append_sync_temp(const QString& path, const QByteArray& data);
bool replace_file_from_temp(const QString& temp_path, const QString& target_path,
                            qint64 mtime_ms, QString* error = nullptr);
bool delete_sync_path(const QString& path);
bool ensure_sync_parents(const QString& path, QString* error = nullptr);
bool has_enough_disk_space(const QString& root_path, qint64 required_bytes);

}  // namespace fennec::domain
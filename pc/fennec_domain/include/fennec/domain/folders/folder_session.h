// Folder mapping session (protocol v1.11): root sync, list, actions, thumbnails and
// previews. File IO/decoding runs on the core thread for the initial M4 slice; list/scan
// work is bounded by the protocol's per-frame limits.
#pragma once

#include <QByteArray>
#include <QString>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

#include "fennec/domain/core_executor.h"
#include "fennec/protocol/messages.h"

namespace fennec::domain {

struct FolderRoot {
    QString id;    // 32 lowercase hex
    QString name;
    QString path;
    bool writable = false;    // v2.1: phone may write/delete (SYNC_READY+WRITABLE)
    bool syncReady = false;   // v2.1: sync service considers this root ready
};

struct FolderHost {
    std::function<std::vector<FolderRoot>()> roots;
    std::function<bool()> allow_executable;
    std::function<bool()> allow_sync_executable;
    std::function<void(const QString& path, bool reveal)> open_path;
    std::function<QByteArray(const QString& path, int size)> thumbnail_png;
    std::function<QByteArray(const QString& path, int max_dim, int quality)> preview_jpeg;
    std::function<void(const QString& path)> suppress_watcher;
};

struct FolderThumbInfo {
    QString path;
    std::int64_t size = 0;
    std::uint32_t mtime = 0;
};

struct FolderChunkJob {
    enum class Type { Thumb, Preview };
    Type type = Type::Thumb;
    QString thumb_id;
    std::uint16_t req_id = 0;
    std::uint8_t kind = 0;
    QByteArray data;
    std::size_t offset = 0;
    bool truncated = false;
};

class FolderSession {
public:
    using SendControl = std::function<void(const fennec::protocol::Message&)>;
    using SendData =
        std::function<bool(const fennec::protocol::Message&, std::function<void(bool)> done)>;
    using Download = std::function<bool(const QString& path)>;

    FolderSession(CoreExecutor& core, SendControl send_control, SendData send_data,
                  FolderHost host, Download download);
    ~FolderSession();

    FolderSession(const FolderSession&) = delete;
    FolderSession& operator=(const FolderSession&) = delete;

    void setSessionActive(bool active);
    void notifyRootsChanged();
    void handleFrame(const fennec::protocol::Message& message);

    // Core thread: expose the current roots (used by FolderSync).
    void sendSync();

private:
    enum class ResolveResult { Ok, NotFound, Denied, TooDeep };

    struct ListEntry {
        QString name;
        bool directory = false;
        std::uint64_t size = 0;
        std::uint32_t mtime = 0;
        QString thumb_id;
    };

    ResolveResult resolve(const QString& root_id, const QString& relative, QString* out,
                          QString* root_path = nullptr) const;
    const FolderRoot* findRoot(const QString& root_id) const;

    void handleListRequest(const fennec::protocol::FolderListRequest& request);
    void handleAction(const fennec::protocol::FolderAction& action);
    void handleThumbRequest(const fennec::protocol::FolderThumbRequest& request);
    void handlePreviewRequest(const fennec::protocol::FolderPreviewRequest& request);

    void sendListResult(const fennec::protocol::FolderListRequest& request, std::uint8_t result);
    void sendActionResult(std::uint16_t req_id, std::uint8_t action, std::uint8_t result);
    void sendPreviewError(std::uint16_t req_id, std::uint8_t result);
    void sendThumbFrames(const QString& thumb_id, const QByteArray& png);
    void sendPreviewFrames(std::uint16_t req_id, std::uint8_t kind, const QByteArray& data,
                           bool truncated);
    void sendChunk(std::shared_ptr<FolderChunkJob> job);

    void refreshRootsCache();

    CoreExecutor& core_;
    SendControl send_control_;
    SendData send_data_;
    FolderHost host_;
    Download download_;
    std::shared_ptr<std::atomic<bool>> alive_;
    std::vector<FolderRoot> roots_;
    bool active_ = false;
    std::unordered_map<std::string, FolderThumbInfo> thumbs_;
    std::unordered_map<std::string, QByteArray> thumb_cache_;
    std::uint16_t last_sync_count_ = 0xFFFF;
    bool roots_dirty_ = true;
};

}  // namespace fennec::domain
// Two-way folder sync session (protocol v2.1 / 0.41.0). The phone drives the plan; this
// service owns the PC-side inventory snapshot, hash/pull/push/mkdir/delete primitives and
// validates every mutation against the snapshot sent in SYNC_MANIFEST.
#pragma once

#include <QByteArray>
#include <QString>

#include <cstdint>
#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

#include "fennec/domain/core_executor.h"
#include "fennec/domain/folders/folder_session.h"
#include "fennec/domain/folders/folder_sync_models.h"
#include "fennec/domain/folders/folder_sync_worker.h"
#include "fennec/protocol/messages.h"

namespace fennec::domain {

struct FolderSyncHost {
    std::function<std::vector<FolderRoot>()> roots;
    std::function<bool()> allow_sync_executable;
    // Optional: suppress watcher events for a PC-side sync write.
    std::function<void(const QString& path)> suppress_watcher;
};

class FolderSyncSession {
public:
    using SendControl = std::function<void(const fennec::protocol::Message&)>;
    using SendData =
        std::function<bool(const fennec::protocol::Message&, std::function<void(bool)> done)>;

    FolderSyncSession(CoreExecutor& core, SendControl send_control, SendData send_data,
                      FolderSyncHost host);
    ~FolderSyncSession();

    FolderSyncSession(const FolderSyncSession&) = delete;
    FolderSyncSession& operator=(const FolderSyncSession&) = delete;

    // Core thread: called on handshake/disconnect; disconnect cancels the active session.
    void setSessionActive(bool active);
    void handleFrame(const fennec::protocol::Message& message);
    // Core thread: shared folder settings changed (empty) or a watched root changed on
    // disk; notifies the phone with SYNC_CHANGED even without an active sync session.
    void notifyRootsChanged(const QString& changed_path = {});
    // Core/thread-safe guard used by Session caps advertisement.
    [[nodiscard]] bool hasWritableRoot() const;

private:
    struct SnapshotEntry {
        bool is_dir = false;
        qint64 size = 0;
        qint64 mtime_ms = 0;
    };

    struct ActiveSession {
        std::uint32_t session_id = 0;
        QString root_id;
        QString root_path;
        std::uint32_t generation = 0;
        std::unordered_map<QString, SnapshotEntry> snapshot;
        bool manifest_sent = false;
    };

    struct PullState {
        std::uint32_t xfer_id = 0;
        QString path;
        qint64 size = 0;
        qint64 offset = 0;
        bool active = false;
    };

    struct PushState {
        std::uint32_t xfer_id = 0;
        QString path;
        QString target_path;
        QString temp_path;
        qint64 expected_size = 0;
        qint64 mtime_ms = 0;
        QByteArray sha;
        qint64 written = 0;   // 已落盘字节（异步 worker 回填，仅用于校验/诊断）
        qint64 received = 0;  // 已接受的协议字节（core 线程同步推进，做 offset 校验）
        bool active = false;
    };

    const FolderRoot* findRoot(const QString& root_id) const;
    void sendBeginAck(std::uint32_t session_id, const QString& root_id, std::uint8_t result,
                      std::uint32_t generation);
    void sendFileResult(std::uint32_t session_id, std::uint32_t xfer_id, std::uint8_t result,
                        const QString& detail = {});
    void sendManifestPages(std::uint32_t session_id, const FolderSyncScanResult& scan);

    void handleBegin(const fennec::protocol::SyncBegin& begin);
    void handleHashReq(const fennec::protocol::SyncHashReq& request);
    void handleMkdir(const fennec::protocol::SyncMkdir& request);
    void handleDelete(const fennec::protocol::SyncDelete& request);
    void handlePullReq(const fennec::protocol::SyncPullReq& request);
    void handlePushBegin(const fennec::protocol::SyncPushBegin& begin);
    void handleFileData(const fennec::protocol::SyncFileData& data);
    void handleFileResult(const fennec::protocol::SyncFileResult& result);
    void handleEnd(const fennec::protocol::SyncEnd& end);
    void handleCancel(const fennec::protocol::SyncCancel& cancel);

    bool validatePushTarget(const QString& relative, QString* target_out, QString* error) const;
    bool validateDeleteBatch(const std::vector<QString>& paths, QString* error) const;

    void startPull(const QString& target, qint64 size, qint64 mtime);
    void requestPullChunk();
    void sendPullChunk(QByteArray bytes, bool fin);

    void finishPull(std::uint8_t result, const QString& detail = {});
    void finishPush(std::uint8_t result, const QString& detail = {});
    void clearSession();
    void clearTransfer();

    template <typename Fn>
    void postToCore(Fn fn);

    CoreExecutor& core_;
    SendControl send_control_;
    SendData send_data_;
    FolderSyncHost host_;
    FolderSyncWorker worker_;
    std::shared_ptr<std::atomic<bool>> alive_;
    bool active_ = false;
    std::unique_ptr<ActiveSession> session_;
    PullState pull_;
    PushState push_;
    std::uint32_t next_xfer_id_ = 1;
    std::uint32_t generation_counter_ = 1;
};

}  // namespace fennec::domain
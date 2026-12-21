#include "fennec/domain/folders/folder_sync_session.h"

#include <QDebug>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <algorithm>
#include <utility>

namespace fennec::domain {
namespace {

using namespace std::chrono_literals;

constexpr std::size_t kManifestHeader = fennec::protocol::sync::ManifestHeaderBytes;
constexpr std::size_t kMaxPayload = fennec::protocol::kMaxPayloadSize;

}  // namespace

FolderSyncSession::FolderSyncSession(CoreExecutor& core, SendControl send_control,
                                     SendData send_data, FolderSyncHost host)
    : core_(core),
      send_control_(std::move(send_control)),
      send_data_(std::move(send_data)),
      host_(std::move(host)),
      alive_(std::make_shared<std::atomic<bool>>(true)) {}

FolderSyncSession::~FolderSyncSession() {
    alive_->store(false);
    worker_.stop();
    active_ = false;
    session_.reset();
}

bool FolderSyncSession::hasWritableRoot() const {
    if (!host_.roots) return false;
    for (const auto& root : host_.roots()) {
        if (root.writable && root.syncReady) return true;
    }
    return false;
}

void FolderSyncSession::setSessionActive(bool active) {
    active_ = active;
    if (!active) {
        if (session_ != nullptr) {
            send_control_(fennec::protocol::SyncCancel{session_->session_id});
        }
        clearTransfer();
        clearSession();
    }
}

void FolderSyncSession::clearTransfer() {
    pull_ = PullState{};
    push_ = PushState{};
}

void FolderSyncSession::clearSession() {
    session_.reset();
    clearTransfer();
}

void FolderSyncSession::handleFrame(const fennec::protocol::Message& message) {
    if (!active_) return;
    if (const auto* begin = std::get_if<fennec::protocol::SyncBegin>(&message)) {
        handleBegin(*begin);
    } else if (const auto* req = std::get_if<fennec::protocol::SyncHashReq>(&message)) {
        handleHashReq(*req);
    } else if (const auto* mkdir = std::get_if<fennec::protocol::SyncMkdir>(&message)) {
        handleMkdir(*mkdir);
    } else if (const auto* del = std::get_if<fennec::protocol::SyncDelete>(&message)) {
        handleDelete(*del);
    } else if (const auto* pull = std::get_if<fennec::protocol::SyncPullReq>(&message)) {
        handlePullReq(*pull);
    } else if (const auto* push = std::get_if<fennec::protocol::SyncPushBegin>(&message)) {
        handlePushBegin(*push);
    } else if (const auto* data = std::get_if<fennec::protocol::SyncFileData>(&message)) {
        handleFileData(*data);
    } else if (const auto* result = std::get_if<fennec::protocol::SyncFileResult>(&message)) {
        handleFileResult(*result);
    } else if (const auto* end = std::get_if<fennec::protocol::SyncEnd>(&message)) {
        handleEnd(*end);
    } else if (const auto* cancel = std::get_if<fennec::protocol::SyncCancel>(&message)) {
        handleCancel(*cancel);
    }
}

void FolderSyncSession::notifyRootsChanged(const QString& changed_path) {
    // Watcher event for a specific root: send SYNC_CHANGED even when no sync session is
    // active (plan §SYNC_CHANGED — the phone debounces 3 s and starts a new sync).
    const QString clean = changed_path.trimmed();
    if (!clean.isEmpty()) {
        if (!host_.roots) return;
        const QString watched = QDir::cleanPath(clean);
        for (const auto& root : host_.roots()) {
            const QString path = QDir::cleanPath(root.path.trimmed());
            if (path.compare(watched, Qt::CaseInsensitive) != 0) continue;
            if (!root.writable || !root.syncReady) return;
            const std::uint32_t generation = ++generation_counter_;
            fennec::protocol::SyncChanged changed;
            changed.root_id = root.id.trimmed().toLower().toStdString();
            changed.generation = generation;
            send_control_(changed);
            return;
        }
        return;
    }
    if (!active_ || session_ == nullptr) return;
    const FolderRoot* root = findRoot(session_->root_id);
    if (root == nullptr || !root->writable || !root->syncReady) {
        send_control_(fennec::protocol::SyncCancel{session_->session_id});
        clearSession();
        return;
    }
    session_->generation = ++generation_counter_;
    fennec::protocol::SyncChanged changed;
    changed.root_id = root->id.toStdString();
    changed.generation = session_->generation;
    send_control_(changed);
}

const FolderRoot* FolderSyncSession::findRoot(const QString& root_id) const {
    if (!host_.roots) return nullptr;
    const QString id = root_id.trimmed().toLower();
    for (const auto& root : host_.roots()) {
        if (root.id.trimmed().toLower() == id) return &root;
    }
    return nullptr;
}

void FolderSyncSession::sendBeginAck(std::uint32_t session_id, const QString& root_id,
                                     std::uint8_t result, std::uint32_t generation) {
    fennec::protocol::SyncBeginAck ack;
    ack.session_id = session_id;
    ack.root_id = root_id.toStdString();
    ack.result = result;
    ack.generation = generation;
    send_control_(ack);
}

void FolderSyncSession::sendFileResult(std::uint32_t session_id, std::uint32_t xfer_id,
                                       std::uint8_t result, const QString& detail) {
    fennec::protocol::SyncFileResult message;
    message.session_id = session_id;
    message.xfer_id = xfer_id;
    message.result = result;
    message.detail = detail.toStdString();
    send_control_(message);
}

void FolderSyncSession::sendManifestPages(std::uint32_t session_id,
                                          const FolderSyncScanResult& scan) {
    const std::size_t total = scan.entries.size();
    std::size_t index = 0;
    std::uint16_t seq = 0;
    do {
        std::vector<fennec::protocol::SyncManifestEntry> page;
        std::size_t payload = kManifestHeader;
        while (index < total) {
            const auto& entry = scan.entries[index];
            const std::size_t need = 2 + entry.path.toUtf8().size() + 1 + 8 + 8;
            if (!page.empty() && payload + need > kMaxPayload) break;
            if (need > kMaxPayload) break;
            fennec::protocol::SyncManifestEntry wire;
            wire.path = entry.path.toStdString();
            wire.is_dir = entry.is_dir;
            wire.size = entry.size;
            wire.mtime_ms = entry.mtime_ms;
            payload += need;
            page.push_back(std::move(wire));
            ++index;
        }
        fennec::protocol::SyncManifest manifest;
        manifest.session_id = session_id;
        manifest.generation = session_->generation;
        manifest.seq = seq++;
        manifest.total = static_cast<std::uint16_t>(total);
        manifest.fin = index >= total;
        manifest.truncated = manifest.fin && scan.truncated;
        manifest.case_collision = manifest.fin && scan.case_collision;
        manifest.entries = std::move(page);
        send_control_(manifest);
    } while (index < total);
    qInfo().noquote() << "[folder-sync] MANIFEST session=" << session_id
                      << "entries=" << total << "truncated=" << scan.truncated
                      << "caseCollision=" << scan.case_collision;
}

template <typename Fn>
void FolderSyncSession::postToCore(Fn fn) {
    auto alive = alive_;
    core_.post([this, alive, fn = std::move(fn)]() {
        if (!alive->load()) return;
        fn();
    });
}

void FolderSyncSession::handleBegin(const fennec::protocol::SyncBegin& begin) {
    const QString root_id = QString::fromStdString(begin.root_id);
    if (session_ != nullptr) {
        sendBeginAck(begin.session_id, root_id, fennec::protocol::sync::begin_result::Busy, 0);
        return;
    }
    const FolderRoot* root = findRoot(root_id);
    if (root == nullptr) {
        sendBeginAck(begin.session_id, root_id, fennec::protocol::sync::begin_result::NotFound, 0);
        return;
    }
    if (!root->writable || !root->syncReady) {
        sendBeginAck(begin.session_id, root_id, fennec::protocol::sync::begin_result::Denied, 0);
        return;
    }

    session_ = std::make_unique<ActiveSession>();
    session_->session_id = begin.session_id;
    session_->root_id = root->id;
    session_->root_path = root->path;
    session_->generation = ++generation_counter_;

    qInfo().noquote() << "[folder-sync] BEGIN session=" << begin.session_id
                      << "root=" << root->path;
    sendBeginAck(begin.session_id, root->id, fennec::protocol::sync::begin_result::Ok,
                 session_->generation);

    const QString root_path = root->path;
    const std::uint32_t session_id = begin.session_id;
    worker_.post([this, root_path, session_id]() {
        const auto scan = scan_folder_sync_root(root_path);
        postToCore([this, session_id, scan]() {
            if (!active_ || session_ == nullptr || session_->session_id != session_id) return;
            session_->snapshot.clear();
            for (const auto& entry : scan.entries) {
                session_->snapshot.insert_or_assign(
                    entry.path, SnapshotEntry{entry.is_dir, entry.size, entry.mtime_ms});
            }
            session_->manifest_sent = true;
            sendManifestPages(session_id, scan);
        });
    });
}

void FolderSyncSession::handleHashReq(const fennec::protocol::SyncHashReq& request) {
    if (session_ == nullptr || session_->session_id != request.session_id) {
        qInfo().noquote() << "[folder-sync] HASH_REQ ignored sid=" << request.session_id;
        return;
    }
    qInfo().noquote() << "[folder-sync] HASH_REQ id=" << request.req_id
                      << " paths=" << static_cast<int>(request.paths.size());
    const QString root_path = session_->root_path;
    const std::vector<std::string> paths = request.paths;
    const std::uint32_t session_id = request.session_id;
    const std::uint16_t req_id = request.req_id;
    worker_.post([this, root_path, paths, session_id, req_id]() {
        fennec::protocol::SyncHash response;
        response.session_id = session_id;
        response.req_id = req_id;
        for (const auto& raw : paths) {
            const QString relative = QString::fromStdString(raw);
            fennec::protocol::SyncHashItem item;
            item.path = raw;
            if (const auto target = resolve_sync_path(root_path, relative)) {
                const QByteArray sha = sha256_file(*target);
                if (sha.size() == 32) {
                    std::copy(sha.constBegin(), sha.constEnd(), item.sha256.begin());
                }
            }
            response.items.push_back(std::move(item));
        }
        postToCore([this, response = std::move(response)]() {
            if (!active_ || session_ == nullptr || session_->session_id != response.session_id) {
                return;
            }
            send_control_(response);
        });
    });
}

void FolderSyncSession::handleMkdir(const fennec::protocol::SyncMkdir& request) {
    if (session_ == nullptr || session_->session_id != request.session_id) return;
    const QString root_path = session_->root_path;
    const std::vector<std::string> paths = request.paths;
    const std::uint32_t session_id = request.session_id;
    const std::uint16_t req_id = request.req_id;
    worker_.post([this, root_path, paths, session_id, req_id]() {
        std::vector<QString> created;
        int failed = 0;
        for (const auto& raw : paths) {
            const QString relative = QString::fromStdString(raw);
            const auto target = resolve_sync_path(root_path, relative);
            if (!target.has_value()) {
                ++failed;
                continue;
            }
            QFileInfo info(*target);
            if (info.isDir()) {
                created.push_back(relative);
                continue;
            }
            if (info.exists()) {
                ++failed;
                continue;
            }
            QDir dir;
            if (dir.mkpath(*target)) {
                created.push_back(relative);
            } else {
                ++failed;
            }
        }
        postToCore([this, session_id, req_id, failed, created]() {
            if (!active_ || session_ == nullptr || session_->session_id != session_id) return;
            for (const auto& path : created) {
                session_->snapshot.insert_or_assign(path, SnapshotEntry{true, 0, 0});
            }
            fennec::protocol::SyncOpResult result;
            result.session_id = session_id;
            result.req_id = req_id;
            result.op = fennec::protocol::sync::op::Mkdir;
            result.failed = static_cast<std::uint16_t>(failed);
            result.result = failed == 0 ? fennec::protocol::sync::op_result::Ok
                            : created.empty() ? fennec::protocol::sync::op_result::Denied
                                              : fennec::protocol::sync::op_result::Partial;
            send_control_(result);
        });
    });
}

bool FolderSyncSession::validateDeleteBatch(const std::vector<QString>& paths,
                                            QString* error) const {
    if (session_ == nullptr) return false;
    for (const auto& relative : paths) {
        const auto target = resolve_sync_path(session_->root_path, relative);
        if (!target.has_value()) {
            if (error != nullptr) *error = QStringLiteral("路径被拒绝: %1").arg(relative);
            return false;
        }
        const QFileInfo info(*target);
        const auto snapshot = session_->snapshot.find(relative);
        if (snapshot != session_->snapshot.end()) {
            if (snapshot->second.is_dir) {
                if (!info.exists() || !info.isDir()) {
                    if (error != nullptr) *error = QStringLiteral("目录已变化: %1").arg(relative);
                    return false;
                }
            } else {
                if (!info.exists() || info.isDir() ||
                    static_cast<qint64>(info.size()) != snapshot->second.size ||
                    info.lastModified().toMSecsSinceEpoch() != snapshot->second.mtime_ms) {
                    if (error != nullptr) *error = QStringLiteral("文件已变化: %1").arg(relative);
                    return false;
                }
            }
        } else if (info.exists()) {
            if (error != nullptr) *error = QStringLiteral("快照外新增路径: %1").arg(relative);
            return false;
        }
    }
    return true;
}

void FolderSyncSession::handleDelete(const fennec::protocol::SyncDelete& request) {
    if (session_ == nullptr || session_->session_id != request.session_id) return;
    const QString root_path = session_->root_path;
    std::vector<QString> paths;
    for (const auto& raw : request.paths) paths.push_back(QString::fromStdString(raw));
    const std::uint32_t session_id = request.session_id;
    const std::uint16_t req_id = request.req_id;

    QString error;
    if (!validateDeleteBatch(paths, &error)) {
        fennec::protocol::SyncOpResult result;
        result.session_id = session_id;
        result.req_id = req_id;
        result.op = fennec::protocol::sync::op::Delete;
        result.result = fennec::protocol::sync::op_result::Changed;
        result.failed = 0;
        qWarning().noquote() << "[folder-sync] DELETE changed" << error;
        send_control_(result);
        return;
    }

    worker_.post([this, root_path, paths = std::move(paths), session_id, req_id]() mutable {
        // Delete children before parents regardless of the order used by the phone.
        std::sort(paths.begin(), paths.end(), [](const QString& a, const QString& b) {
            const int depth_a = a.count(QLatin1Char('/'));
            const int depth_b = b.count(QLatin1Char('/'));
            if (depth_a != depth_b) return depth_a > depth_b;
            return a.length() > b.length();
        });
        std::vector<QString> deleted;
        int failed = 0;
        for (const auto& relative : paths) {
            const auto target = resolve_sync_path(root_path, relative);
            if (!target.has_value() || !delete_sync_path(*target)) {
                ++failed;
                continue;
            }
            deleted.push_back(relative);
        }
        postToCore([this, session_id, req_id, failed, deleted]() {
            if (!active_ || session_ == nullptr || session_->session_id != session_id) return;
            for (const auto& path : deleted) session_->snapshot.erase(path);
            fennec::protocol::SyncOpResult result;
            result.session_id = session_id;
            result.req_id = req_id;
            result.op = fennec::protocol::sync::op::Delete;
            result.failed = static_cast<std::uint16_t>(failed);
            result.result = failed == 0 ? fennec::protocol::sync::op_result::Ok
                            : deleted.empty() ? fennec::protocol::sync::op_result::Denied
                                              : fennec::protocol::sync::op_result::Partial;
            qInfo().noquote() << "[folder-sync] DELETE session=" << session_id
                              << "ok=" << deleted.size() << "failed=" << failed;
            send_control_(result);
        });
    });
}

bool FolderSyncSession::validatePushTarget(const QString& relative, QString* target_out,
                                           QString* error) const {
    if (session_ == nullptr) return false;
    const auto target = resolve_sync_path(session_->root_path, relative);
    if (!target.has_value()) {
        if (error != nullptr) *error = QStringLiteral("路径被拒绝: %1").arg(relative);
        return false;
    }
    const QFileInfo info(*target);
    const auto snapshot = session_->snapshot.find(relative);
    if (snapshot != session_->snapshot.end()) {
        if (snapshot->second.is_dir || !info.exists() || info.isDir() ||
            static_cast<qint64>(info.size()) != snapshot->second.size ||
            info.lastModified().toMSecsSinceEpoch() != snapshot->second.mtime_ms) {
            if (error != nullptr) *error = QStringLiteral("目标已变化: %1").arg(relative);
            return false;
        }
    } else if (info.exists()) {
        if (error != nullptr) *error = QStringLiteral("快照外新增路径: %1").arg(relative);
        return false;
    }
    if (target_out != nullptr) *target_out = *target;
    return true;
}

void FolderSyncSession::handlePullReq(const fennec::protocol::SyncPullReq& request) {
    if (session_ == nullptr || session_->session_id != request.session_id) return;
    if (pull_.active || push_.active) {
        sendFileResult(request.session_id, request.xfer_id,
                       fennec::protocol::sync::file_result::IoError, QStringLiteral("BUSY"));
        return;
    }
    const QString relative = QString::fromStdString(request.path);
    QString target;
    QString error;
    if (!validatePushTarget(relative, &target, &error)) {
        sendFileResult(request.session_id, request.xfer_id,
                       fennec::protocol::sync::file_result::Changed, error);
        return;
    }
    QFileInfo info(target);
    if (info.isDir() || static_cast<qint64>(info.size()) != request.expected_size ||
        info.lastModified().toMSecsSinceEpoch() != request.expected_mtime_ms) {
        sendFileResult(request.session_id, request.xfer_id,
                       fennec::protocol::sync::file_result::Changed, QStringLiteral("metadata"));
        return;
    }
    if (info.size() > static_cast<qint64>(fennec::protocol::sync::MaxFileBytes)) {
        sendFileResult(request.session_id, request.xfer_id,
                       fennec::protocol::sync::file_result::IoError, QStringLiteral("TOO_LARGE"));
        return;
    }

    const QString path = target;
    const qint64 size = static_cast<qint64>(info.size());
    const qint64 mtime = info.lastModified().toMSecsSinceEpoch();
    const std::uint32_t session_id = request.session_id;
    const std::uint32_t xfer_id = request.xfer_id;
    worker_.post([this, path, relative, size, mtime, session_id, xfer_id]() {
        const QByteArray sha = sha256_file(path);
        postToCore([this, path, relative, size, mtime, session_id, xfer_id, sha]() {
            if (!active_ || session_ == nullptr || session_->session_id != session_id) return;
            if (pull_.active || push_.active) {
                sendFileResult(session_id, xfer_id, fennec::protocol::sync::file_result::IoError,
                               QStringLiteral("BUSY"));
                return;
            }
            if (sha.size() != 32) {
                sendFileResult(session_id, xfer_id, fennec::protocol::sync::file_result::IoError,
                               QStringLiteral("read failed"));
                return;
            }
            fennec::protocol::SyncPullBegin begin;
            begin.session_id = session_id;
            begin.xfer_id = xfer_id;
            begin.path = relative.toStdString();
            begin.size = size;
            begin.mtime_ms = mtime;
            std::copy(sha.constBegin(), sha.constEnd(), begin.sha256.begin());
            begin.offset = 0;
            send_control_(begin);
            pull_ = PullState{xfer_id, relative, size, 0, true};
            requestPullChunk();
        });
    });
}

void FolderSyncSession::requestPullChunk() {
    if (!pull_.active) return;
    const QString path = session_ != nullptr
                             ? resolve_sync_path(session_->root_path, pull_.path).value_or(QString())
                             : QString();
    const qint64 offset = pull_.offset;
    const qint64 size = pull_.size;
    const std::uint32_t session_id = session_ != nullptr ? session_->session_id : 0;
    const std::uint32_t xfer_id = pull_.xfer_id;
    worker_.post([this, path, offset, size, session_id, xfer_id]() {
        QByteArray bytes;
        const bool ok = !path.isEmpty() && read_file_chunk(path, offset, &bytes);
        postToCore([this, ok, bytes, offset, size, session_id, xfer_id]() {
            if (!active_ || !pull_.active || pull_.xfer_id != xfer_id ||
                session_ == nullptr || session_->session_id != session_id) {
                return;
            }
            if (!ok) {
                finishPull(fennec::protocol::sync::file_result::IoError, QStringLiteral("read failed"));
                return;
            }
            const bool fin = pull_.offset + bytes.size() >= size;
            sendPullChunk(bytes, fin);
        });
    });
}

void FolderSyncSession::sendPullChunk(QByteArray bytes, bool fin) {
    if (!pull_.active) return;
    fennec::protocol::SyncFileData data;
    data.session_id = session_->session_id;
    data.xfer_id = pull_.xfer_id;
    data.offset = pull_.offset;
    data.fin = fin;
    data.data.assign(bytes.constBegin(), bytes.constEnd());
    const qint64 next_offset = pull_.offset + bytes.size();
    auto alive = alive_;
    const bool queued = send_data_(
        data,
        [this, alive, fin, next_offset](bool ok) {
            postToCore([this, alive, fin, next_offset, ok]() {
                if (!alive->load()) return;
                if (!pull_.active) return;
                if (!ok) {
                    finishPull(fennec::protocol::sync::file_result::IoError, QStringLiteral("send failed"));
                    return;
                }
                pull_.offset = next_offset;
                if (fin) {
                    pull_.active = false;
                } else {
                    requestPullChunk();
                }
            });
        });
    if (!queued) {
        finishPull(fennec::protocol::sync::file_result::IoError, QStringLiteral("queue failed"));
    }
}

void FolderSyncSession::finishPull(std::uint8_t result, const QString& detail) {
    qWarning().noquote() << "[folder-sync] PULL failed xfer=" << pull_.xfer_id << result << detail;
    pull_.active = false;
}

void FolderSyncSession::handlePushBegin(const fennec::protocol::SyncPushBegin& begin) {
    if (session_ == nullptr || session_->session_id != begin.session_id) return;
    if (pull_.active || push_.active) {
        fennec::protocol::SyncFileAccept accept;
        accept.session_id = begin.session_id;
        accept.xfer_id = begin.xfer_id;
        accept.result = fennec::protocol::sync::file_accept::Busy;
        send_control_(accept);
        return;
    }
    const QString relative = QString::fromStdString(begin.path);
    QString target;
    QString error;
    if (!validatePushTarget(relative, &target, &error)) {
        fennec::protocol::SyncFileAccept accept;
        accept.session_id = begin.session_id;
        accept.xfer_id = begin.xfer_id;
        accept.result = fennec::protocol::sync::file_accept::Changed;
        send_control_(accept);
        return;
    }
    if (begin.size > static_cast<qint64>(fennec::protocol::sync::MaxFileBytes)) {
        fennec::protocol::SyncFileAccept accept;
        accept.session_id = begin.session_id;
        accept.xfer_id = begin.xfer_id;
        accept.result = fennec::protocol::sync::file_accept::TooLarge;
        send_control_(accept);
        return;
    }
    if (!has_enough_disk_space(session_->root_path, begin.size)) {
        fennec::protocol::SyncFileAccept accept;
        accept.session_id = begin.session_id;
        accept.xfer_id = begin.xfer_id;
        accept.result = fennec::protocol::sync::file_accept::Denied;
        send_control_(accept);
        return;
    }
    if (is_sync_executable_path(target) &&
        (host_.allow_sync_executable == nullptr || !host_.allow_sync_executable())) {
        fennec::protocol::SyncFileAccept accept;
        accept.session_id = begin.session_id;
        accept.xfer_id = begin.xfer_id;
        accept.result = fennec::protocol::sync::file_accept::Denied;
        send_control_(accept);
        qWarning().noquote() << "[folder-sync] executable upload denied:" << target;
        return;
    }

    const QString root_path = session_->root_path;
    const std::uint32_t session_id = begin.session_id;
    const std::uint32_t xfer_id = begin.xfer_id;
    worker_.post([this, root_path, target, relative, begin, session_id, xfer_id]() {
        const auto temp = sync_temp_path(root_path, QStringLiteral("x%1").arg(xfer_id));
        if (!temp.has_value()) {
            postToCore([this, session_id, xfer_id]() {
                if (!active_) return;
                fennec::protocol::SyncFileAccept accept;
                accept.session_id = session_id;
                accept.xfer_id = xfer_id;
                accept.result = fennec::protocol::sync::file_accept::Denied;
                send_control_(accept);
            });
            return;
        }
        QFile::remove(*temp);
        bool ok = ensure_sync_parents(target) && append_sync_temp(*temp, QByteArray());
        postToCore([this, ok, target, relative, begin, temp, session_id, xfer_id]() {
            if (!active_ || session_ == nullptr || session_->session_id != session_id) return;
            fennec::protocol::SyncFileAccept accept;
            accept.session_id = session_id;
            accept.xfer_id = xfer_id;
            accept.result = ok ? fennec::protocol::sync::file_accept::Ok
                               : fennec::protocol::sync::file_accept::Denied;
            send_control_(accept);
            if (!ok) return;
            push_ = PushState{xfer_id,
                              relative,
                              target,
                              *temp,
                              begin.size,
                              begin.mtime_ms,
                              QByteArray(reinterpret_cast<const char*>(begin.sha256.data()),
                                         static_cast<int>(begin.sha256.size())),
                              0,
                              0,
                              true};
        });
    });
}

void FolderSyncSession::handleFileData(const fennec::protocol::SyncFileData& data) {
    if (session_ == nullptr || session_->session_id != data.session_id) return;
    if (!push_.active || push_.xfer_id != data.xfer_id) return;
    // offset 必须比对 core 线程同步推进的 received：written 要等异步落盘回来才更新，
    // 高速链路（LAN 5MiB/s）下连发分片会被误判成 offset gap（0.41.0 真机 E2E 修复）。
    if (data.offset != push_.received) {
        finishPush(fennec::protocol::sync::file_result::IoError, QStringLiteral("offset gap"));
        return;
    }
    const qint64 next = data.offset + static_cast<qint64>(data.data.size());
    if (next > push_.expected_size) {
        finishPush(fennec::protocol::sync::file_result::SizeMismatch, QStringLiteral("size"));
        return;
    }
    push_.received = next;
    QByteArray bytes(reinterpret_cast<const char*>(data.data.data()),
                     static_cast<int>(data.data.size()));
    const QString temp_path = push_.temp_path;
    worker_.post([this, temp_path, bytes, next]() {
        const bool ok = append_sync_temp(temp_path, bytes);
        postToCore([this, ok, next]() {
            if (!active_ || !push_.active) return;
            if (!ok) {
                finishPush(fennec::protocol::sync::file_result::IoError, QStringLiteral("write failed"));
                return;
            }
            push_.written = next;
            // On FIN the verification job below sends the terminal result.
        });
    });
    if (data.fin) {
        const QString temp = push_.temp_path;
        const QString target = push_.target_path;
        const qint64 expected_size = push_.expected_size;
        const QByteArray expected_sha = push_.sha;
        const qint64 mtime = push_.mtime_ms;
        const QString relative = push_.path;
        const std::uint32_t session_id = data.session_id;
        const std::uint32_t xfer_id = data.xfer_id;
        worker_.post([this, temp, target, relative, expected_size, expected_sha, mtime,
                      session_id, xfer_id]() {
            bool ok = false;
            QString error = QStringLiteral("verify failed");
            do {
                QFileInfo info(temp);
                if (!info.exists() || static_cast<qint64>(info.size()) != expected_size) {
                    error = QStringLiteral("size mismatch");
                    break;
                }
                const QByteArray sha = sha256_file(temp);
                if (sha != expected_sha) {
                    error = QStringLiteral("sha mismatch");
                    break;
                }
                if (!replace_file_from_temp(temp, target, mtime, &error)) break;
                ok = true;
            } while (false);
            if (!ok) QFile::remove(temp);
            postToCore([this, ok, error, relative, expected_size, mtime, target, session_id, xfer_id]() {
                if (!active_ || session_ == nullptr || session_->session_id != session_id) return;
                if (ok) {
                    if (host_.suppress_watcher != nullptr) host_.suppress_watcher(target);
                    session_->snapshot.insert_or_assign(
                        relative, SnapshotEntry{false, expected_size, mtime});
                    qInfo().noquote() << "[folder-sync] PUSH ok" << relative;
                } else {
                    qWarning().noquote() << "[folder-sync] PUSH failed" << relative << error;
                }
                sendFileResult(session_id, xfer_id,
                               ok ? fennec::protocol::sync::file_result::Ok
                                  : fennec::protocol::sync::file_result::IoError,
                               error);
                push_.active = false;
            });
        });
    }
}

void FolderSyncSession::finishPush(std::uint8_t result, const QString& detail) {
    if (!push_.active) return;
    qWarning().noquote() << "[folder-sync] PUSH failed xfer=" << push_.xfer_id << result << detail;
    QFile::remove(push_.temp_path);
    const std::uint32_t session_id = session_ != nullptr ? session_->session_id : 0;
    const std::uint32_t xfer_id = push_.xfer_id;
    sendFileResult(session_id, xfer_id, result, detail);
    push_.active = false;
}

void FolderSyncSession::handleFileResult(const fennec::protocol::SyncFileResult& result) {
    if (session_ == nullptr || session_->session_id != result.session_id) return;
    if (pull_.active && pull_.xfer_id == result.xfer_id) {
        pull_.active = false;
        qInfo().noquote() << "[folder-sync] PULL result xfer=" << result.xfer_id
                          << "result=" << static_cast<int>(result.result)
                          << "detail=" << QString::fromStdString(result.detail);
    }
}

void FolderSyncSession::handleEnd(const fennec::protocol::SyncEnd& end) {
    if (session_ == nullptr || session_->session_id != end.session_id) return;
    qInfo().noquote() << "[folder-sync] END session=" << end.session_id
                      << "result=" << static_cast<int>(end.result)
                      << "added=" << end.added << "updated=" << end.updated
                      << "deleted=" << end.deleted << "conflicts=" << end.conflicts
                      << "failed=" << end.failed;
    clearSession();
}

void FolderSyncSession::handleCancel(const fennec::protocol::SyncCancel& cancel) {
    if (session_ == nullptr || session_->session_id != cancel.session_id) return;
    qInfo().noquote() << "[folder-sync] CANCEL session=" << cancel.session_id;
    clearSession();
}

}  // namespace fennec::domain
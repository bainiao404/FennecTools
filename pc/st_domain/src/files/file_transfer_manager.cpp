#include "st/domain/files/file_transfer_manager.h"

#include <QDebug>
#include <QByteArrayView>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <thread>
#include <utility>

#include "st/protocol/constants.h"

namespace st::domain {
namespace {

constexpr int kOfferTimeoutMs = 5000;
constexpr int kResultTimeoutMs = 30000;
constexpr std::int64_t kProgressStep = 32 * 1024;

QString sanitized_name_impl(QString raw) {
    raw = raw.trimmed();
    raw.replace(QLatin1Char('\\'), QLatin1Char('/'));
    QString name = QFileInfo(raw).fileName();
    const QString invalid = QStringLiteral("<>:\"/\\|?*");
    for (auto& ch : name) {
        if (ch.unicode() < 0x20 || invalid.contains(ch)) ch = QLatin1Char('_');
    }
    name = name.trimmed();
    while (name.endsWith(QLatin1Char('.')) || name.endsWith(QLatin1Char(' '))) {
        name.chop(1);
    }
    if (name.isEmpty() || name == QStringLiteral(".") || name == QStringLiteral("..")) {
        return QStringLiteral("file");
    }
    const QByteArray utf8 = name.toUtf8();
    if (utf8.size() <= static_cast<int>(st::protocol::file_transfer::MaxNameBytes)) {
        return name;
    }
    int length = static_cast<int>(st::protocol::file_transfer::MaxNameBytes);
    while (length > 0 && (static_cast<unsigned char>(utf8[length]) & 0xC0) == 0x80) {
        --length;
    }
    return QString::fromUtf8(utf8.constData(), length);
}

QString result_text_impl(std::uint8_t code) {
    switch (code) {
        case st::protocol::file_transfer::result::Ok:
            return QStringLiteral("校验通过");
        case st::protocol::file_transfer::result::HashMismatch:
            return QStringLiteral("哈希不一致");
        case st::protocol::file_transfer::result::SizeMismatch:
            return QStringLiteral("大小不符");
        case st::protocol::file_transfer::result::IoError:
            return QStringLiteral("写入失败");
        default:
            return QStringLiteral("未知结果 %1").arg(code);
    }
}

QString state_text(FileTransferState state) {
    switch (state) {
        case FileTransferState::WaitingAccept: return QStringLiteral("等待应答");
        case FileTransferState::Active: return QStringLiteral("传输中");
        case FileTransferState::Completed: return QStringLiteral("完成");
        case FileTransferState::Failed: return QStringLiteral("失败");
        case FileTransferState::Cancelled: return QStringLiteral("取消");
    }
    return {};
}

}  // namespace

FileTransferManager::FileTransferManager(
    CoreExecutor& core, SendControl send_control, SendData send_data,
    std::function<QString()> save_dir,
    std::function<void(const FileTransferProgress&)> progress)
    : core_(core),
      send_control_(std::move(send_control)),
      send_data_(std::move(send_data)),
      save_dir_(std::move(save_dir)),
      progress_callback_(std::move(progress)),
      alive_(std::make_shared<std::atomic<bool>>(true)) {}

FileTransferManager::~FileTransferManager() {
    alive_->store(false);
    ++generation_;
    if (send_) {
        if (send_->accept_timer != 0) core_.cancel(send_->accept_timer);
        if (send_->result_timer != 0) core_.cancel(send_->result_timer);
    }
    cleanupReceive();
}

bool FileTransferManager::isBusy() const { return send_ != nullptr || receive_ != nullptr; }

void FileTransferManager::handleFrame(const st::protocol::Message& message) {
    if (const auto* offer = std::get_if<st::protocol::FileOffer>(&message)) {
        onOffer(*offer);
    } else if (const auto* accept = std::get_if<st::protocol::FileAccept>(&message)) {
        onAccept(*accept);
    } else if (const auto* data = std::get_if<st::protocol::FileData>(&message)) {
        onData(*data);
    } else if (const auto* cancel = std::get_if<st::protocol::FileCancel>(&message)) {
        if (receive_ != nullptr && receive_->tid == cancel->transfer_id) {
            qInfo() << "[file] receive cancelled by peer:" << receive_->name;
            finishReceive(FileTransferState::Cancelled, QStringLiteral("对端取消"));
        } else if (send_ != nullptr && send_->tid == cancel->transfer_id) {
            qInfo() << "[file] send cancelled by peer:" << send_->name;
            finishSend(FileTransferState::Cancelled, QStringLiteral("对端取消"));
        }
    } else if (const auto* result = std::get_if<st::protocol::FileResult>(&message)) {
        onResult(*result);
    }
}

void FileTransferManager::sendFile(const QString& path) {
    const std::uint64_t generation = generation_;
    auto guard = alive_;
    core_.post([this, path, generation, guard]() {
        if (!guard->load() || generation != generation_) return;
        startSend(path);
    });
}

void FileTransferManager::cancel() {
    if (send_ != nullptr) {
        send_control_(st::protocol::FileCancel{
            send_->tid, st::protocol::file_transfer::cancel_reason::UserCancel});
        finishSend(FileTransferState::Cancelled, QStringLiteral("本端取消"));
    }
    if (receive_ != nullptr) {
        send_control_(st::protocol::FileCancel{
            receive_->tid, st::protocol::file_transfer::cancel_reason::UserCancel});
        finishReceive(FileTransferState::Cancelled, QStringLiteral("本端取消"));
    }
}

void FileTransferManager::abort(const QString& reason) {
    ++generation_;
    if (send_ != nullptr) {
        if (send_->accept_timer != 0) core_.cancel(send_->accept_timer);
        if (send_->result_timer != 0) core_.cancel(send_->result_timer);
        qWarning().noquote() << "[file] send aborted:" << send_->name << reason;
        send_.reset();
    }
    if (receive_ != nullptr) {
        qWarning().noquote() << "[file] receive aborted:" << receive_->name << reason;
        cleanupReceive();
    }
}

void FileTransferManager::startSend(const QString& path) {
    if (send_ != nullptr || receive_ != nullptr) {
        qWarning() << "[file] send rejected: another transfer is active";
        return;
    }
    const QFileInfo info(path);
    if (!info.isFile()) {
        qWarning().noquote() << "[file] send file not found:" << path;
        return;
    }
    auto state = std::make_unique<SendState>();
    state->tid = next_tid_++;
    if (next_tid_ == 0) next_tid_ = 1;
    state->name = sanitizeFileName(info.fileName());
    state->path = info.absoluteFilePath();
    state->total = info.size();
    if (state->total < 0) {
        qWarning() << "[file] send file size invalid";
        return;
    }
    send_ = std::move(state);
    ++generation_;
    const std::uint64_t generation = generation_;
    const QString state_path = send_->path;
    const QString state_name = send_->name;
    const std::int64_t total = send_->total;
    auto guard = alive_;
    FileTransferProgress progress;
    progress.direction = FileTransferDirection::Send;
    progress.transfer_id = send_->tid;
    progress.file_name = state_name;
    progress.total_bytes = total;
    progress.state = FileTransferState::WaitingAccept;
    emitProgress(progress);
    qInfo().noquote() << "[file] pre-hashing for send:" << state_name << total << "bytes";

    std::thread([core = &core_, guard, generation, state_path, total, this]() {
        QFile file(state_path);
        QCryptographicHash hash(QCryptographicHash::Sha256);
        QString error;
        if (!file.open(QIODevice::ReadOnly)) {
            error = QStringLiteral("无法读取源文件: %1").arg(file.errorString());
        } else {
            while (!file.atEnd()) {
                const QByteArray block = file.read(64 * 1024);
                if (block.isEmpty() && file.error() != QFile::NoError) {
                    error = file.errorString();
                    break;
                }
                hash.addData(block);
            }
        }
        const QByteArray digest = hash.result();
        core->post([this, guard, generation, digest, total, error]() {
            if (!guard->load()) return;
            if (generation != generation_) return;
            onHashReady(generation, digest, total, error);
        });
    }).detach();
}

void FileTransferManager::onHashReady(std::uint64_t generation, QByteArray sha,
                                      std::int64_t size, QString error) {
    if (generation != generation_ || send_ == nullptr) return;
    if (!error.isEmpty() || sha.size() != 32 || size != send_->total) {
        finishSend(FileTransferState::Failed,
                   error.isEmpty() ? QStringLiteral("源文件 SHA-256 计算失败") : error);
        return;
    }
    std::copy(sha.begin(), sha.end(), send_->sha.begin());
    st::protocol::FileOffer offer;
    offer.transfer_id = send_->tid;
    offer.name = send_->name.toStdString();
    offer.size = send_->total;
    std::copy(send_->sha.begin(), send_->sha.end(), offer.sha256.begin());
    send_control_(offer);
    qInfo().noquote() << "[file] OFFER sent:" << send_->name << send_->total
                      << "bytes tid=" << send_->tid;
    send_->accept_timer = core_.postAfter(std::chrono::milliseconds(kOfferTimeoutMs),
                                          [this, generation]() {
                                              if (generation != generation_ || !send_) {
                                                  return;
                                              }
                                              send_->accept_timer = 0;
                                              finishSend(FileTransferState::Failed,
                                                         QStringLiteral("等待对端应答超时"));
                                          });
}

QString FileTransferManager::sanitizeFileName(const QString& raw) {
    return sanitized_name_impl(raw);
}

QString FileTransferManager::uniquePath(const QString& directory, const QString& name) {
    const QDir dir(directory);
    QString candidate = dir.filePath(name);
    if (!QFileInfo::exists(candidate)) return candidate;
    const QFileInfo info(name);
    const QString suffix = info.suffix().isEmpty() ? QString()
                                                   : QStringLiteral(".") + info.suffix();
    const QString stem = info.completeBaseName();
    for (int i = 1; i < 1000; ++i) {
        candidate = dir.filePath(QStringLiteral("%1 (%2)%3").arg(stem).arg(i).arg(suffix));
        if (!QFileInfo::exists(candidate)) return candidate;
    }
    return dir.filePath(QStringLiteral("%1 (%2)%3").arg(stem).arg(QDateTime::currentMSecsSinceEpoch()).arg(suffix));
}

QString FileTransferManager::resultText(std::uint8_t code) { return result_text_impl(code); }

void FileTransferManager::onAccept(const st::protocol::FileAccept& accept) {
    if (send_ == nullptr || send_->tid != accept.transfer_id) return;
    if (send_->accept_timer != 0) {
        core_.cancel(send_->accept_timer);
        send_->accept_timer = 0;
    }
    if (accept.result != st::protocol::file_transfer::accept_result::Accepted) {
        finishSend(FileTransferState::Failed,
                   accept.result == st::protocol::file_transfer::accept_result::Busy
                       ? QStringLiteral("对端忙")
                       : QStringLiteral("对端拒绝接收"));
        return;
    }
    send_->file = std::make_unique<QFile>(send_->path);
    if (!send_->file->open(QIODevice::ReadOnly)) {
        finishSend(FileTransferState::Failed,
                   QStringLiteral("打开源文件失败: %1").arg(send_->file->errorString()));
        return;
    }
    qInfo().noquote() << "[file] ACCEPTED tid=" << send_->tid << send_->name;
    FileTransferProgress progress;
    progress.direction = FileTransferDirection::Send;
    progress.transfer_id = send_->tid;
    progress.file_name = send_->name;
    progress.total_bytes = send_->total;
    progress.state = FileTransferState::Active;
    emitProgress(progress);
    sendNextChunk();
}

void FileTransferManager::sendNextChunk() {
    if (send_ == nullptr) return;
    if (send_->total == 0) {
        send_->file->close();
        const std::uint64_t generation = generation_;
        send_->result_timer = core_.postAfter(std::chrono::milliseconds(kResultTimeoutMs),
                                              [this, generation]() {
                                                  if (generation != generation_ || !send_) return;
                                                  finishSend(FileTransferState::Failed,
                                                             QStringLiteral("等待传输结果超时"));
                                              });
        return;
    }
    const QByteArray chunk = send_->file->read(
        static_cast<qint64>(st::protocol::file_transfer::MaxChunkDataBytes));
    if (chunk.isEmpty()) {
        if (send_->file->atEnd()) {
            send_->file->close();
            const std::uint64_t generation = generation_;
            send_->result_timer = core_.postAfter(
                std::chrono::milliseconds(kResultTimeoutMs), [this, generation]() {
                    if (generation != generation_ || !send_) return;
                    finishSend(FileTransferState::Failed,
                               QStringLiteral("等待传输结果超时"));
                });
            return;
        }
        send_control_(st::protocol::FileCancel{
            send_->tid, st::protocol::file_transfer::cancel_reason::SourceError});
        finishSend(FileTransferState::Failed,
                   QStringLiteral("读取源文件失败: %1").arg(send_->file->errorString()));
        return;
    }

    st::protocol::FileData frame;
    frame.transfer_id = send_->tid;
    frame.data.assign(reinterpret_cast<const std::uint8_t*>(chunk.constData()),
                      reinterpret_cast<const std::uint8_t*>(chunk.constData() +
                                                           chunk.size()));
    const auto size = chunk.size();
    const std::uint64_t generation = generation_;
    auto guard = alive_;
    const bool queued = send_data_(frame, [this, guard, generation, size](bool ok) {
        if (!guard->load()) return;
        core_.post([this, guard, generation, size, ok]() {
            if (!guard->load() || generation != generation_ || send_ == nullptr) return;
            if (!ok) {
                finishSend(FileTransferState::Failed, QStringLiteral("链路写入失败"));
                return;
            }
            send_->bytes += size;
            if (send_->bytes == send_->total || send_->bytes / kProgressStep !=
                                                    (send_->bytes - size) / kProgressStep) {
                FileTransferProgress progress;
                progress.direction = FileTransferDirection::Send;
                progress.transfer_id = send_->tid;
                progress.file_name = send_->name;
                progress.total_bytes = send_->total;
                progress.bytes_done = send_->bytes;
                progress.state = FileTransferState::Active;
                emitProgress(progress);
            }
            if (send_->bytes >= send_->total) {
                send_->file->close();
                send_->result_timer = core_.postAfter(
                    std::chrono::milliseconds(kResultTimeoutMs), [this, generation]() {
                        if (generation != generation_ || !send_) return;
                        finishSend(FileTransferState::Failed,
                                   QStringLiteral("等待传输结果超时"));
                    });
            } else {
                sendNextChunk();
            }
        });
    });
    if (!queued) {
        core_.postAfter(std::chrono::milliseconds(10), [this, generation]() {
            if (generation != generation_ || send_ == nullptr) return;
            sendNextChunk();
        });
    }
}

void FileTransferManager::onResult(const st::protocol::FileResult& result) {
    if (send_ == nullptr || send_->tid != result.transfer_id) return;
    if (send_->result_timer != 0) {
        core_.cancel(send_->result_timer);
        send_->result_timer = 0;
    }
    if (result.result == st::protocol::file_transfer::result::Ok) {
        finishSend(FileTransferState::Completed);
    } else {
        finishSend(FileTransferState::Failed, resultText(result.result));
    }
}

void FileTransferManager::finishSend(FileTransferState state, const QString& error) {
    if (send_ == nullptr) return;
    if (send_->accept_timer != 0) {
        core_.cancel(send_->accept_timer);
        send_->accept_timer = 0;
    }
    if (send_->result_timer != 0) {
        core_.cancel(send_->result_timer);
        send_->result_timer = 0;
    }
    FileTransferProgress progress;
    progress.direction = FileTransferDirection::Send;
    progress.transfer_id = send_->tid;
    progress.file_name = send_->name;
    progress.total_bytes = send_->total;
    progress.bytes_done = send_->bytes;
    progress.state = state;
    progress.error = error;
    emitProgress(progress);
    if (state == FileTransferState::Completed) {
        qInfo().noquote() << "[file] send completed:" << send_->name << send_->bytes
                          << "bytes";
    } else {
        qWarning().noquote() << "[file] send" << state_text(state) << send_->name
                             << error;
    }
    send_.reset();
}

void FileTransferManager::onOffer(const st::protocol::FileOffer& offer) {
    if (send_ != nullptr || receive_ != nullptr) {
        send_control_(st::protocol::FileAccept{
            offer.transfer_id, st::protocol::file_transfer::accept_result::Busy});
        qWarning().noquote() << "[file] offer rejected (busy):" << offer.name;
        return;
    }
    const QString directory = save_dir_ ? save_dir_() : QString();
    if (directory.isEmpty() || !QDir().mkpath(directory)) {
        send_control_(st::protocol::FileAccept{
            offer.transfer_id, st::protocol::file_transfer::accept_result::Declined});
        qWarning() << "[file] offer rejected: save directory unavailable";
        return;
    }
    const QString name = sanitizeFileName(QString::fromStdString(offer.name));
    const QString final_path = uniquePath(directory, name);
    const QString temp_path = final_path + QStringLiteral(".stpart");
    auto state = std::make_unique<ReceiveState>();
    state->tid = offer.transfer_id;
    state->name = QFileInfo(final_path).fileName();
    state->total = offer.size;
    std::copy(offer.sha256.begin(), offer.sha256.end(), state->sha.begin());
    state->file = std::make_unique<QFile>(temp_path);
    if (!state->file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        send_control_(st::protocol::FileAccept{
            offer.transfer_id, st::protocol::file_transfer::accept_result::Declined});
        qWarning().noquote() << "[file] cannot open receive file:" << temp_path
                             << state->file->errorString();
        return;
    }
    state->temp_path = temp_path;
    state->final_path = final_path;
    receive_ = std::move(state);
    send_control_(st::protocol::FileAccept{
        offer.transfer_id, st::protocol::file_transfer::accept_result::Accepted});
    qInfo().noquote() << "[file] receiving" << receive_->name << receive_->total
                      << "bytes →" << final_path;
    FileTransferProgress progress;
    progress.direction = FileTransferDirection::Receive;
    progress.transfer_id = receive_->tid;
    progress.file_name = receive_->name;
    progress.total_bytes = receive_->total;
    progress.state = FileTransferState::Active;
    emitProgress(progress);
    if (receive_->total == 0) completeReceive();
}

void FileTransferManager::onData(const st::protocol::FileData& data) {
    if (receive_ == nullptr || receive_->tid != data.transfer_id) return;
    const auto written = receive_->file->write(
        reinterpret_cast<const char*>(data.data.data()),
        static_cast<qint64>(data.data.size()));
    if (written != static_cast<qint64>(data.data.size())) {
        failReceive(QStringLiteral("写入失败: %1").arg(receive_->file->errorString()), true);
        return;
    }
    receive_->hash.addData(QByteArrayView(
        reinterpret_cast<const char*>(data.data.data()),
        static_cast<qsizetype>(data.data.size())));
    receive_->bytes += static_cast<std::int64_t>(data.data.size());
    if (receive_->bytes > receive_->total) {
        send_control_(st::protocol::FileResult{
            receive_->tid, st::protocol::file_transfer::result::SizeMismatch});
        qWarning().noquote() << "[file] received too much data:" << receive_->name;
        finishReceive(FileTransferState::Failed, QStringLiteral("数据超长，文件已删除"));
        return;
    }
    if (receive_->bytes / kProgressStep !=
        (receive_->bytes - static_cast<std::int64_t>(data.data.size())) / kProgressStep ||
        receive_->bytes == receive_->total) {
        FileTransferProgress progress;
        progress.direction = FileTransferDirection::Receive;
        progress.transfer_id = receive_->tid;
        progress.file_name = receive_->name;
        progress.total_bytes = receive_->total;
        progress.bytes_done = receive_->bytes;
        progress.state = FileTransferState::Active;
        emitProgress(progress);
    }
    if (receive_->bytes == receive_->total) completeReceive();
}

void FileTransferManager::completeReceive() {
    if (receive_ == nullptr) return;
    receive_->file->close();
    const QByteArray actual = receive_->hash.result();
    const bool matches =
        actual.size() == static_cast<int>(receive_->sha.size()) &&
        std::memcmp(actual.constData(), receive_->sha.data(), receive_->sha.size()) == 0;
    if (!matches) {
        send_control_(st::protocol::FileResult{
            receive_->tid, st::protocol::file_transfer::result::HashMismatch});
        qWarning().noquote() << "[file] SHA-256 mismatch:" << receive_->name
                         << "actual=" << actual.toHex()
                         << "expected="
                         << QByteArray(reinterpret_cast<const char*>(receive_->sha.data()),
                                       static_cast<qsizetype>(receive_->sha.size()))
                                .toHex();
        finishReceive(FileTransferState::Failed, QStringLiteral("哈希不一致，文件已删除"));
        return;
    }
    const QString temp_path = receive_->temp_path;
    const QString final_path = receive_->final_path;
    receive_->file.reset();
    if (!QFile::rename(temp_path, final_path)) {
        send_control_(st::protocol::FileResult{
            receive_->tid, st::protocol::file_transfer::result::IoError});
        qWarning().noquote() << "[file] rename failed:" << final_path;
        finishReceive(FileTransferState::Failed, QStringLiteral("落盘改名失败"));
        return;
    }
    send_control_(st::protocol::FileResult{
        receive_->tid, st::protocol::file_transfer::result::Ok});
    qInfo().noquote() << "[file] receive completed:" << final_path;
    finishReceive(FileTransferState::Completed);
}

void FileTransferManager::failReceive(const QString& error, bool send_cancel) {
    if (receive_ == nullptr) return;
    const auto tid = receive_->tid;
    if (send_cancel) {
        send_control_(st::protocol::FileCancel{
            tid, st::protocol::file_transfer::cancel_reason::ReceiverError});
    }
    finishReceive(FileTransferState::Failed, error);
}

void FileTransferManager::cleanupReceive() {
    if (receive_ == nullptr) return;
    if (receive_->file) {
        receive_->file->close();
        receive_->file.reset();
    }
    QFile::remove(receive_->temp_path);
    receive_.reset();
}

void FileTransferManager::finishReceive(FileTransferState state, const QString& error) {
    if (receive_ == nullptr) return;
    const auto tid = receive_->tid;
    const auto name = receive_->name;
    const auto total = receive_->total;
    const auto bytes = receive_->bytes;
    cleanupReceive();
    FileTransferProgress progress;
    progress.direction = FileTransferDirection::Receive;
    progress.transfer_id = tid;
    progress.file_name = name;
    progress.total_bytes = total;
    progress.bytes_done = bytes;
    progress.state = state;
    progress.error = error;
    emitProgress(progress);
}

void FileTransferManager::emitProgress(const FileTransferProgress& progress) const {
    if (progress_callback_) progress_callback_(progress);
}

}  // namespace st::domain
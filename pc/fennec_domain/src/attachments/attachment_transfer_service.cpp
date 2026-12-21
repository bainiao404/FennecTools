#include "fennec/domain/attachments/attachment_transfer_service.h"

#include <QByteArrayView>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFileInfo>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <thread>
#include <utility>

#include "fennec/protocol/constants.h"

namespace fennec::domain {
namespace {

constexpr int kOfferTimeoutMs = 5000;
constexpr int kResultTimeoutMs = 30000;
constexpr std::size_t kMaxQueue = 8;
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
    if (utf8.size() <= static_cast<int>(fennec::protocol::attachment::MaxNameBytes)) {
        return name;
    }
    int length = static_cast<int>(fennec::protocol::attachment::MaxNameBytes);
    while (length > 0 && (static_cast<unsigned char>(utf8[length]) & 0xC0) == 0x80) {
        --length;
    }
    return QString::fromUtf8(utf8.constData(), length);
}

QString truncated_utf8(QString text, std::size_t max_bytes) {
    const QByteArray utf8 = text.toUtf8();
    if (utf8.size() <= static_cast<int>(max_bytes)) return text;
    int length = static_cast<int>(max_bytes);
    while (length > 0 && (static_cast<unsigned char>(utf8[length]) & 0xC0) == 0x80) {
        --length;
    }
    return QString::fromUtf8(utf8.constData(), length);
}

QString result_text_impl(std::uint8_t code) {
    switch (code) {
        case fennec::protocol::attachment::result::Ok:
            return QStringLiteral("校验通过");
        case fennec::protocol::attachment::result::HashMismatch:
            return QStringLiteral("哈希不一致");
        case fennec::protocol::attachment::result::IoError:
            return QStringLiteral("写入失败");
        case fennec::protocol::attachment::result::Cancelled:
            return QStringLiteral("已取消");
        case fennec::protocol::attachment::result::SizeMismatch:
            return QStringLiteral("大小不符");
        default:
            return QStringLiteral("未知结果 %1").arg(code);
    }
}

QString state_text(AttachmentState state) {
    switch (state) {
        case AttachmentState::Queued: return QStringLiteral("排队");
        case AttachmentState::Sending: return QStringLiteral("发送中");
        case AttachmentState::WaitAccept: return QStringLiteral("等待应答");
        case AttachmentState::Receiving: return QStringLiteral("接收中");
        case AttachmentState::Completed: return QStringLiteral("完成");
        case AttachmentState::Failed: return QStringLiteral("失败");
        case AttachmentState::Cancelled: return QStringLiteral("取消");
    }
    return {};
}

}  // namespace

AttachmentTransferService::AttachmentTransferService(
    CoreExecutor& core, SendControl send_control, SendData send_data,
    std::function<QString()> save_dir, OfferPolicy offer_policy, EventSink event_sink)
    : core_(core),
      send_control_(std::move(send_control)),
      send_data_(std::move(send_data)),
      save_dir_(std::move(save_dir)),
      offer_policy_(std::move(offer_policy)),
      event_sink_(std::move(event_sink)),
      alive_(std::make_shared<std::atomic<bool>>(true)) {}

AttachmentTransferService::~AttachmentTransferService() {
    alive_->store(false);
    ++generation_;
    if (send_) {
        if (send_->accept_timer != 0) core_.cancel(send_->accept_timer);
        if (send_->result_timer != 0) core_.cancel(send_->result_timer);
    }
    cleanupReceive();
}

bool AttachmentTransferService::isBusy() const { return send_ != nullptr || receive_ != nullptr; }

std::optional<std::uint32_t> AttachmentTransferService::activeTransferId() const {
    if (send_ != nullptr) return send_->tid;
    if (receive_ != nullptr) return receive_->offer.transfer_id;
    return std::nullopt;
}

void AttachmentTransferService::handleFrame(const fennec::protocol::Message& message) {
    if (const auto* offer = std::get_if<fennec::protocol::MsgFileOffer>(&message)) {
        onOffer(*offer);
    } else if (const auto* accept = std::get_if<fennec::protocol::MsgFileAccept>(&message)) {
        onAccept(*accept);
    } else if (const auto* data = std::get_if<fennec::protocol::MsgFileData>(&message)) {
        onData(*data);
    } else if (const auto* cancel = std::get_if<fennec::protocol::MsgFileCancel>(&message)) {
        if (receive_ != nullptr && receive_->offer.transfer_id == cancel->transfer_id) {
            qInfo() << "[attach] receive cancelled by peer:" << receive_->name;
            finishReceive(AttachmentState::Cancelled, QStringLiteral("对端取消"));
        } else if (send_ != nullptr && send_->tid == cancel->transfer_id) {
            qInfo() << "[attach] send cancelled by peer:" << send_->name;
            finishSend(AttachmentState::Cancelled, QStringLiteral("对端取消"));
        }
    } else if (const auto* result = std::get_if<fennec::protocol::MsgFileResult>(&message)) {
        onResult(*result);
    }
}

bool AttachmentTransferService::enqueue(const AttachmentRequest& request) {
    if (queue_.size() >= kMaxQueue) return false;
    const QFileInfo info(request.path);
    if (!info.isFile() || !info.isReadable()) {
        qWarning().noquote() << "[attach] request rejected, not a readable file:" << request.path;
        return false;
    }
    queue_.push_back(request);
    AttachmentEvent queued;
    queued.direction = AttachmentDirection::Send;
    queued.message_id = request.message_id;
    queued.purpose = request.purpose;
    queued.file_name = sanitizeFileName(info.fileName());
    queued.total_bytes = info.size();
    queued.state = AttachmentState::Queued;
    emitEvent(queued);
    startNext();
    return true;
}

void AttachmentTransferService::cancelActive() {
    if (send_ != nullptr) {
        send_control_(fennec::protocol::MsgFileCancel{
            send_->tid, fennec::protocol::attachment::cancel_reason::UserCancel});
        finishSend(AttachmentState::Cancelled, QStringLiteral("本端取消"));
    }
    if (receive_ != nullptr) {
        send_control_(fennec::protocol::MsgFileCancel{
            receive_->offer.transfer_id,
            fennec::protocol::attachment::cancel_reason::UserCancel});
        finishReceive(AttachmentState::Cancelled, QStringLiteral("本端取消"));
    }
}

void AttachmentTransferService::abort(const QString& reason) {
    ++generation_;
    if (send_ != nullptr) {
        if (send_->accept_timer != 0) core_.cancel(send_->accept_timer);
        if (send_->result_timer != 0) core_.cancel(send_->result_timer);
        qWarning().noquote() << "[attach] send aborted:" << send_->name << reason;
        AttachmentEvent event;
        event.direction = AttachmentDirection::Send;
        event.transfer_id = send_->tid;
        event.message_id = send_->request.message_id;
        event.purpose = send_->request.purpose;
        event.file_name = send_->name;
        event.total_bytes = send_->total;
        event.bytes_done = send_->bytes;
        event.state = AttachmentState::Failed;
        event.error = reason;
        emitEvent(event);
        send_.reset();
    }
    while (!queue_.empty()) {
        const auto& request = queue_.front();
        AttachmentEvent event;
        event.direction = AttachmentDirection::Send;
        event.message_id = request.message_id;
        event.purpose = request.purpose;
        event.file_name = sanitizeFileName(QFileInfo(request.path).fileName());
        event.total_bytes = QFileInfo(request.path).size();
        event.state = AttachmentState::Failed;
        event.error = reason;
        emitEvent(event);
        queue_.pop_front();
    }
    if (receive_ != nullptr) {
        qWarning().noquote() << "[attach] receive aborted:" << receive_->name << reason;
        finishReceive(AttachmentState::Failed, reason);
    }
}

void AttachmentTransferService::startNext() {
    if (starting_ || send_ != nullptr || receive_ != nullptr || queue_.empty()) return;
    starting_ = true;
    while (send_ == nullptr && receive_ == nullptr && !queue_.empty()) {
        AttachmentRequest request = std::move(queue_.front());
        queue_.pop_front();
        startSend(std::move(request));
    }
    starting_ = false;
}

void AttachmentTransferService::startSend(AttachmentRequest request) {
    const QFileInfo info(request.path);
    if (!info.isFile()) {
        qWarning().noquote() << "[attach] send file not found:" << request.path;
        AttachmentEvent event;
        event.direction = AttachmentDirection::Send;
        event.message_id = request.message_id;
        event.purpose = request.purpose;
        event.file_name = sanitizeFileName(info.fileName());
        event.state = AttachmentState::Failed;
        event.error = QStringLiteral("源文件不存在");
        emitEvent(event);
        return;
    }
    auto state = std::make_unique<SendState>();
    state->tid = next_tid_++;
    if (next_tid_ == 0) next_tid_ = 1;
    state->request = std::move(request);
    state->request.caption = truncated_utf8(
        state->request.caption.trimmed(), fennec::protocol::attachment::MaxCaptionBytes);
    state->name = sanitizeFileName(info.fileName());
    state->path = info.absoluteFilePath();
    state->total = info.size();
    if (state->total < 0) {
        qWarning() << "[attach] send file size invalid";
        return;
    }
    send_ = std::move(state);
    ++generation_;
    const std::uint64_t generation = generation_;
    const QString state_path = send_->path;
    const std::int64_t total = send_->total;
    auto guard = alive_;

    AttachmentEvent started;
    started.direction = AttachmentDirection::Send;
    started.transfer_id = send_->tid;
    started.message_id = send_->request.message_id;
    started.purpose = send_->request.purpose;
    started.file_name = send_->name;
    started.total_bytes = total;
    started.state = AttachmentState::Sending;
    emitEvent(started);
    qInfo().noquote() << "[attach] pre-hashing for send:" << send_->name << total << "bytes";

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

void AttachmentTransferService::onHashReady(std::uint64_t generation, QByteArray sha,
                                            std::int64_t size, QString error) {
    if (generation != generation_ || send_ == nullptr) return;
    if (!error.isEmpty() || sha.size() != 32 || size != send_->total) {
        finishSend(AttachmentState::Failed,
                   error.isEmpty() ? QStringLiteral("源文件 SHA-256 计算失败") : error);
        return;
    }
    std::copy(sha.begin(), sha.end(), send_->sha.begin());
    fennec::protocol::MsgFileOffer offer;
    offer.message_id = send_->request.message_id;
    offer.transfer_id = send_->tid;
    offer.sent_at_ms = static_cast<std::uint64_t>(QDateTime::currentMSecsSinceEpoch());
    offer.purpose = send_->request.purpose;
    offer.name = send_->name.toStdString();
    offer.size = send_->total;
    std::copy(send_->sha.begin(), send_->sha.end(), offer.sha256.begin());
    offer.caption = send_->request.caption.toStdString();
    send_control_(offer);

    AttachmentEvent waiting;
    waiting.direction = AttachmentDirection::Send;
    waiting.transfer_id = send_->tid;
    waiting.message_id = send_->request.message_id;
    waiting.purpose = send_->request.purpose;
    waiting.file_name = send_->name;
    waiting.sha256 = QByteArray(reinterpret_cast<const char*>(send_->sha.data()), 32);
    waiting.total_bytes = send_->total;
    waiting.state = AttachmentState::WaitAccept;
    emitEvent(waiting);

    qInfo().noquote() << "[attach] OFFER sent:" << send_->name << send_->total
                      << "bytes tid=" << send_->tid;
    send_->accept_timer = core_.postAfter(std::chrono::milliseconds(kOfferTimeoutMs),
                                         [this, generation]() {
                                             if (generation != generation_ || !send_) return;
                                             send_->accept_timer = 0;
                                             finishSend(AttachmentState::Failed,
                                                        QStringLiteral("等待对端应答超时"));
                                         });
}

QString AttachmentTransferService::sanitizeFileName(const QString& raw) {
    return sanitized_name_impl(raw);
}

QString AttachmentTransferService::uniquePath(const QString& directory, const QString& name) {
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
    return dir.filePath(QStringLiteral("%1 (%2)%3")
                            .arg(stem)
                            .arg(QDateTime::currentMSecsSinceEpoch())
                            .arg(suffix));
}

QString AttachmentTransferService::resultText(std::uint8_t code) {
    return result_text_impl(code);
}

void AttachmentTransferService::onAccept(const fennec::protocol::MsgFileAccept& accept) {
    if (send_ == nullptr || send_->tid != accept.transfer_id) return;
    if (send_->accept_timer != 0) {
        core_.cancel(send_->accept_timer);
        send_->accept_timer = 0;
    }
    if (accept.result != fennec::protocol::attachment::accept_result::Accepted) {
        finishSend(AttachmentState::Failed,
                   accept.result == fennec::protocol::attachment::accept_result::Busy
                       ? QStringLiteral("对端忙")
                       : QStringLiteral("对端拒绝接收"));
        return;
    }
    send_->file = std::make_unique<QFile>(send_->path);
    if (!send_->file->open(QIODevice::ReadOnly)) {
        finishSend(AttachmentState::Failed,
                   QStringLiteral("打开源文件失败: %1").arg(send_->file->errorString()));
        return;
    }
    qInfo().noquote() << "[attach] ACCEPTED tid=" << send_->tid << send_->name;
    AttachmentEvent active;
    active.direction = AttachmentDirection::Send;
    active.transfer_id = send_->tid;
    active.message_id = send_->request.message_id;
    active.purpose = send_->request.purpose;
    active.file_name = send_->name;
    active.total_bytes = send_->total;
    active.state = AttachmentState::Sending;
    emitEvent(active);
    sendNextChunk();
}

void AttachmentTransferService::sendNextChunk() {
    if (send_ == nullptr) return;
    if (send_->total == 0) {
        send_->file->close();
        const std::uint64_t generation = generation_;
        send_->result_timer = core_.postAfter(std::chrono::milliseconds(kResultTimeoutMs),
                                              [this, generation]() {
                                                  if (generation != generation_ || !send_) return;
                                                  finishSend(AttachmentState::Failed,
                                                             QStringLiteral("等待传输结果超时"));
                                              });
        return;
    }
    const QByteArray chunk =
        send_->file->read(static_cast<qint64>(fennec::protocol::attachment::MaxChunkDataBytes));
    if (chunk.isEmpty()) {
        if (send_->file->atEnd()) {
            send_->file->close();
            const std::uint64_t generation = generation_;
            send_->result_timer = core_.postAfter(
                std::chrono::milliseconds(kResultTimeoutMs), [this, generation]() {
                    if (generation != generation_ || !send_) return;
                    finishSend(AttachmentState::Failed, QStringLiteral("等待传输结果超时"));
                });
            return;
        }
        send_control_(fennec::protocol::MsgFileCancel{
            send_->tid, fennec::protocol::attachment::cancel_reason::SourceError});
        finishSend(AttachmentState::Failed,
                   QStringLiteral("读取源文件失败: %1").arg(send_->file->errorString()));
        return;
    }

    fennec::protocol::MsgFileData frame;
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
                finishSend(AttachmentState::Failed, QStringLiteral("链路写入失败"));
                return;
            }
            send_->bytes += size;
            if (send_->bytes == send_->total ||
                send_->bytes / kProgressStep != (send_->bytes - size) / kProgressStep) {
                AttachmentEvent progress;
                progress.direction = AttachmentDirection::Send;
                progress.transfer_id = send_->tid;
                progress.message_id = send_->request.message_id;
                progress.purpose = send_->request.purpose;
                progress.file_name = send_->name;
                progress.total_bytes = send_->total;
                progress.bytes_done = send_->bytes;
                progress.state = AttachmentState::Sending;
                emitEvent(progress);
            }
            if (send_->bytes >= send_->total) {
                send_->file->close();
                send_->result_timer = core_.postAfter(
                    std::chrono::milliseconds(kResultTimeoutMs), [this, generation]() {
                        if (generation != generation_ || !send_) return;
                        finishSend(AttachmentState::Failed,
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

void AttachmentTransferService::onResult(const fennec::protocol::MsgFileResult& result) {
    if (send_ == nullptr || send_->tid != result.transfer_id) return;
    if (send_->result_timer != 0) {
        core_.cancel(send_->result_timer);
        send_->result_timer = 0;
    }
    if (result.result == fennec::protocol::attachment::result::Ok) {
        finishSend(AttachmentState::Completed);
    } else {
        finishSend(AttachmentState::Failed, resultText(result.result));
    }
}

void AttachmentTransferService::finishSend(AttachmentState state, const QString& error) {
    if (send_ == nullptr) return;
    if (send_->accept_timer != 0) {
        core_.cancel(send_->accept_timer);
        send_->accept_timer = 0;
    }
    if (send_->result_timer != 0) {
        core_.cancel(send_->result_timer);
        send_->result_timer = 0;
    }
    AttachmentEvent event;
    event.direction = AttachmentDirection::Send;
    event.transfer_id = send_->tid;
    event.message_id = send_->request.message_id;
    event.purpose = send_->request.purpose;
    event.file_name = send_->name;
    event.sha256 = QByteArray(reinterpret_cast<const char*>(send_->sha.data()), 32);
    event.total_bytes = send_->total;
    event.bytes_done = send_->bytes;
    event.state = state;
    event.error = error;
    if (state == AttachmentState::Completed) {
        qInfo().noquote() << "[attach] send completed:" << send_->name << send_->bytes
                          << "bytes";
    } else {
        qWarning().noquote() << "[attach] send" << state_text(state) << send_->name << error;
    }
    send_.reset();
    emitEvent(event);
    startNext();
}

void AttachmentTransferService::onOffer(const fennec::protocol::MsgFileOffer& offer) {
    if (send_ != nullptr || receive_ != nullptr) {
        send_control_(fennec::protocol::MsgFileAccept{
            offer.transfer_id, fennec::protocol::attachment::accept_result::Busy});
        qWarning().noquote() << "[attach] offer rejected (busy):" << offer.name;
        return;
    }
    if (offer.size < 0) {
        send_control_(fennec::protocol::MsgFileAccept{
            offer.transfer_id, fennec::protocol::attachment::accept_result::Declined});
        qWarning() << "[attach] offer rejected: invalid metadata";
        return;
    }

    AttachmentOffer info;
    info.message_id = offer.message_id;
    info.transfer_id = offer.transfer_id;
    info.sent_at_ms = offer.sent_at_ms;
    info.purpose = offer.purpose;
    info.name = QString::fromStdString(offer.name);
    info.size = offer.size;
    info.sha256 = QByteArray(reinterpret_cast<const char*>(offer.sha256.data()),
                             static_cast<qsizetype>(offer.sha256.size()));
    info.caption = QString::fromStdString(offer.caption);

    const std::uint8_t decision = offer_policy_ ? offer_policy_(info)
                                                : fennec::protocol::attachment::accept_result::Accepted;
    if (decision != fennec::protocol::attachment::accept_result::Accepted) {
        send_control_(fennec::protocol::MsgFileAccept{offer.transfer_id, decision});
        return;
    }

    const QString directory = save_dir_ ? save_dir_() : QString();
    if (directory.isEmpty() || !QDir().mkpath(directory)) {
        send_control_(fennec::protocol::MsgFileAccept{
            offer.transfer_id, fennec::protocol::attachment::accept_result::Declined});
        qWarning() << "[attach] offer rejected: save directory unavailable";
        AttachmentEvent failed;
        failed.direction = AttachmentDirection::Receive;
        failed.transfer_id = info.transfer_id;
        failed.message_id = info.message_id;
        failed.purpose = info.purpose;
        failed.file_name = sanitizeFileName(info.name);
        failed.total_bytes = info.size;
        failed.state = AttachmentState::Failed;
        failed.error = QStringLiteral("保存目录不可用");
        emitEvent(failed);
        return;
    }
    const QString name = sanitizeFileName(info.name);
    const QString final_path = uniquePath(directory, name);
    const QString temp_path = final_path + QStringLiteral(".stpart");
    auto state = std::make_unique<ReceiveState>();
    state->offer = info;
    state->name = QFileInfo(final_path).fileName();
    state->total = offer.size;
    std::copy(offer.sha256.begin(), offer.sha256.end(), state->sha.begin());
    state->file = std::make_unique<QFile>(temp_path);
    if (!state->file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        send_control_(fennec::protocol::MsgFileAccept{
            offer.transfer_id, fennec::protocol::attachment::accept_result::Declined});
        qWarning().noquote() << "[attach] cannot open receive file:" << temp_path
                             << state->file->errorString();
        AttachmentEvent failed;
        failed.direction = AttachmentDirection::Receive;
        failed.transfer_id = info.transfer_id;
        failed.message_id = info.message_id;
        failed.purpose = info.purpose;
        failed.file_name = state->name;
        failed.total_bytes = info.size;
        failed.state = AttachmentState::Failed;
        failed.error = QStringLiteral("无法创建接收文件");
        emitEvent(failed);
        return;
    }
    state->temp_path = temp_path;
    state->final_path = final_path;
    receive_ = std::move(state);
    send_control_(fennec::protocol::MsgFileAccept{
        offer.transfer_id, fennec::protocol::attachment::accept_result::Accepted});
    qInfo().noquote() << "[attach] receiving" << receive_->name << receive_->total
                      << "bytes →" << final_path;

    AttachmentEvent active;
    active.direction = AttachmentDirection::Receive;
    active.transfer_id = receive_->offer.transfer_id;
    active.message_id = receive_->offer.message_id;
    active.purpose = receive_->offer.purpose;
    active.file_name = receive_->name;
    active.caption = receive_->offer.caption;
    active.sha256 = receive_->offer.sha256;
    active.total_bytes = receive_->total;
    active.state = AttachmentState::Receiving;
    emitEvent(active);
    if (receive_->total == 0) completeReceive();
}

void AttachmentTransferService::onData(const fennec::protocol::MsgFileData& data) {
    if (receive_ == nullptr || receive_->offer.transfer_id != data.transfer_id) return;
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
        send_control_(fennec::protocol::MsgFileResult{
            receive_->offer.transfer_id, fennec::protocol::attachment::result::SizeMismatch});
        qWarning().noquote() << "[attach] received too much data:" << receive_->name;
        finishReceive(AttachmentState::Failed, QStringLiteral("数据超长，文件已删除"));
        return;
    }
    if (receive_->bytes / kProgressStep !=
            (receive_->bytes - static_cast<std::int64_t>(data.data.size())) / kProgressStep ||
        receive_->bytes == receive_->total) {
        AttachmentEvent progress;
        progress.direction = AttachmentDirection::Receive;
        progress.transfer_id = receive_->offer.transfer_id;
        progress.message_id = receive_->offer.message_id;
        progress.purpose = receive_->offer.purpose;
        progress.file_name = receive_->name;
        progress.total_bytes = receive_->total;
        progress.bytes_done = receive_->bytes;
        progress.state = AttachmentState::Receiving;
        emitEvent(progress);
    }
    if (receive_->bytes == receive_->total) completeReceive();
}

void AttachmentTransferService::completeReceive() {
    if (receive_ == nullptr) return;
    receive_->file->close();
    const QByteArray actual = receive_->hash.result();
    const bool matches =
        actual.size() == static_cast<int>(receive_->sha.size()) &&
        std::memcmp(actual.constData(), receive_->sha.data(), receive_->sha.size()) == 0;
    if (!matches) {
        send_control_(fennec::protocol::MsgFileResult{
            receive_->offer.transfer_id, fennec::protocol::attachment::result::HashMismatch});
        qWarning().noquote() << "[attach] SHA-256 mismatch:" << receive_->name
                             << "actual=" << actual.toHex()
                             << "expected="
                             << QByteArray(reinterpret_cast<const char*>(receive_->sha.data()),
                                           static_cast<qsizetype>(receive_->sha.size()))
                                    .toHex();
        finishReceive(AttachmentState::Failed, QStringLiteral("哈希不一致，文件已删除"));
        return;
    }
    const QString temp_path = receive_->temp_path;
    const QString final_path = receive_->final_path;
    receive_->file.reset();
    if (!QFile::rename(temp_path, final_path)) {
        send_control_(fennec::protocol::MsgFileResult{
            receive_->offer.transfer_id, fennec::protocol::attachment::result::IoError});
        qWarning().noquote() << "[attach] rename failed:" << final_path;
        finishReceive(AttachmentState::Failed, QStringLiteral("落盘改名失败"));
        return;
    }
    send_control_(fennec::protocol::MsgFileResult{
        receive_->offer.transfer_id, fennec::protocol::attachment::result::Ok});
    qInfo().noquote() << "[attach] receive completed:" << final_path;
    finishReceive(AttachmentState::Completed);
}

void AttachmentTransferService::failReceive(const QString& error, bool send_cancel) {
    if (receive_ == nullptr) return;
    const auto tid = receive_->offer.transfer_id;
    if (send_cancel) {
        send_control_(fennec::protocol::MsgFileCancel{
            tid, fennec::protocol::attachment::cancel_reason::ReceiverError});
    }
    finishReceive(AttachmentState::Failed, error);
}

void AttachmentTransferService::cleanupReceive() {
    if (receive_ == nullptr) return;
    if (receive_->file) {
        receive_->file->close();
        receive_->file.reset();
    }
    QFile::remove(receive_->temp_path);
    receive_.reset();
}

void AttachmentTransferService::finishReceive(AttachmentState state, const QString& error) {
    if (receive_ == nullptr) return;
    const AttachmentOffer offer = receive_->offer;
    const QString name = receive_->name;
    const std::int64_t total = receive_->total;
    const std::int64_t bytes = receive_->bytes;
    const QString final_path = receive_->final_path;
    const bool completed = state == AttachmentState::Completed;
    cleanupReceive();

    AttachmentEvent event;
    event.direction = AttachmentDirection::Receive;
    event.transfer_id = offer.transfer_id;
    event.message_id = offer.message_id;
    event.purpose = offer.purpose;
    event.file_name = name;
    event.final_path = completed ? final_path : QString();
    event.caption = offer.caption;
    event.sha256 = offer.sha256;
    event.total_bytes = total;
    event.bytes_done = bytes;
    event.state = state;
    event.error = error;
    emitEvent(event);
    startNext();
}

void AttachmentTransferService::emitEvent(const AttachmentEvent& event) const {
    if (event_sink_) event_sink_(event);
}

}  // namespace fennec::domain
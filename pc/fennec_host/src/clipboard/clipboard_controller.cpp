#include "fennec/host/clipboard/clipboard_controller.h"

#include <QDateTime>
#include <QDebug>
#include <QImage>
#include <QMetaObject>
#include <QPointer>
#include <QThread>

#include <algorithm>
#include <optional>
#include <string>
#include <utility>

#include "fennec/domain/inject_worker.h"
#include "fennec/host/clipboard/clipboard_table_sync.h"
#include "fennec/host/clipboard/clipboard_thumbnail_cache.h"
#include "fennec/protocol/constants.h"

namespace fennec::host {
namespace {

QString format_bytes(int bytes) {
    if (bytes >= 1024 * 1024) {
        return QStringLiteral("%1 MB").arg(static_cast<double>(bytes) / (1024.0 * 1024.0),
                                           0, 'f', 1);
    }
    if (bytes >= 1024) {
        return QStringLiteral("%1 KB").arg(static_cast<double>(bytes) / 1024.0, 0, 'f', 1);
    }
    return QStringLiteral("%1 B").arg(bytes);
}

QString now_text() {
    return QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
}

QString kind_text(ClipboardEntryKind kind) {
    return kind == ClipboardEntryKind::Image ? QStringLiteral("图片")
                                             : QStringLiteral("文本");
}

QByteArray toBytes(const std::string& value) {
    return QByteArray(value.data(), static_cast<qsizetype>(value.size()));
}

std::string toString(const QByteArray& value) {
    return std::string(value.constData(), static_cast<std::size_t>(value.size()));
}

}  // namespace

ClipboardController::ClipboardController(fennec::domain::IClipboardPort* port,
                                         fennec::domain::AgentSettings& settings,
                                         SaveSettingsFn save_settings,
                                         ApplySettingsFn apply_settings, QString tables_root,
                                         QObject* parent)
    : QObject(parent),
      port_(port),
      settings_(settings),
      save_settings_(std::move(save_settings)),
      apply_settings_(std::move(apply_settings)),
      table_store_(std::move(tables_root)) {
    QString load_error;
    if (!table_store_.load(&load_error) && !load_error.isEmpty()) {
        qWarning().noquote() << "[clipboard-tables]" << load_error;
    }
    table_sync_ = std::make_unique<ClipboardTableSync>(table_store_, *this);
    thumbnails_ = std::make_unique<ClipboardThumbnailCache>(
        table_store_.persistent() ? table_store_.root() : QString());

    if (port_ != nullptr) {
        port_->setReadyCallback([this](bool ok, std::string error) {
            setReady(ok, QString::fromStdString(error));
        });
        port_->setTextChangedCallback([this](std::string text) {
            const QByteArray bytes = toBytes(text);
            QMetaObject::invokeMethod(
                this, [this, bytes]() { onLocalText(bytes); }, Qt::QueuedConnection);
        });
        port_->setImageChangedCallback([this](std::string png) {
            const QByteArray bytes = toBytes(png);
            QMetaObject::invokeMethod(
                this, [this, bytes]() { onLocalImage(bytes); }, Qt::QueuedConnection);
        });
    }
}

ClipboardController::~ClipboardController() = default;

void ClipboardController::setPushNowHandler(PushNowFn handler) {
    push_now_ = std::move(handler);
}

void ClipboardController::setInjectWorker(fennec::domain::InjectWorker* injector) {
    injector_ = injector;
}

void ClipboardController::setTextEnabled(bool enabled) {
    settings_.clipboard_text_enabled = enabled;
    persist();
}

void ClipboardController::setPushOnConnect(bool enabled) {
    settings_.clipboard_push_on_connect = enabled;
    persist();
}

void ClipboardController::setImageEnabled(bool enabled) {
    settings_.clipboard_image_enabled = enabled;
    persist();
}

void ClipboardController::setImageMaxKb(int kb) {
    settings_.clipboard_image_max_kb = std::clamp(kb, 512, 4096);
    persist();
}

void ClipboardController::persist() {
    if (save_settings_) save_settings_();
    if (apply_settings_) apply_settings_();
}

void ClipboardController::setReady(bool ok, const QString& error) {
    ready_ = ok;
    emit readyChanged(ok, error);
    if (ok) requestSnapshot();
}

void ClipboardController::requestSnapshot() {
    if (port_ == nullptr) return;
    QPointer<ClipboardController> guard(this);
    port_->readText([guard](std::optional<std::string> text) {
        if (!guard) return;
        if (text.has_value() && !text->empty()) {
            const QString value = QString::fromUtf8(
                text->data(), static_cast<qsizetype>(text->size()));
            if (guard->initial_capture_pending_) {
                guard->initial_capture_pending_ = false;
                guard->onLocalText(QByteArray(text->data(),
                                             static_cast<qsizetype>(text->size())));
            }
            guard->text_preview_ =
                value.size() > 160 ? value.left(160) + QStringLiteral("…") : value;
            guard->image_preview_.clear();
            emit guard->snapshotChanged(guard->text_preview_, {});
            return;
        }
        guard->text_preview_.clear();
        guard->port_->readImage([guard](std::optional<std::string> png) {
            if (!guard) return;
            if (png.has_value() && !png->empty()) {
                if (guard->initial_capture_pending_) {
                    guard->initial_capture_pending_ = false;
                    guard->onLocalImage(QByteArray(png->data(),
                                                   static_cast<qsizetype>(png->size())));
                }
                guard->image_preview_ =
                    QStringLiteral("图片 %1 KB").arg(png->size() / 1024);
            } else {
                guard->initial_capture_pending_ = false;
                guard->image_preview_.clear();
            }
            emit guard->snapshotChanged({}, guard->image_preview_);
        });
    });
}

void ClipboardController::pushNow() {
    if (push_now_) push_now_();
    requestSnapshot();
}

void ClipboardController::pushStarted(QString kind, int bytes) {
    ClipboardRecord record;
    record.time = now_text();
    record.kind = std::move(kind);
    record.size = format_bytes(bytes);
    record.state = QStringLiteral("发送中");
    records_.prepend(record);
    if (records_.size() > 50) records_.resize(50);
    emit recordsChanged();
}

void ClipboardController::pushFinished(bool ok, QString detail) {
    for (auto& record : records_) {
        if (record.state != QStringLiteral("发送中") &&
            record.state != QStringLiteral("等待 ACK")) {
            continue;
        }
        record.state = ok ? QStringLiteral("成功") : QStringLiteral("失败");
        record.detail = std::move(detail);
        break;
    }
    emit recordsChanged();
}

void ClipboardController::pasteApplied(std::uint32_t id, std::uint8_t kind,
                                       std::uint8_t result) {
    ClipboardRecord record;
    record.time = now_text();
    record.kind = kind == 2 ? QStringLiteral("图片") : QStringLiteral("文本");
    record.size = QStringLiteral("#%1").arg(id);
    record.state = result == 0 ? QStringLiteral("已粘贴") : QStringLiteral("失败");
    record.detail = result == 0 ? QStringLiteral("手机 → PC → Ctrl+V")
                                : QStringLiteral("result=%1").arg(result);
    records_.prepend(record);
    if (records_.size() > 50) records_.resize(50);
    emit recordsChanged();
    requestSnapshot();
}

const ClipboardTableEntry* ClipboardController::currentEntry(ClipboardTableId table) const {
    return table_store_.current(table);
}

bool ClipboardController::tablesAttached() const {
    return table_sync_ != nullptr && table_sync_->attached();
}

void ClipboardController::onLocalText(const QByteArray& utf8) {
    if (!settings_.clipboard_text_enabled || utf8.isEmpty()) return;
    if (utf8.size() > ClipboardTableStore::MaxTextBytes) return;
    const auto result = table_store_.addLocal(
        ClipboardTableId::Pc, ClipboardEntryKind::Text, utf8, 0, 0,
        static_cast<std::uint64_t>(QDateTime::currentMSecsSinceEpoch()));
    if (!result.ok) return;
    if (table_sync_ != nullptr) {
        table_sync_->publishAdd(result.id, result.deduped, result.evicted);
    }
    notifyTablesChanged();
}

void ClipboardController::onLocalImage(const QByteArray& png) {
    if (!settings_.clipboard_image_enabled || png.isEmpty()) return;
    if (png.size() > ClipboardTableStore::MaxImageBytes) return;
    const int limit_kb = std::clamp(settings_.clipboard_image_max_kb, 512, 4096);
    if (png.size() > limit_kb * 1024) {
        appendRecord(QStringLiteral("图片"), format_bytes(static_cast<int>(png.size())),
                     QStringLiteral("跳过"),
                     QStringLiteral("超过图片上限 %1 KB").arg(limit_kb));
        return;
    }
    const QImage image = QImage::fromData(png, "PNG");
    const int width = image.isNull() ? 0 : image.width();
    const int height = image.isNull() ? 0 : image.height();
    const auto result = table_store_.addLocal(
        ClipboardTableId::Pc, ClipboardEntryKind::Image, png, width, height,
        static_cast<std::uint64_t>(QDateTime::currentMSecsSinceEpoch()));
    if (!result.ok) return;
    if (table_sync_ != nullptr) {
        table_sync_->publishAdd(result.id, result.deduped, result.evicted);
    }
    notifyTablesChanged();
}

void ClipboardController::refreshLegacyPreviews() {
    const auto* entry = table_store_.current(ClipboardTableId::Pc);
    if (entry == nullptr) {
        text_preview_.clear();
        image_preview_.clear();
        emit snapshotChanged({}, {});
        return;
    }
    if (entry->kind == ClipboardEntryKind::Image) {
        text_preview_.clear();
        const int size = entry->content.isEmpty() ? static_cast<int>(entry->size_bytes)
                                                   : entry->content.size();
        image_preview_ = ClipboardTableStore::makeImagePreview(size, entry->width, entry->height);
        emit snapshotChanged({}, image_preview_);
        return;
    }
    image_preview_.clear();
    QString text;
    if (!entry->content.isEmpty()) {
        text = QString::fromUtf8(entry->content);
    } else {
        text = entry->preview;
    }
    text.replace(u'\r', u' ');
    text.replace(u'\n', u' ');
    text_preview_ = text.size() > 160 ? text.left(160) + QStringLiteral("…") : text;
    emit snapshotChanged(text_preview_, {});
}

void ClipboardController::notifyTablesChanged() {
    refreshLegacyPreviews();
    emit tablesChanged();
}

bool ClipboardController::pinEntry(ClipboardTableId table, std::uint64_t id) {
    const auto* entry = table_store_.find(table, id);
    if (entry == nullptr) {
        appendRecord(QStringLiteral("条目"), QStringLiteral("#%1").arg(id), QStringLiteral("失败"),
                     QStringLiteral("条目不存在"));
        return false;
    }
    const bool target = !entry->pinned;
    const bool ok = table == ClipboardTableId::Pc
                        ? pinLocalSource(id, target, nullptr)
                        : table_sync_ != nullptr && table_sync_->requestPin(table, id, target);
    appendRecord(kind_text(entry->kind), format_bytes(static_cast<int>(entry->size_bytes)),
                 ok ? QStringLiteral("成功") : QStringLiteral("失败"),
                 target ? QStringLiteral("置顶条目") : QStringLiteral("取消置顶"));
    return ok;
}

bool ClipboardController::deleteEntry(ClipboardTableId table, std::uint64_t id) {
    const auto* entry = table_store_.find(table, id);
    const bool ok = table == ClipboardTableId::Pc ? removeLocalSource(id, nullptr)
                                                  : table_sync_ != nullptr &&
                                                        table_sync_->requestRemove(table, id);
    appendRecord(entry != nullptr ? kind_text(entry->kind) : QStringLiteral("条目"),
                 entry != nullptr ? format_bytes(static_cast<int>(entry->size_bytes))
                                  : QStringLiteral("#%1").arg(id),
                 ok ? QStringLiteral("成功") : QStringLiteral("失败"),
                 QStringLiteral("删除条目"));
    return ok;
}

bool ClipboardController::clearTable(ClipboardTableId table) {
    const qint64 bytes = table_store_.totalBytes(table);
    const bool ok = table == ClipboardTableId::Pc
                        ? clearLocalSource(nullptr)
                        : table_sync_ != nullptr && table_sync_->requestClear(table);
    appendRecord(QStringLiteral("表"), format_bytes(static_cast<int>(bytes)),
                 ok ? QStringLiteral("成功") : QStringLiteral("失败"),
                 table == ClipboardTableId::Pc ? QStringLiteral("清空 PC 表")
                                               : QStringLiteral("清空安卓表"));
    return ok;
}

bool ClipboardController::requestSync(ClipboardTableId table) {
    bool ok = table_sync_ != nullptr;
    if (ok) {
        if (table == ClipboardTableId::Pc) {
            table_sync_->sendSnapshot(ClipboardTableId::Pc);
        } else {
            ok = table_sync_->requestSnapshot(table);
        }
    }
    appendRecord(QStringLiteral("表"), QStringLiteral("—"),
                 ok ? QStringLiteral("已请求") : QStringLiteral("失败"),
                 table == ClipboardTableId::Pc ? QStringLiteral("推送 PC 表快照")
                                               : QStringLiteral("请求安卓表快照"));
    return ok;
}

bool ClipboardController::copyEntryToPc(ClipboardTableId table, std::uint64_t id) {
    const auto* entry = table_store_.find(table, id);
    if (entry == nullptr || port_ == nullptr) {
        appendRecord(QStringLiteral("条目"), QStringLiteral("#%1").arg(id),
                     QStringLiteral("失败"), QStringLiteral("条目不存在或剪贴板端口不可用"));
        return false;
    }
    if (entry->content.isEmpty()) {
        appendRecord(kind_text(entry->kind), format_bytes(static_cast<int>(entry->size_bytes)),
                     QStringLiteral("失败"), QStringLiteral("条目正文尚未同步"));
        return false;
    }
    const QByteArray content = entry->content;
    if (entry->kind == ClipboardEntryKind::Text) {
        port_->writeText(toString(content), {});
    } else {
        port_->writeImage(toString(content), {});
    }
    appendRecord(kind_text(entry->kind), format_bytes(static_cast<int>(entry->size_bytes)),
                 QStringLiteral("成功"), QStringLiteral("复制到 PC 剪贴板"));
    return true;
}

bool ClipboardController::applyEntryToAndroid(ClipboardTableId table, std::uint64_t id) {
    const auto* entry = table_store_.find(table, id);
    const bool ok = entry != nullptr && table_sync_ != nullptr &&
                    table_sync_->requestApplyEntry(table, id);
    appendRecord(entry != nullptr ? kind_text(entry->kind) : QStringLiteral("条目"),
                 entry != nullptr ? format_bytes(static_cast<int>(entry->size_bytes))
                                  : QStringLiteral("#%1").arg(id),
                 ok ? QStringLiteral("已请求") : QStringLiteral("失败"),
                 QStringLiteral("发送到手机"));
    return ok;
}

QByteArray ClipboardController::thumbnailPng(ClipboardTableId table, std::uint64_t id,
                                             int max_edge) {
    const auto* entry = table_store_.find(table, id);
    if (entry == nullptr || entry->kind != ClipboardEntryKind::Image ||
        entry->content.isEmpty() || thumbnails_ == nullptr) {
        return {};
    }
    const QByteArray sha(reinterpret_cast<const char*>(entry->sha256.data()),
                         static_cast<qsizetype>(entry->sha256.size()));
    return thumbnails_->png(sha, entry->content, max_edge);
}

void ClipboardController::appendRecord(QString kind, QString size, QString state,
                                       QString detail) {
    ClipboardRecord record;
    record.time = now_text();
    record.kind = std::move(kind);
    record.size = std::move(size);
    record.state = std::move(state);
    record.detail = std::move(detail);
    records_.prepend(record);
    if (records_.size() > 50) records_.resize(50);
    emit recordsChanged();
}

bool ClipboardController::pinLocalSource(std::uint64_t id, bool pinned, QString* error) {
    if (!table_store_.setPinned(ClipboardTableId::Pc, id, pinned, error)) return false;
    if (table_sync_ != nullptr) table_sync_->publishPin(id, pinned);
    notifyTablesChanged();
    return true;
}

bool ClipboardController::removeLocalSource(std::uint64_t id, QString* error) {
    if (!table_store_.remove(ClipboardTableId::Pc, id)) {
        if (error != nullptr) *error = QStringLiteral("条目不存在");
        return false;
    }
    if (table_sync_ != nullptr) table_sync_->publishRemove(id);
    notifyTablesChanged();
    return true;
}

bool ClipboardController::clearLocalSource(QString* error) {
    if (!table_store_.clear(ClipboardTableId::Pc)) {
        if (error != nullptr) *error = QStringLiteral("清空失败");
        return false;
    }
    if (table_sync_ != nullptr) table_sync_->publishClear();
    notifyTablesChanged();
    return true;
}

void ClipboardController::writeClipboardContent(ClipboardEntryKind kind,
                                                const QByteArray& content, ResultFn done) {
    if (port_ == nullptr || content.isEmpty()) {
        if (done) done(fennec::protocol::clipboard_table::result::DecodeFailed);
        return;
    }
    auto finish = [this, done](bool ok) mutable {
        const std::uint8_t code =
            ok ? fennec::protocol::clipboard_table::result::Ok
               : fennec::protocol::clipboard_table::result::DecodeFailed;
        if (done) {
            QMetaObject::invokeMethod(
                this, [done, code]() mutable { done(code); }, Qt::QueuedConnection);
        }
    };
    if (kind == ClipboardEntryKind::Text) {
        port_->writeText(toString(content), finish);
    } else {
        port_->writeImage(toString(content), finish);
    }
}

void ClipboardController::pasteEntryToPc(ClipboardTableId table, std::uint64_t id,
                                         std::uint8_t flags, ResultFn done) {
    const auto* entry = table_store_.find(table, id);
    if (entry == nullptr) {
        if (done) done(fennec::protocol::clipboard_table::result::NotFound);
        return;
    }
    if (entry->content.isEmpty()) {
        if (done) done(fennec::protocol::clipboard_table::result::Busy);
        return;
    }
    const ClipboardEntryKind kind = entry->kind;
    const QByteArray content = entry->content;
    const bool inject = (flags & fennec::protocol::clipboard_table::PasteFlagCopyOnly) == 0;
    auto finish = [this, kind, inject, done](bool ok) mutable {
        if (!ok) {
            if (done) done(fennec::protocol::clipboard_table::result::DecodeFailed);
            return;
        }
        if (inject && injector_ != nullptr) {
            injector_->tapKey(0x56, fennec::protocol::key_mods::Ctrl, 30);
        }
        if (done) {
            const std::uint8_t code =
                inject && injector_ == nullptr
                    ? fennec::protocol::clipboard_table::result::Disabled
                    : fennec::protocol::clipboard_table::result::Ok;
            QMetaObject::invokeMethod(
                this, [done, code]() mutable { done(code); }, Qt::QueuedConnection);
        }
    };
    if (kind == ClipboardEntryKind::Text) {
        port_->writeText(toString(content), finish);
    } else {
        port_->writeImage(toString(content), finish);
    }
}

void ClipboardController::applyContentToPc(ClipboardEntryKind kind, const QByteArray& content,
                                           ResultFn done) {
    writeClipboardContent(kind, content, std::move(done));
}

void ClipboardController::importLegacyEntry(ClipboardEntryKind kind,
                                            std::uint64_t created_at_ms,
                                            const QByteArray& content,
                                            std::function<void(std::uint8_t, std::uint64_t)> done) {
    int width = 0;
    int height = 0;
    if (kind == ClipboardEntryKind::Image) {
        const QImage image = QImage::fromData(content, "PNG");
        width = image.isNull() ? 0 : image.width();
        height = image.isNull() ? 0 : image.height();
    }
    const auto result = table_store_.addLocal(ClipboardTableId::Pc, kind, content, width, height,
                                              created_at_ms);
    if (!result.ok) {
        if (done) done(fennec::protocol::clipboard_table::result::TooLarge, 0);
        return;
    }
    if (table_sync_ != nullptr) {
        table_sync_->publishAdd(result.id, result.deduped, result.evicted);
    }
    notifyTablesChanged();
    if (done) done(fennec::protocol::clipboard_table::result::Ok, result.id);
}

void ClipboardController::notifyTableOperationResult(ClipboardTableId table,
                                                     std::uint8_t action,
                                                     std::uint8_t result) {
    emit tableOperationResult(static_cast<int>(table), static_cast<int>(action),
                              static_cast<int>(result));
}

void ClipboardController::clipboardTableAttached(
    fennec::domain::IClipboardTableLink::SendFn send, std::uint32_t peer_caps) {
    if (thread() == QThread::currentThread()) {
        if (table_sync_ != nullptr) table_sync_->attach(std::move(send), peer_caps);
        return;
    }
    QMetaObject::invokeMethod(
        this,
        [this, send = std::move(send), peer_caps]() mutable {
            if (table_sync_ != nullptr) table_sync_->attach(std::move(send), peer_caps);
        },
        Qt::QueuedConnection);
}

void ClipboardController::clipboardTableDetached() {
    if (thread() == QThread::currentThread()) {
        if (table_sync_ != nullptr) table_sync_->detach();
        return;
    }
    QMetaObject::invokeMethod(
        this, [this]() { if (table_sync_ != nullptr) table_sync_->detach(); },
        Qt::QueuedConnection);
}

void ClipboardController::clipboardTableMessage(const fennec::protocol::Message& message) {
    if (thread() == QThread::currentThread()) {
        if (table_sync_ != nullptr) table_sync_->handleMessage(message);
        return;
    }
    QMetaObject::invokeMethod(
        this,
        [this, message]() { if (table_sync_ != nullptr) table_sync_->handleMessage(message); },
        Qt::QueuedConnection);
}

}  // namespace fennec::host
#include "st/host/clipboard_controller.h"

#include <QDateTime>
#include <QPointer>

#include <algorithm>
#include <optional>
#include <string>
#include <utility>

namespace st::host {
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

}  // namespace

ClipboardController::ClipboardController(st::domain::IClipboardPort* port,
                                         st::domain::AgentSettings& settings,
                                         SaveSettingsFn save_settings,
                                         ApplySettingsFn apply_settings,
                                         QObject* parent)
    : QObject(parent),
      port_(port),
      settings_(settings),
      save_settings_(std::move(save_settings)),
      apply_settings_(std::move(apply_settings)) {
    if (port_ != nullptr) {
        port_->setReadyCallback([this](bool ok, std::string error) {
            setReady(ok, QString::fromStdString(error));
        });
    }
}

void ClipboardController::setPushNowHandler(PushNowFn handler) {
    push_now_ = std::move(handler);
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
                guard->image_preview_ =
                    QStringLiteral("图片 %1 KB").arg(png->size() / 1024);
            } else {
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

}  // namespace st::host
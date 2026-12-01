// Clipboard feature facade (S2B): owns the clipboard UI state, settings toggles,
// snapshot reads and push history. AppController keeps only composition/routing.
#pragma once

#include <QObject>
#include <QString>
#include <QVector>

#include <cstdint>
#include <functional>

#include "st/domain/config/agent_settings.h"
#include "st/domain/ports/i_clipboard_port.h"

namespace st::host {

struct ClipboardRecord {
    QString time;
    QString kind;
    QString size;
    QString state;
    QString detail;
};

class ClipboardController : public QObject {
    Q_OBJECT

public:
    using SaveSettingsFn = std::function<bool()>;
    using ApplySettingsFn = std::function<void()>;
    using PushNowFn = std::function<void()>;

    ClipboardController(st::domain::IClipboardPort* port,
                        st::domain::AgentSettings& settings,
                        SaveSettingsFn save_settings,
                        ApplySettingsFn apply_settings,
                        QObject* parent = nullptr);

    // Set by AppController after the link runners exist; invoked by pushNow().
    void setPushNowHandler(PushNowFn handler);

    [[nodiscard]] bool portReady() const { return ready_; }
    [[nodiscard]] bool textEnabled() const {
        return settings_.clipboard_text_enabled;
    }
    [[nodiscard]] bool pushOnConnect() const {
        return settings_.clipboard_push_on_connect;
    }
    [[nodiscard]] bool imageEnabled() const {
        return settings_.clipboard_image_enabled;
    }
    [[nodiscard]] int imageMaxKb() const { return settings_.clipboard_image_max_kb; }
    void setTextEnabled(bool enabled);
    void setPushOnConnect(bool enabled);
    void setImageEnabled(bool enabled);
    void setImageMaxKb(int kb);

    [[nodiscard]] QString textPreview() const { return text_preview_; }
    [[nodiscard]] QString imagePreview() const { return image_preview_; }
    [[nodiscard]] QVector<ClipboardRecord> records() const { return records_; }

    void requestSnapshot();
    void pushNow();
    void pushStarted(QString kind, int bytes);
    void pushFinished(bool ok, QString detail);
    void pasteApplied(std::uint32_t id, std::uint8_t kind, std::uint8_t result);

signals:
    void readyChanged(bool ok, QString error);
    void recordsChanged();
    void snapshotChanged(QString text_preview, QString image_preview);

private:
    void setReady(bool ok, const QString& error);
    void persist();

    st::domain::IClipboardPort* port_ = nullptr;
    st::domain::AgentSettings& settings_;
    SaveSettingsFn save_settings_;
    ApplySettingsFn apply_settings_;
    PushNowFn push_now_;
    bool ready_ = false;
    QString text_preview_;
    QString image_preview_;
    QVector<ClipboardRecord> records_;
};

}  // namespace st::host
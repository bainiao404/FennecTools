// Clipboard feature facade (S2B): owns the clipboard UI state, settings toggles,
// snapshots, operation history and the v3 dual tables. AppController keeps only
// composition/routing. ClipboardTableSync owns protocol I/O; this class owns policy,
// capture and persistence.
#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QVector>

#include <cstdint>
#include <functional>
#include <memory>

#include "fennec/domain/config/agent_settings.h"
#include "fennec/domain/ports/i_clipboard_port.h"
#include "fennec/domain/ports/i_clipboard_table_link.h"
#include "fennec/host/clipboard/clipboard_table_store.h"

namespace fennec::domain {
class InjectWorker;
}

namespace fennec::host {

class ClipboardTableSync;
class ClipboardThumbnailCache;

struct ClipboardRecord {
    QString time;
    QString kind;
    QString size;
    QString state;
    QString detail;
};

class ClipboardController : public QObject, public fennec::domain::IClipboardTableLink {
    Q_OBJECT

public:
    using SaveSettingsFn = std::function<bool()>;
    using ApplySettingsFn = std::function<void()>;
    using PushNowFn = std::function<void()>;
    using ResultFn = std::function<void(std::uint8_t result)>;

    ClipboardController(fennec::domain::IClipboardPort* port,
                        fennec::domain::AgentSettings& settings,
                        SaveSettingsFn save_settings,
                        ApplySettingsFn apply_settings,
                        QString tables_root = {},
                        QObject* parent = nullptr);
    ~ClipboardController() override;

    // Set by AppController after the link runners exist; invoked by pushNow().
    void setPushNowHandler(PushNowFn handler);
    void setInjectWorker(fennec::domain::InjectWorker* injector);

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

    // ---- v3 dual tables -------------------------------------------------
    [[nodiscard]] ClipboardTableStore& tableStore() { return table_store_; }
    [[nodiscard]] const ClipboardTableStore& tableStore() const { return table_store_; }
    [[nodiscard]] ClipboardTableId localTable() const { return ClipboardTableId::Pc; }
    [[nodiscard]] ClipboardTableId remoteTable() const { return ClipboardTableId::Android; }
    [[nodiscard]] bool tablesAttached() const;
    [[nodiscard]] const ClipboardTableEntry* currentEntry(ClipboardTableId table) const;

    // Local-source operations are applied immediately; mirror operations are forwarded
    // to the source device and completed by the matching DELTA.
    bool pinEntry(ClipboardTableId table, std::uint64_t id);
    bool deleteEntry(ClipboardTableId table, std::uint64_t id);
    bool clearTable(ClipboardTableId table);
    bool requestSync(ClipboardTableId table);

    // Writes the cached entry to the PC clipboard. Returns false when the mirror entry
    // has no cached content yet.
    bool copyEntryToPc(ClipboardTableId table, std::uint64_t id);
    // Asks Android to write the cached entry to its clipboard.
    bool applyEntryToAndroid(ClipboardTableId table, std::uint64_t id);

    // Derived PNG preview of an image entry, scaled to fit max_edge. Empty when the entry
    // is missing or its content has not been mirrored yet. Cached by content SHA-256.
    [[nodiscard]] QByteArray thumbnailPng(ClipboardTableId table, std::uint64_t id,
                                          int max_edge = 160);

    // IClipboardTableLink (called from the per-link Session thread).
    void clipboardTableAttached(fennec::domain::IClipboardTableLink::SendFn send,
                                std::uint32_t peer_caps) override;
    void clipboardTableDetached() override;
    void clipboardTableMessage(const fennec::protocol::Message& message) override;

    // Internal callbacks used by ClipboardTableSync on the GUI thread.
    void notifyTablesChanged();
    void notifyTableOperationResult(ClipboardTableId table, std::uint8_t action,
                                    std::uint8_t result);
    void pasteEntryToPc(ClipboardTableId table, std::uint64_t id, std::uint8_t flags,
                        ResultFn done);
    void applyContentToPc(ClipboardEntryKind kind, const QByteArray& content, ResultFn done);
    void importLegacyEntry(ClipboardEntryKind kind, std::uint64_t created_at_ms,
                           const QByteArray& content,
                           std::function<void(std::uint8_t, std::uint64_t)> done);
    bool pinLocalSource(std::uint64_t id, bool pinned, QString* error);
    bool removeLocalSource(std::uint64_t id, QString* error);
    bool clearLocalSource(QString* error);

signals:
    void readyChanged(bool ok, QString error);
    void recordsChanged();
    void snapshotChanged(QString text_preview, QString image_preview);
    void tablesChanged();
    void tableOperationResult(int table, int action, int result);

private:
    void setReady(bool ok, const QString& error);
    void persist();
    void onLocalText(const QByteArray& utf8);
    void onLocalImage(const QByteArray& png);
    void refreshLegacyPreviews();
    void writeClipboardContent(ClipboardEntryKind kind, const QByteArray& content,
                               ResultFn done);
    void appendRecord(QString kind, QString size, QString state, QString detail);

    fennec::domain::IClipboardPort* port_ = nullptr;
    fennec::domain::AgentSettings& settings_;
    SaveSettingsFn save_settings_;
    ApplySettingsFn apply_settings_;
    PushNowFn push_now_;
    fennec::domain::InjectWorker* injector_ = nullptr;
    bool ready_ = false;
    bool initial_capture_pending_ = true;
    QString text_preview_;
    QString image_preview_;
    QVector<ClipboardRecord> records_;
    ClipboardTableStore table_store_;
    std::unique_ptr<ClipboardTableSync> table_sync_;
    std::unique_ptr<ClipboardThumbnailCache> thumbnails_;
};

}  // namespace fennec::host
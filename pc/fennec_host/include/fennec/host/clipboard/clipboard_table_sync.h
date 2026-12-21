// Protocol v3 dual-table synchronizer for the PC host.
//
// The PC table is the source table; the Android table is a mirror. On handshake both
// devices send their source-table snapshot and request the peer snapshot. Source
// mutations travel as DELTAs; missing content is fetched with ITEM_REQ/ITEM. Mirror
// management (pin/remove/clear) is proxied to the source device with TABLE_OP.
#pragma once

#include <QByteArray>
#include <QHash>
#include <QMap>
#include <QObject>
#include <QQueue>
#include <QSet>
#include <QTimer>
#include <QVector>

#include <cstdint>
#include <functional>
#include <memory>

#include "fennec/host/clipboard/clipboard_table_store.h"
#include "fennec/protocol/codec.h"

namespace fennec::host {

class ClipboardController;

class ClipboardTableSync final : public QObject {
public:
    using SendFn = std::function<bool(const fennec::protocol::Message&)>;

    ClipboardTableSync(ClipboardTableStore& store, ClipboardController& controller);
    ~ClipboardTableSync() override;

    ClipboardTableSync(const ClipboardTableSync&) = delete;
    ClipboardTableSync& operator=(const ClipboardTableSync&) = delete;

    void attach(SendFn send, std::uint32_t peer_caps);
    void detach();
    [[nodiscard]] bool attached() const { return attached_; }

    void handleMessage(const fennec::protocol::Message& message);

    // Source-side change broadcasts (called by ClipboardController on the GUI thread).
    void publishAdd(std::uint64_t id, bool update, const QVector<std::uint64_t>& evicted);
    void publishPin(std::uint64_t id, bool pinned);
    void publishRemove(std::uint64_t id);
    void publishClear();
    void sendSnapshot(ClipboardTableId table);
    void sendSnapshotPage(ClipboardTableId table, std::uint16_t start);

    // Mirror-side management. Returns false when the link is down.
    bool requestPin(ClipboardTableId table, std::uint64_t id, bool pinned);
    bool requestRemove(ClipboardTableId table, std::uint64_t id);
    bool requestClear(ClipboardTableId table);
    bool requestSnapshot(ClipboardTableId table);
    bool requestApplyEntry(ClipboardTableId table, std::uint64_t id);

private:
    struct SnapshotAccum {
        bool active = false;
        std::uint64_t revision = 0;
        std::uint16_t total = 0;
        QMap<std::uint16_t, QVector<ClipboardTableEntry>> pages;
        int count = 0;
    };

    struct IncomingItem {
        ClipboardTableId table = ClipboardTableId::Android;
        std::uint64_t id = 0;
        ClipboardEntryKind kind = ClipboardEntryKind::Text;
        std::uint32_t total = 0;
        std::array<std::uint8_t, 32> sha256{};
        QByteArray data;
    };

    struct IncomingContent {
        ClipboardEntryKind kind = ClipboardEntryKind::Text;
        std::uint32_t total = 0;
        QByteArray data;
    };

    struct IncomingImport {
        ClipboardEntryKind kind = ClipboardEntryKind::Text;
        std::uint64_t created_at_ms = 0;
        std::uint32_t total = 0;
        std::array<std::uint8_t, 32> sha256{};
        QByteArray data;
    };

    struct ItemRequest {
        ClipboardTableId table = ClipboardTableId::Android;
        std::uint64_t id = 0;
        ClipboardEntryKind kind = ClipboardEntryKind::Text;
        std::array<std::uint8_t, 32> sha256{};
    };

    void enqueue(fennec::protocol::Message message, bool bulk);
    void pump();
    void clearQueues();
    std::uint32_t nextRequestId();

    void handleSnapshot(const fennec::protocol::ClipboardTableSnapshot& message);
    void handleDelta(const fennec::protocol::ClipboardTableDelta& message);
    void handleItemRequest(const fennec::protocol::ClipboardTableItemRequest& message);
    void handleItem(const fennec::protocol::ClipboardTableItem& message);
    void handleItemAck(const fennec::protocol::ClipboardTableItemAck& message);
    void handleOp(const fennec::protocol::ClipboardTableOp& message);
    void handleTableResult(const fennec::protocol::ClipboardTableResult& message);
    void handlePasteByEntry(const fennec::protocol::ClipboardPasteByEntry& message);
    void handlePasteResult(const fennec::protocol::ClipboardPasteResult& message);
    void handleApplyResult(const fennec::protocol::ClipboardApplyResult& message);
    void handleApplyContent(const fennec::protocol::ClipboardApplyContent& message);
    void handleContentResult(const fennec::protocol::ClipboardContentResult& message);
    void handleImport(const fennec::protocol::ClipboardTableImport& message);
    void handleImportResult(const fennec::protocol::ClipboardTableImportResult& message);

    void applyCompletedSnapshot();
    void queueMissingContent();
    void requestNextContent();
    void sendItemError(std::uint32_t req_id, ClipboardTableId table, std::uint64_t id);
    void notifyChanged();
    [[nodiscard]] ClipboardTableId localTable() const { return ClipboardTableId::Pc; }
    [[nodiscard]] ClipboardTableId remoteTable() const { return ClipboardTableId::Android; }

    ClipboardTableStore& store_;
    ClipboardController& controller_;
    SendFn send_;
    bool attached_ = false;
    std::uint32_t next_req_ = 1;

    QQueue<fennec::protocol::Message> control_queue_;
    QQueue<fennec::protocol::Message> bulk_queue_;
    QTimer pump_timer_;

    SnapshotAccum snapshot_;
    bool deferred_delta_after_snapshot_ = false;
    QSet<std::uint64_t> queued_content_;
    QQueue<ItemRequest> content_queue_;
    std::uint32_t content_req_ = 0;
    bool content_inflight_ = false;
    QHash<std::uint32_t, IncomingItem> incoming_items_;
    QHash<std::uint32_t, IncomingContent> incoming_contents_;
    QHash<std::uint32_t, IncomingImport> incoming_imports_;
    QHash<std::uint32_t, ItemRequest> pending_requests_;
};

}  // namespace fennec::host
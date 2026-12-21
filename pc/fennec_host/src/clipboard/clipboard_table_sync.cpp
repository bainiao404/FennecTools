#include "fennec/host/clipboard/clipboard_table_sync.h"

#include <QCryptographicHash>
#include <QDebug>
#include <QString>

#include <algorithm>
#include <type_traits>
#include <utility>

#include "fennec/host/clipboard/clipboard_controller.h"
#include "fennec/protocol/constants.h"

namespace fennec::host {
namespace {

using namespace fennec::protocol;

ClipboardTableId tableFromWire(std::uint8_t table) {
    return table == clipboard_table::TableAndroid ? ClipboardTableId::Android
                                                   : ClipboardTableId::Pc;
}

std::uint8_t tableToWire(ClipboardTableId table) {
    return table == ClipboardTableId::Android ? clipboard_table::TableAndroid
                                              : clipboard_table::TablePc;
}

ClipboardEntryKind kindFromWire(std::uint8_t kind) {
    return kind == clipboard_table::KindImage ? ClipboardEntryKind::Image
                                              : ClipboardEntryKind::Text;
}

std::uint8_t kindToWire(ClipboardEntryKind kind) {
    return kind == ClipboardEntryKind::Image ? clipboard_table::KindImage
                                             : clipboard_table::KindText;
}

QByteArray previewBytes(const QString& preview) {
    QByteArray bytes = preview.toUtf8();
    if (bytes.size() <= ClipboardTableStore::MaxPreviewBytes) return bytes;
    QString clipped;
    for (const QChar ch : preview) {
        clipped.append(ch);
        if (clipped.toUtf8().size() > ClipboardTableStore::MaxPreviewBytes) {
            clipped.chop(1);
            break;
        }
    }
    return clipped.toUtf8();
}

ClipboardTableEntry fromWire(const fennec::protocol::ClipboardTableEntry& wire) {
    ClipboardTableEntry entry;
    entry.id = wire.id;
    entry.kind = kindFromWire(wire.kind);
    entry.pinned = (wire.flags & clipboard_table::EntryFlagPinned) != 0;
    entry.created_at_ms = wire.created_at_ms;
    entry.size_bytes = wire.size_bytes;
    entry.width = wire.width;
    entry.height = wire.height;
    entry.sha256 = wire.sha256;
    entry.preview = QString::fromUtf8(wire.preview.data(),
                                      static_cast<qsizetype>(wire.preview.size()));
    return entry;
}

fennec::protocol::ClipboardTableEntry toWire(const ClipboardTableEntry& entry) {
    fennec::protocol::ClipboardTableEntry wire;
    wire.id = entry.id;
    wire.kind = kindToWire(entry.kind);
    wire.flags = entry.pinned ? clipboard_table::EntryFlagPinned : 0;
    wire.created_at_ms = entry.created_at_ms;
    wire.size_bytes = entry.size_bytes;
    wire.width = entry.width;
    wire.height = entry.height;
    wire.sha256 = entry.sha256;
    const QByteArray preview = previewBytes(entry.preview);
    wire.preview.assign(preview.constData(), static_cast<std::size_t>(preview.size()));
    return wire;
}

bool sameHash(const std::array<std::uint8_t, 32>& a, const QByteArray& digest) {
    return digest.size() == 32 &&
           std::equal(a.begin(), a.end(),
                      reinterpret_cast<const std::uint8_t*>(digest.constData()));
}

std::array<std::uint8_t, 32> toArray(const QByteArray& digest) {
    std::array<std::uint8_t, 32> out{};
    std::copy(digest.begin(), digest.end(), reinterpret_cast<char*>(out.data()));
    return out;
}

QByteArray fromHash(const std::array<std::uint8_t, 32>& hash) {
    return QByteArray(reinterpret_cast<const char*>(hash.data()), 32);
}

}  // namespace

ClipboardTableSync::ClipboardTableSync(ClipboardTableStore& store,
                                       ClipboardController& controller)
    : QObject(nullptr), store_(store), controller_(controller) {
    pump_timer_.setInterval(5);
    pump_timer_.setSingleShot(false);
    connect(&pump_timer_, &QTimer::timeout, this, &ClipboardTableSync::pump);
    pump_timer_.start();
}

ClipboardTableSync::~ClipboardTableSync() = default;

void ClipboardTableSync::attach(SendFn send, std::uint32_t peer_caps) {
    if ((peer_caps & caps::ClipboardTables) == 0) {
        detach();
        return;
    }
    send_ = std::move(send);
    attached_ = true;
    next_req_ = 1;
    clearQueues();
    snapshot_ = {};
    deferred_delta_after_snapshot_ = false;
    incoming_items_.clear();
    incoming_contents_.clear();
    incoming_imports_.clear();
    pending_requests_.clear();
    queued_content_.clear();
    while (!content_queue_.isEmpty()) content_queue_.dequeue();
    content_inflight_ = false;
    content_req_ = 0;

    sendSnapshot(localTable());
    requestSnapshot(remoteTable());
}

void ClipboardTableSync::detach() {
    attached_ = false;
    send_ = {};
    clearQueues();
    snapshot_ = {};
    deferred_delta_after_snapshot_ = false;
    incoming_items_.clear();
    incoming_contents_.clear();
    incoming_imports_.clear();
    pending_requests_.clear();
    queued_content_.clear();
    while (!content_queue_.isEmpty()) content_queue_.dequeue();
    content_inflight_ = false;
    content_req_ = 0;
}

void ClipboardTableSync::clearQueues() {
    control_queue_.clear();
    bulk_queue_.clear();
}

std::uint32_t ClipboardTableSync::nextRequestId() {
    if (next_req_ == 0) next_req_ = 1;
    return next_req_++;
}

void ClipboardTableSync::enqueue(fennec::protocol::Message message, bool bulk) {
    if (!attached_ || !send_) return;
    if (bulk) {
        bulk_queue_.enqueue(std::move(message));
    } else {
        control_queue_.enqueue(std::move(message));
    }
    pump();
}

void ClipboardTableSync::pump() {
    if (!attached_ || !send_) return;
    int sent = 0;
    while (!control_queue_.isEmpty() && sent < 12) {
        if (!send_(control_queue_.head())) break;
        control_queue_.dequeue();
        ++sent;
    }
    while (!bulk_queue_.isEmpty() && sent < 36) {
        if (!send_(bulk_queue_.head())) break;
        bulk_queue_.dequeue();
        ++sent;
    }
}

void ClipboardTableSync::sendSnapshot(ClipboardTableId table) {
    const auto& entries = store_.entries(table);
    const auto revision = store_.revision(table);
    if (entries.isEmpty()) {
        enqueue(fennec::protocol::ClipboardTableSnapshot{
                    tableToWire(table), revision, 0, 0, 0, {}},
                false);
        return;
    }
    for (int start = 0; start < entries.size(); start += clipboard_table::MaxEntriesPerSnapshot) {
        sendSnapshotPage(table, static_cast<std::uint16_t>(start));
    }
}

void ClipboardTableSync::sendSnapshotPage(ClipboardTableId table, std::uint16_t start) {
    const auto& entries = store_.entries(table);
    if (start >= entries.size()) return;
    const auto total = static_cast<std::uint16_t>(entries.size());
    const int end = std::min<int>(entries.size(),
                                  start + static_cast<int>(clipboard_table::MaxEntriesPerSnapshot));
    fennec::protocol::ClipboardTableSnapshot message;
    message.table = tableToWire(table);
    message.revision = store_.revision(table);
    message.start = start;
    message.total = total;
    for (int i = start; i < end; ++i) message.entries.push_back(toWire(entries[i]));
    enqueue(std::move(message), false);
}

void ClipboardTableSync::publishAdd(std::uint64_t id, bool update,
                                    const QVector<std::uint64_t>& evicted) {
    if (!attached_) return;
    const auto* entry = store_.find(localTable(), id);
    if (entry == nullptr) return;
    const auto revision = store_.revision(localTable());
    fennec::protocol::ClipboardTableDelta delta;
    delta.table = tableToWire(localTable());
    delta.revision = revision;
    delta.action = update ? clipboard_table::delta_action::Update
                          : clipboard_table::delta_action::Add;
    delta.id = id;
    delta.entry = toWire(*entry);
    enqueue(std::move(delta), false);
    for (const auto evicted_id : evicted) {
        fennec::protocol::ClipboardTableDelta removed;
        removed.table = tableToWire(localTable());
        removed.revision = revision;
        removed.action = clipboard_table::delta_action::Remove;
        removed.id = evicted_id;
        enqueue(std::move(removed), false);
    }
}

void ClipboardTableSync::publishPin(std::uint64_t id, bool pinned) {
    if (!attached_) return;
    const auto* entry = store_.find(localTable(), id);
    if (entry == nullptr) return;
    fennec::protocol::ClipboardTableDelta delta;
    delta.table = tableToWire(localTable());
    delta.revision = store_.revision(localTable());
    delta.action = pinned ? clipboard_table::delta_action::Pin
                          : clipboard_table::delta_action::Unpin;
    delta.id = id;
    delta.entry = toWire(*entry);
    enqueue(std::move(delta), false);
}

void ClipboardTableSync::publishRemove(std::uint64_t id) {
    if (!attached_) return;
    fennec::protocol::ClipboardTableDelta delta;
    delta.table = tableToWire(localTable());
    delta.revision = store_.revision(localTable());
    delta.action = clipboard_table::delta_action::Remove;
    delta.id = id;
    enqueue(std::move(delta), false);
}

void ClipboardTableSync::publishClear() {
    if (!attached_) return;
    fennec::protocol::ClipboardTableDelta delta;
    delta.table = tableToWire(localTable());
    delta.revision = store_.revision(localTable());
    delta.action = clipboard_table::delta_action::Clear;
    enqueue(std::move(delta), false);
}

bool ClipboardTableSync::requestPin(ClipboardTableId table, std::uint64_t id, bool pinned) {
    if (!attached_ || id == 0) return false;
    fennec::protocol::ClipboardTableOp op;
    op.req_id = nextRequestId();
    op.table = tableToWire(table);
    op.action = pinned ? clipboard_table::op_action::Pin : clipboard_table::op_action::Unpin;
    op.id = id;
    enqueue(std::move(op), false);
    return true;
}

bool ClipboardTableSync::requestRemove(ClipboardTableId table, std::uint64_t id) {
    if (!attached_ || id == 0) return false;
    fennec::protocol::ClipboardTableOp op;
    op.req_id = nextRequestId();
    op.table = tableToWire(table);
    op.action = clipboard_table::op_action::Remove;
    op.id = id;
    enqueue(std::move(op), false);
    return true;
}

bool ClipboardTableSync::requestClear(ClipboardTableId table) {
    if (!attached_) return false;
    fennec::protocol::ClipboardTableOp op;
    op.req_id = nextRequestId();
    op.table = tableToWire(table);
    op.action = clipboard_table::op_action::Clear;
    enqueue(std::move(op), false);
    return true;
}

bool ClipboardTableSync::requestSnapshot(ClipboardTableId table) {
    if (!attached_) return false;
    fennec::protocol::ClipboardTableOp op;
    op.req_id = nextRequestId();
    op.table = tableToWire(table);
    op.action = clipboard_table::op_action::SyncReq;
    enqueue(std::move(op), false);
    return true;
}

bool ClipboardTableSync::requestApplyEntry(ClipboardTableId table, std::uint64_t id) {
    if (!attached_ || id == 0) return false;
    fennec::protocol::ClipboardApplyEntry apply;
    apply.req_id = nextRequestId();
    apply.table = tableToWire(table);
    apply.id = id;
    enqueue(std::move(apply), false);
    return true;
}

void ClipboardTableSync::handleMessage(const fennec::protocol::Message& message) {
    std::visit(
        [this](const auto& value) {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, fennec::protocol::ClipboardTableSnapshot>) {
                handleSnapshot(value);
            } else if constexpr (std::is_same_v<T, fennec::protocol::ClipboardTableDelta>) {
                handleDelta(value);
            } else if constexpr (std::is_same_v<T, fennec::protocol::ClipboardTableItemRequest>) {
                handleItemRequest(value);
            } else if constexpr (std::is_same_v<T, fennec::protocol::ClipboardTableItem>) {
                handleItem(value);
            } else if constexpr (std::is_same_v<T, fennec::protocol::ClipboardTableItemAck>) {
                handleItemAck(value);
            } else if constexpr (std::is_same_v<T, fennec::protocol::ClipboardTableOp>) {
                handleOp(value);
            } else if constexpr (std::is_same_v<T, fennec::protocol::ClipboardTableResult>) {
                handleTableResult(value);
            } else if constexpr (std::is_same_v<T, fennec::protocol::ClipboardPasteByEntry>) {
                handlePasteByEntry(value);
            } else if constexpr (std::is_same_v<T, fennec::protocol::ClipboardPasteResult>) {
                handlePasteResult(value);
            } else if constexpr (std::is_same_v<T, fennec::protocol::ClipboardApplyEntry>) {
                // PC does not receive APPLY_ENTRY.
            } else if constexpr (std::is_same_v<T, fennec::protocol::ClipboardApplyResult>) {
                handleApplyResult(value);
            } else if constexpr (std::is_same_v<T, fennec::protocol::ClipboardApplyContent>) {
                handleApplyContent(value);
            } else if constexpr (std::is_same_v<T, fennec::protocol::ClipboardContentResult>) {
                handleContentResult(value);
            } else if constexpr (std::is_same_v<T, fennec::protocol::ClipboardTableImport>) {
                handleImport(value);
            } else if constexpr (std::is_same_v<T, fennec::protocol::ClipboardTableImportResult>) {
                handleImportResult(value);
            }
        },
        message);
}

void ClipboardTableSync::handleSnapshot(const fennec::protocol::ClipboardTableSnapshot& message) {
    if (!attached_ || tableFromWire(message.table) != remoteTable()) return;
    if (message.total > clipboard_table::MaxEntries ||
        message.entries.size() > clipboard_table::MaxEntriesPerSnapshot) {
        return;
    }
    const auto local_revision = store_.revision(remoteTable());
    if (message.revision < local_revision && !snapshot_.active) return;

    if (message.total == 0) {
        if (message.revision >= local_revision) {
            QString error;
            if (store_.replaceMirror(remoteTable(), message.revision, {}, &error)) {
                notifyChanged();
            }
        }
        return;
    }
    if (!snapshot_.active || snapshot_.revision != message.revision) {
        snapshot_ = {};
        snapshot_.active = true;
        snapshot_.revision = message.revision;
        snapshot_.total = message.total;
    }
    if (snapshot_.total != message.total) return;
    if (snapshot_.pages.contains(message.start)) return;
    if (static_cast<int>(message.start) + static_cast<int>(message.entries.size()) >
        message.total) return;
    QVector<ClipboardTableEntry> page;
    page.reserve(static_cast<int>(message.entries.size()));
    for (const auto& wire : message.entries) page.push_back(fromWire(wire));
    snapshot_.pages.insert(message.start, std::move(page));
    snapshot_.count += static_cast<int>(message.entries.size());
    if (snapshot_.count >= snapshot_.total) applyCompletedSnapshot();
}

void ClipboardTableSync::applyCompletedSnapshot() {
    if (!snapshot_.active) return;
    QVector<ClipboardTableEntry> entries;
    entries.reserve(snapshot_.total);
    std::uint16_t expected = 0;
    for (auto it = snapshot_.pages.begin(); it != snapshot_.pages.end(); ++it) {
        if (it.key() != expected) return;  // wait for the missing page
        for (const auto& entry : it.value()) entries.push_back(entry);
        expected = static_cast<std::uint16_t>(expected + it.value().size());
    }
    if (entries.size() != static_cast<int>(snapshot_.total)) return;
    QString error;
    if (store_.replaceMirror(remoteTable(), snapshot_.revision, entries, &error)) {
        snapshot_ = {};
        notifyChanged();
        if (deferred_delta_after_snapshot_) {
            deferred_delta_after_snapshot_ = false;
            requestSnapshot(remoteTable());
        } else {
            queueMissingContent();
            requestNextContent();
        }
    }
}

void ClipboardTableSync::handleDelta(const fennec::protocol::ClipboardTableDelta& message) {
    if (!attached_ || tableFromWire(message.table) != remoteTable()) return;
    const auto local_revision = store_.revision(remoteTable());
    if (message.revision < local_revision) return;
    if (local_revision > 0 && message.revision > local_revision + 1) {
        requestSnapshot(remoteTable());
        return;
    }
    if (snapshot_.active) {
        if (message.revision > snapshot_.revision) deferred_delta_after_snapshot_ = true;
        return;
    }
    ClipboardTableEntry meta;
    const ClipboardTableEntry* metadata = nullptr;
    if (clipboard_table::delta_action::has_metadata(message.action)) {
        meta = fromWire(message.entry);
        metadata = &meta;
    }
    QString error;
    bool need_snapshot = false;
    if (!store_.applyMirrorDelta(remoteTable(), message.revision, message.action, message.id,
                                 metadata, &error, &need_snapshot)) {
        requestSnapshot(remoteTable());
        return;
    }
    notifyChanged();
    if (need_snapshot) requestSnapshot(remoteTable());
    if (metadata != nullptr) {
        queueMissingContent();
        requestNextContent();
    }
}

void ClipboardTableSync::handleItemRequest(
    const fennec::protocol::ClipboardTableItemRequest& message) {
    if (!attached_ || tableFromWire(message.table) != localTable()) {
        sendItemError(message.req_id, tableFromWire(message.table), message.id);
        return;
    }
    const auto* entry = store_.find(localTable(), message.id);
    if (entry == nullptr || entry->content.isEmpty() ||
        !sameHash(entry->sha256, fromHash(message.sha256))) {
        sendItemError(message.req_id, localTable(), message.id);
        return;
    }
    const QByteArray content = entry->content;
    const int content_size = static_cast<int>(content.size());
    const int chunk_size = static_cast<int>(clipboard_table::ItemChunkDataBytes);
    for (int offset = 0; offset < content_size;) {
        const int n = std::min(chunk_size, content_size - offset);
        fennec::protocol::ClipboardTableItem item;
        item.req_id = message.req_id;
        item.table = tableToWire(localTable());
        item.id = entry->id;
        item.kind = kindToWire(entry->kind);
        item.total = static_cast<std::uint32_t>(content_size);
        item.sha256 = entry->sha256;
        item.fin = offset + n == content_size;
        const auto bytes = content.mid(offset, n);
        item.data.assign(bytes.constData(), bytes.constData() + bytes.size());
        enqueue(std::move(item), true);
        offset += n;
    }
}

void ClipboardTableSync::sendItemError(std::uint32_t req_id, ClipboardTableId table,
                                       std::uint64_t id) {
    fennec::protocol::ClipboardTableItem item;
    item.req_id = req_id;
    item.table = tableToWire(table);
    item.id = id;
    item.kind = clipboard_table::KindText;
    item.fin = true;
    item.error = true;
    item.total = 0;
    enqueue(std::move(item), false);
}

void ClipboardTableSync::handleItem(const fennec::protocol::ClipboardTableItem& message) {
    if (!attached_ || tableFromWire(message.table) != remoteTable()) return;
    auto request = pending_requests_.find(message.req_id);
    if (request == pending_requests_.end()) {
        fennec::protocol::ClipboardTableItemAck ack;
        ack.req_id = message.req_id;
        ack.table = message.table;
        ack.id = message.id;
        ack.result = clipboard_table::result::NotFound;
        enqueue(std::move(ack), false);
        return;
    }
    if (request->id != message.id || request->kind != kindFromWire(message.kind)) {
        return;
    }
    if (message.error) {
        fennec::protocol::ClipboardTableItemAck ack;
        ack.req_id = message.req_id;
        ack.table = message.table;
        ack.id = message.id;
        ack.result = clipboard_table::result::NotFound;
        enqueue(std::move(ack), false);
        pending_requests_.erase(request);
        queued_content_.remove(message.id);
        content_inflight_ = false;
        requestNextContent();
        return;
    }
    auto incoming = incoming_items_.find(message.req_id);
    if (incoming == incoming_items_.end()) {
        IncomingItem item;
        item.table = remoteTable();
        item.id = message.id;
        item.kind = kindFromWire(message.kind);
        item.total = message.total;
        item.sha256 = message.sha256;
        incoming = incoming_items_.insert(message.req_id, item);
    }
    if (incoming->total != message.total || incoming->sha256 != message.sha256) {
        fennec::protocol::ClipboardTableItemAck ack;
        ack.req_id = message.req_id;
        ack.table = message.table;
        ack.id = message.id;
        ack.result = clipboard_table::result::DecodeFailed;
        enqueue(std::move(ack), false);
        incoming_items_.erase(incoming);
        pending_requests_.erase(request);
        queued_content_.remove(message.id);
        content_inflight_ = false;
        requestNextContent();
        return;
    }
    incoming->data.append(reinterpret_cast<const char*>(message.data.data()),
                                static_cast<qsizetype>(message.data.size()));
    if (static_cast<std::uint32_t>(incoming->data.size()) > incoming->total) {
        fennec::protocol::ClipboardTableItemAck ack;
        ack.req_id = message.req_id;
        ack.table = message.table;
        ack.id = message.id;
        ack.result = clipboard_table::result::TooLarge;
        enqueue(std::move(ack), false);
        incoming_items_.erase(incoming);
        pending_requests_.erase(request);
        queued_content_.remove(message.id);
        content_inflight_ = false;
        requestNextContent();
        return;
    }

    if (!message.fin) return;
    std::uint8_t result = clipboard_table::result::DecodeFailed;
    const QByteArray digest = ClipboardTableStore::hashContent(incoming->data);
    if (static_cast<std::uint32_t>(incoming->data.size()) == incoming->total &&
        sameHash(incoming->sha256, digest)) {
        QString error;
        if (store_.storeContent(remoteTable(), incoming->id, incoming->data, &error)) {
            result = clipboard_table::result::Ok;
        }
    }
    fennec::protocol::ClipboardTableItemAck ack;
    ack.req_id = message.req_id;
    ack.table = message.table;
    ack.id = message.id;
    ack.result = result;
    enqueue(std::move(ack), false);
    incoming_items_.erase(incoming);
    pending_requests_.erase(request);
    content_inflight_ = false;
    if (result == clipboard_table::result::Ok) {
        notifyChanged();
        queued_content_.remove(message.id);
        requestNextContent();
    } else {
        queued_content_.remove(message.id);
        requestNextContent();
    }
}

void ClipboardTableSync::handleItemAck(const fennec::protocol::ClipboardTableItemAck& message) {
    // ACKs complete peer-side requests; the source does not retransmit.
    Q_UNUSED(message);
}

void ClipboardTableSync::handleOp(const fennec::protocol::ClipboardTableOp& message) {
    if (!attached_ || tableFromWire(message.table) != localTable()) return;
    std::uint8_t result = clipboard_table::result::Ok;
    QString error;
    switch (message.action) {
        case clipboard_table::op_action::Pin:
            if (!controller_.pinLocalSource(message.id, true, &error)) {
                result = error.contains(QStringLiteral("上限"))
                             ? clipboard_table::result::Denied
                             : clipboard_table::result::NotFound;
            }
            break;
        case clipboard_table::op_action::Unpin:
            if (!controller_.pinLocalSource(message.id, false, &error)) {
                result = clipboard_table::result::NotFound;
            }
            break;
        case clipboard_table::op_action::Remove:
            if (!controller_.removeLocalSource(message.id, &error)) {
                result = clipboard_table::result::NotFound;
            }
            break;
        case clipboard_table::op_action::Clear:
            controller_.clearLocalSource(&error);
            break;
        case clipboard_table::op_action::SyncReq:
            break;
        default:
            result = clipboard_table::result::Unsupported;
            break;
    }
    fennec::protocol::ClipboardTableResult reply;
    reply.req_id = message.req_id;
    reply.table = message.table;
    reply.action = message.action;
    reply.result = result;
    reply.revision = store_.revision(localTable());
    enqueue(std::move(reply), false);
    if (message.action == clipboard_table::op_action::SyncReq) {
        sendSnapshot(localTable());
    }
}

void ClipboardTableSync::handleTableResult(const fennec::protocol::ClipboardTableResult& message) {
    controller_.notifyTableOperationResult(tableFromWire(message.table), message.action,
                                           message.result);
}

void ClipboardTableSync::handlePasteByEntry(
    const fennec::protocol::ClipboardPasteByEntry& message) {
    const auto table = tableFromWire(message.table);
    controller_.pasteEntryToPc(
        table, message.id, message.flags,
        [this, message](std::uint8_t result) {
            fennec::protocol::ClipboardPasteResult reply;
            reply.req_id = message.req_id;
            reply.table = message.table;
            reply.id = message.id;
            reply.result = result;
            enqueue(std::move(reply), false);
        });
}

void ClipboardTableSync::handlePasteResult(const fennec::protocol::ClipboardPasteResult& message) {
    Q_UNUSED(message);
}

void ClipboardTableSync::handleApplyResult(const fennec::protocol::ClipboardApplyResult& message) {
    controller_.notifyTableOperationResult(tableFromWire(message.table),
                                           clipboard_table::op_action::SyncReq,
                                           message.result);
}

void ClipboardTableSync::handleApplyContent(
    const fennec::protocol::ClipboardApplyContent& message) {
    auto incoming = incoming_contents_.find(message.req_id);
    if (incoming == incoming_contents_.end()) {
        IncomingContent content;
        content.kind = kindFromWire(message.kind);
        content.total = message.total;
        incoming = incoming_contents_.insert(message.req_id, content);
    }
    incoming->data.append(reinterpret_cast<const char*>(message.data.data()),
                                static_cast<qsizetype>(message.data.size()));
    if (static_cast<std::uint32_t>(incoming->data.size()) > incoming->total) {
        incoming_contents_.erase(incoming);
        fennec::protocol::ClipboardContentResult result;
        result.req_id = message.req_id;
        result.result = clipboard_table::result::TooLarge;
        enqueue(std::move(result), false);
        return;
    }
    if (!message.fin) return;
    const QByteArray data = incoming->data;
    const auto kind = incoming->kind;
    const auto total = incoming->total;
    incoming_contents_.erase(incoming);
    if (data.size() != total) {
        fennec::protocol::ClipboardContentResult result;
        result.req_id = message.req_id;
        result.result = clipboard_table::result::DecodeFailed;
        enqueue(std::move(result), false);
        return;
    }
    controller_.applyContentToPc(
        kind, data, [this, req_id = message.req_id](std::uint8_t result) {
            fennec::protocol::ClipboardContentResult reply;
            reply.req_id = req_id;
            reply.result = result;
            enqueue(std::move(reply), false);
        });
}

void ClipboardTableSync::handleContentResult(
    const fennec::protocol::ClipboardContentResult& message) {
    controller_.notifyTableOperationResult(remoteTable(), clipboard_table::op_action::SyncReq,
                                           message.result);
}

void ClipboardTableSync::handleImport(const fennec::protocol::ClipboardTableImport& message) {
    auto incoming = incoming_imports_.find(message.req_id);
    if (incoming == incoming_imports_.end()) {
        IncomingImport content;
        content.kind = kindFromWire(message.kind);
        content.created_at_ms = message.created_at_ms;
        content.total = message.total;
        content.sha256 = message.sha256;
        incoming = incoming_imports_.insert(message.req_id, content);
    }
    incoming->data.append(reinterpret_cast<const char*>(message.data.data()),
                                static_cast<qsizetype>(message.data.size()));
    if (static_cast<std::uint32_t>(incoming->data.size()) > incoming->total) {
        incoming_imports_.erase(incoming);
        fennec::protocol::ClipboardTableImportResult result;
        result.req_id = message.req_id;
        result.result = clipboard_table::result::TooLarge;
        enqueue(std::move(result), false);
        return;
    }
    if (!message.fin) return;
    const QByteArray data = incoming->data;
    const auto kind = incoming->kind;
    const auto created = incoming->created_at_ms;
    const auto total = incoming->total;
    const auto hash = incoming->sha256;
    incoming_imports_.erase(incoming);
    const QByteArray digest = ClipboardTableStore::hashContent(data);
    if (data.size() != total || !sameHash(hash, digest)) {
        fennec::protocol::ClipboardTableImportResult result;
        result.req_id = message.req_id;
        result.result = clipboard_table::result::DecodeFailed;
        enqueue(std::move(result), false);
        return;
    }
    controller_.importLegacyEntry(
        kind, created, data,
        [this, req_id = message.req_id](std::uint8_t result, std::uint64_t id) {
            fennec::protocol::ClipboardTableImportResult reply;
            reply.req_id = req_id;
            reply.result = result;
            reply.id = id;
            enqueue(std::move(reply), false);
        });
}

void ClipboardTableSync::handleImportResult(
    const fennec::protocol::ClipboardTableImportResult& message) {
    Q_UNUSED(message);
}

void ClipboardTableSync::notifyChanged() { controller_.notifyTablesChanged(); }

void ClipboardTableSync::queueMissingContent() {
    for (const auto& entry : store_.entries(remoteTable())) {
        if (!entry.content.isEmpty() || queued_content_.contains(entry.id)) continue;
        queued_content_.insert(entry.id);
        ItemRequest request;
        request.table = remoteTable();
        request.id = entry.id;
        request.kind = entry.kind;
        request.sha256 = entry.sha256;
        content_queue_.enqueue(request);
    }
}

void ClipboardTableSync::requestNextContent() {
    if (!attached_ || content_inflight_) return;
    while (!content_queue_.isEmpty()) {
        const ItemRequest request = content_queue_.dequeue();
        const auto* entry = store_.find(request.table, request.id);
        if (entry == nullptr || !entry->content.isEmpty()) {
            queued_content_.remove(request.id);
            continue;
        }
        const std::uint32_t req_id = nextRequestId();
        pending_requests_.insert(req_id, request);
        content_inflight_ = true;
        content_req_ = req_id;
        fennec::protocol::ClipboardTableItemRequest message;
        message.req_id = req_id;
        message.table = tableToWire(request.table);
        message.id = request.id;
        message.kind = kindToWire(request.kind);
        message.sha256 = request.sha256;
        enqueue(std::move(message), false);
        return;
    }
}

}  // namespace fennec::host
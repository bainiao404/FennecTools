#include "doctest/doctest.h"

#include <QByteArray>
#include <QDir>
#include <QTemporaryDir>

#include "fennec/host/clipboard/clipboard_table_store.h"
#include "fennec/protocol/constants.h"

using fennec::host::ClipboardEntryKind;
using fennec::host::ClipboardTableEntry;
using fennec::host::ClipboardTableId;
using fennec::host::ClipboardTableStore;

namespace {

QByteArray bytes(const char* text) { return QByteArray(text); }

}  // namespace

TEST_CASE("clipboard tables: add, dedup and independent tables") {
    ClipboardTableStore store;
    const auto one = store.addLocal(ClipboardTableId::Pc, ClipboardEntryKind::Text,
                                    bytes("hello"), 0, 0, 1000);
    REQUIRE(one.ok);
    const auto two = store.addLocal(ClipboardTableId::Pc, ClipboardEntryKind::Text,
                                    bytes("hello"), 0, 0, 2000);
    REQUIRE(two.ok);
    CHECK(two.deduped);
    CHECK(two.id == one.id);
    CHECK(store.entries(ClipboardTableId::Pc).size() == 1);
    CHECK(store.find(ClipboardTableId::Pc, one.id)->created_at_ms == 2000);
    CHECK(store.revision(ClipboardTableId::Pc) == 2);

    const auto other = store.addLocal(ClipboardTableId::Android, ClipboardEntryKind::Text,
                                      bytes("hello"), 0, 0, 1000);
    REQUIRE(other.ok);
    CHECK(store.entries(ClipboardTableId::Android).size() == 1);
    CHECK(store.revision(ClipboardTableId::Android) == 1);
    CHECK(store.revision(ClipboardTableId::Pc) == 2);
}

TEST_CASE("clipboard tables: pin cap, display order and current") {
    ClipboardTableStore store;
    QVector<std::uint64_t> ids;
    for (int i = 1; i <= 21; ++i) {
        const auto result = store.addLocal(
            ClipboardTableId::Android, ClipboardEntryKind::Text,
            bytes(QStringLiteral("item-%1").arg(i).toUtf8().constData()), 0, 0, i);
        REQUIRE(result.ok);
        ids.push_back(result.id);
    }
    for (int i = 0; i < 20; ++i) {
        CHECK(store.setPinned(ClipboardTableId::Android, ids[i], true));
    }
    QString error;
    CHECK_FALSE(store.setPinned(ClipboardTableId::Android, ids[20], true, &error));
    CHECK(store.pinnedCount(ClipboardTableId::Android) == 20);
    CHECK(store.entries(ClipboardTableId::Android).first().pinned);
    CHECK(store.current(ClipboardTableId::Android)->id == ids[20]);
}

TEST_CASE("clipboard tables: mirror snapshot reuses content and delta applies") {
    ClipboardTableStore store;
    const auto added = store.addLocal(ClipboardTableId::Pc, ClipboardEntryKind::Text,
                                      bytes("mirror"), 0, 0, 1000);
    REQUIRE(added.ok);
    const auto* existing = store.find(ClipboardTableId::Pc, added.id);
    REQUIRE(existing != nullptr);
    ClipboardTableEntry meta = *existing;
    meta.content.clear();
    CHECK(store.replaceMirror(ClipboardTableId::Pc, 5, {meta}, nullptr));
    CHECK(store.revision(ClipboardTableId::Pc) == 5);
    CHECK(store.find(ClipboardTableId::Pc, added.id)->content == bytes("mirror"));

    CHECK(store.applyMirrorDelta(
        ClipboardTableId::Pc, 6, fennec::protocol::clipboard_table::delta_action::Pin,
        added.id, &meta, nullptr, nullptr));
    CHECK(store.find(ClipboardTableId::Pc, added.id)->pinned);
    CHECK(store.applyMirrorDelta(
        ClipboardTableId::Pc, 7, fennec::protocol::clipboard_table::delta_action::Remove,
        added.id, nullptr, nullptr, nullptr));
    CHECK(store.find(ClipboardTableId::Pc, added.id) == nullptr);
}

TEST_CASE("clipboard tables: content hash and persistence") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    QString error;
    {
        ClipboardTableStore store(dir.path());
        const auto added = store.addLocal(ClipboardTableId::Android, ClipboardEntryKind::Text,
                                          bytes("persisted"), 0, 0, 1234);
        REQUIRE(added.ok);
        CHECK(store.setPinned(ClipboardTableId::Android, added.id, true));
    }
    ClipboardTableStore reloaded(dir.path());
    CHECK(reloaded.load(&error));
    CHECK(reloaded.entries(ClipboardTableId::Android).size() == 1);
    REQUIRE(!reloaded.entries(ClipboardTableId::Android).isEmpty());
    const auto* entry = &reloaded.entries(ClipboardTableId::Android).first();
    CHECK(entry->pinned);
    CHECK(entry->created_at_ms == 1234);
    CHECK(entry->content == bytes("persisted"));
    CHECK(reloaded.revision(ClipboardTableId::Android) >= 2);
}

TEST_CASE("clipboard tables: oversized content is rejected") {
    ClipboardTableStore store;
    const QByteArray too_large(ClipboardTableStore::MaxTextBytes + 1, 'x');
    const auto result = store.addLocal(ClipboardTableId::Pc, ClipboardEntryKind::Text,
                                       too_large, 0, 0, 1);
    CHECK_FALSE(result.ok);
    CHECK(store.entries(ClipboardTableId::Pc).isEmpty());
}
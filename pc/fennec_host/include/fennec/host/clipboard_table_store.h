// Persistent dual clipboard tables (protocol v3).
//
// PC owns the PC table (id 0) and mirrors the Android table (id 1). Android owns the
// Android table and mirrors the PC table. The two tables are independent: no merge,
// no shared ids, no cross-table dedup. Each table keeps at most 100 entries / 128 MiB
// and at most 20 pinned entries; the source device is the only writer and the mirror
// follows its snapshot/delta revisions.
#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

#include <array>
#include <cstdint>

namespace fennec::host {

enum class ClipboardTableId : std::uint8_t {
    Pc = 0,
    Android = 1,
};

enum class ClipboardEntryKind : std::uint8_t {
    Text = 1,
    Image = 2,
};

struct ClipboardTableEntry {
    std::uint64_t id = 0;
    ClipboardEntryKind kind = ClipboardEntryKind::Text;
    bool pinned = false;
    std::uint64_t created_at_ms = 0;
    std::uint32_t size_bytes = 0;
    std::uint16_t width = 0;
    std::uint16_t height = 0;
    std::array<std::uint8_t, 32> sha256{};
    QString preview;
    QByteArray content;  // UTF-8 text or PNG bytes; empty when metadata-only
};

struct ClipboardTableAddResult {
    bool ok = false;
    QString error;
    std::uint64_t id = 0;
    bool deduped = false;
    QVector<std::uint64_t> evicted;
};

class ClipboardTableStore {
public:
    static constexpr int MaxEntries = 100;
    static constexpr int MaxPinned = 20;
    static constexpr qint64 MaxTableBytes = 128ll * 1024ll * 1024ll;
    static constexpr int MaxTextBytes = 512 * 1024;
    static constexpr int MaxImageBytes = 4 * 1024 * 1024;
    static constexpr int MaxPreviewBytes = 180;

    explicit ClipboardTableStore(QString root = {});
    ~ClipboardTableStore();

    ClipboardTableStore(const ClipboardTableStore&) = delete;
    ClipboardTableStore& operator=(const ClipboardTableStore&) = delete;

    // Loads both tables. A corrupt table is renamed to table.json.bak and starts empty
    // without affecting the other table. Safe when root is empty (memory only).
    bool load(QString* error);
    [[nodiscard]] bool persistent() const { return !root_.isEmpty(); }
    [[nodiscard]] const QString& root() const { return root_; }

    [[nodiscard]] std::uint64_t revision(ClipboardTableId table) const;
    [[nodiscard]] const QVector<ClipboardTableEntry>& entries(ClipboardTableId table) const;
    [[nodiscard]] const ClipboardTableEntry* find(ClipboardTableId table, std::uint64_t id) const;
    [[nodiscard]] const ClipboardTableEntry* current(ClipboardTableId table) const;
    [[nodiscard]] int pinnedCount(ClipboardTableId table) const;
    [[nodiscard]] qint64 totalBytes(ClipboardTableId table) const;
    [[nodiscard]] bool hasContent(ClipboardTableId table, std::uint64_t id) const;

    // Source-side mutations. addLocal dedups by SHA-256 within the same table; a
    // duplicate keeps its id, refreshes time/content and moves to the newest position.
    ClipboardTableAddResult addLocal(ClipboardTableId table, ClipboardEntryKind kind,
                                     const QByteArray& content, int width, int height,
                                     std::uint64_t created_at_ms);
    bool setPinned(ClipboardTableId table, std::uint64_t id, bool pinned, QString* error = nullptr);
    bool remove(ClipboardTableId table, std::uint64_t id);
    bool clear(ClipboardTableId table);

    // Mirror-side metadata application. replaceMirror reuses cached content by hash.
    bool replaceMirror(ClipboardTableId table, std::uint64_t revision,
                       const QVector<ClipboardTableEntry>& metadata, QString* error);
    // action uses protocol::clipboard_table::delta_action values. Pin/Unpin use meta's
    // flags when provided. Returns false only for malformed input; need_snapshot is set
    // for TRIM/RESET and when the receiver must request a fresh snapshot.
    bool applyMirrorDelta(ClipboardTableId table, std::uint64_t revision, std::uint8_t action,
                          std::uint64_t id, const ClipboardTableEntry* metadata,
                          QString* error, bool* need_snapshot);
    bool storeContent(ClipboardTableId table, std::uint64_t id, const QByteArray& content,
                      QString* error);

    [[nodiscard]] static bool isValidTableId(int value) noexcept {
        return value == static_cast<int>(ClipboardTableId::Pc) ||
               value == static_cast<int>(ClipboardTableId::Android);
    }
    [[nodiscard]] static QByteArray hashContent(const QByteArray& content);
    [[nodiscard]] static QString makeTextPreview(const QByteArray& utf8);
    [[nodiscard]] static QString makeImagePreview(int size_bytes, int width, int height);

private:
    struct TableState {
        std::uint64_t revision = 0;
        std::uint64_t next_id = 1;
        QVector<ClipboardTableEntry> entries;
    };

    [[nodiscard]] TableState& state(ClipboardTableId table);
    [[nodiscard]] const TableState& state(ClipboardTableId table) const;
    [[nodiscard]] QString tableDir(ClipboardTableId table) const;
    [[nodiscard]] QString contentPath(ClipboardTableId table, const ClipboardTableEntry& entry) const;
    void sort(TableState& table);
    QVector<std::uint64_t> trim(ClipboardTableId table_id, TableState& table);
    void deleteContentFiles(ClipboardTableId table, const ClipboardTableEntry& entry);
    void deleteContentFilesById(ClipboardTableId table, std::uint64_t id);
    bool saveMeta(ClipboardTableId table);
    bool writeContentFile(ClipboardTableId table, ClipboardTableEntry& entry);
    bool loadTable(ClipboardTableId table, QString* error);
    static bool validTable(ClipboardTableId table);
    static bool validKind(ClipboardEntryKind kind);
    static int maxBytesFor(ClipboardEntryKind kind);

    QString root_;
    TableState tables_[2];
};

}  // namespace fennec::host
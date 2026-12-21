#include "codec_detail.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fennec::protocol::codec_detail {

    static void write_entry(Writer& w, const ClipboardTableEntry& e, bool with_id) {
        if (e.id == 0) throw EncodeError("CLIPBOARD_TABLE entry id must not be 0");
        if (!clipboard_table::is_valid_kind(e.kind)) {
            throw EncodeError("CLIPBOARD_TABLE entry kind out of range");
        }
        if ((e.flags & ~clipboard_table::EntryFlagPinned) != 0) {
            throw EncodeError("CLIPBOARD_TABLE entry flags reserved");
        }
        const auto max_total = clipboard_table::max_total_for(e.kind);
        if (e.size_bytes > max_total) {
            throw EncodeError("CLIPBOARD_TABLE entry size out of range");
        }
        require_max(e.preview.size(), clipboard_table::MaxPreviewBytes,
                    "CLIPBOARD_TABLE entry preview");
        if (with_id) w.u64(e.id);
        w.u8(e.kind);
        w.u8(e.flags);
        w.u64(e.created_at_ms);
        w.u32(e.size_bytes);
        w.u16(e.width);
        w.u16(e.height);
        w.raw(e.sha256);
        w.u16(static_cast<std::uint16_t>(e.preview.size()));
        w.str(e.preview);
    }

Bytes encode_clipboard_set(const ClipboardSet& m) { return encode_fragment(m.fin, m.data); }

Bytes encode_clipboard_image(const ClipboardImage& m) {
    if (m.total < 1 || m.total > clipboard_image::MaxTotalBytes) {
        throw EncodeError("CLIPBOARD_IMAGE total out of range");
    }
    require_max(m.data.size(), clipboard_image::MaxChunkDataBytes, "CLIPBOARD_IMAGE chunk");
    Writer w;
    w.u32(m.id);
    w.u32(m.total);
    w.u8(m.fin ? 0x01 : 0x00);
    w.raw(m.data);
    return std::move(w).take();
}

Bytes encode_clipboard_image_ack(const ClipboardImageAck& m) {
    if (!clipboard_image::result::is_valid(m.result)) {
        throw EncodeError("CLIPBOARD_IMAGE_ACK result out of range");
    }
    Writer w;
    w.u32(m.id);
    w.u8(m.result);
    return std::move(w).take();
}

Bytes encode_clipboard_paste(const ClipboardPaste& m) {
    if (m.id == 0) throw EncodeError("CLIPBOARD_PASTE id must not be 0");
    if (!clipboard_paste::is_valid_kind(m.kind)) {
        throw EncodeError("CLIPBOARD_PASTE kind out of range");
    }
    const auto max_total = clipboard_paste::max_total_for(m.kind);
    if (m.total < 1 || m.total > max_total) {
        throw EncodeError("CLIPBOARD_PASTE total out of range");
    }
    require_max(m.data.size(), clipboard_paste::MaxChunkDataBytes, "CLIPBOARD_PASTE chunk");
    Writer w;
    w.u32(m.id);
    w.u8(m.kind);
    w.u32(m.total);
    w.u8(m.fin ? 0x01 : 0x00);
    w.raw(m.data);
    return std::move(w).take();
}

Bytes encode_clipboard_paste_ack(const ClipboardPasteAck& m) {
    if (!clipboard_paste::result::is_valid(m.result)) {
        throw EncodeError("CLIPBOARD_PASTE_ACK result out of range");
    }
    Writer w;
    w.u32(m.id);
    w.u8(m.result);
    return std::move(w).take();
}

Bytes encode_clipboard_table_snapshot(const ClipboardTableSnapshot& m) {
    if (!clipboard_table::is_valid_table(m.table)) {
        throw EncodeError("CLIPBOARD_TABLE_SNAPSHOT table out of range");
    }
    if (m.total > clipboard_table::MaxEntries) {
        throw EncodeError("CLIPBOARD_TABLE_SNAPSHOT total exceeds 100");
    }
    if (m.entries.size() > clipboard_table::MaxEntriesPerSnapshot) {
        throw EncodeError("CLIPBOARD_TABLE_SNAPSHOT page exceeds 16");
    }
    if (m.flags != 0) throw EncodeError("CLIPBOARD_TABLE_SNAPSHOT flags reserved");
    if (m.total == 0) {
        if (m.start != 0 || !m.entries.empty()) {
            throw EncodeError("CLIPBOARD_TABLE_SNAPSHOT empty table must have no entries");
        }
    } else {
        if (m.start >= m.total) throw EncodeError("CLIPBOARD_TABLE_SNAPSHOT start exceeds total");
        if (m.entries.empty()) throw EncodeError("CLIPBOARD_TABLE_SNAPSHOT page must not be empty");
        if (static_cast<std::size_t>(m.start) + m.entries.size() > m.total) {
            throw EncodeError("CLIPBOARD_TABLE_SNAPSHOT page exceeds total");
        }
    }
    Writer w;
    w.u8(m.table);
    w.u64(m.revision);
    w.u16(m.start);
    w.u16(m.total);
    w.u8(m.flags);
    for (const auto& entry : m.entries) write_entry(w, entry, true);
    return std::move(w).take();
}

Bytes encode_clipboard_table_delta(const ClipboardTableDelta& m) {
    if (!clipboard_table::is_valid_table(m.table)) {
        throw EncodeError("CLIPBOARD_TABLE_DELTA table out of range");
    }
    if (!clipboard_table::delta_action::is_valid(m.action)) {
        throw EncodeError("CLIPBOARD_TABLE_DELTA action out of range");
    }
    const bool has_metadata = clipboard_table::delta_action::has_metadata(m.action);
    if (has_metadata) {
        if (m.id == 0 || m.entry.id != m.id) {
            throw EncodeError("CLIPBOARD_TABLE_DELTA metadata id mismatch");
        }
    } else if (m.action == clipboard_table::delta_action::Remove) {
        if (m.id == 0) throw EncodeError("CLIPBOARD_TABLE_DELTA remove id must not be 0");
    } else if (m.id != 0) {
        throw EncodeError("CLIPBOARD_TABLE_DELTA clear/trim/reset id must be 0");
    }
    Writer w;
    w.u8(m.table);
    w.u64(m.revision);
    w.u8(m.action);
    w.u64(m.id);
    if (has_metadata) write_entry(w, m.entry, false);
    return std::move(w).take();
}

Bytes encode_clipboard_table_item_request(const ClipboardTableItemRequest& m) {
    if (m.req_id == 0) throw EncodeError("CLIPBOARD_TABLE_ITEM_REQ reqId must not be 0");
    if (!clipboard_table::is_valid_table(m.table)) {
        throw EncodeError("CLIPBOARD_TABLE_ITEM_REQ table out of range");
    }
    if (m.id == 0) throw EncodeError("CLIPBOARD_TABLE_ITEM_REQ id must not be 0");
    if (!clipboard_table::is_valid_kind(m.kind)) {
        throw EncodeError("CLIPBOARD_TABLE_ITEM_REQ kind out of range");
    }
    if (m.flags != 0) throw EncodeError("CLIPBOARD_TABLE_ITEM_REQ flags reserved");
    Writer w;
    w.u32(m.req_id);
    w.u8(m.table);
    w.u64(m.id);
    w.u8(m.kind);
    w.raw(m.sha256);
    w.u8(m.flags);
    return std::move(w).take();
}

Bytes encode_clipboard_table_item(const ClipboardTableItem& m) {
    if (m.req_id == 0) throw EncodeError("CLIPBOARD_TABLE_ITEM reqId must not be 0");
    if (!clipboard_table::is_valid_table(m.table)) {
        throw EncodeError("CLIPBOARD_TABLE_ITEM table out of range");
    }
    if (m.id == 0) throw EncodeError("CLIPBOARD_TABLE_ITEM id must not be 0");
    if (!clipboard_table::is_valid_kind(m.kind)) {
        throw EncodeError("CLIPBOARD_TABLE_ITEM kind out of range");
    }
    require_max(m.data.size(), clipboard_table::ItemChunkDataBytes,
                "CLIPBOARD_TABLE_ITEM chunk");
    std::uint8_t flags = 0;
    if (m.fin) flags |= clipboard_table::ItemFlagFin;
    if (m.error) flags |= clipboard_table::ItemFlagError;
    if (m.error) {
        if (!m.fin || m.total != 0 || !m.data.empty()) {
            throw EncodeError("CLIPBOARD_TABLE_ITEM ERROR must be FIN with no data");
        }
        if (std::any_of(m.sha256.begin(), m.sha256.end(),
                        [](std::uint8_t b) { return b != 0; })) {
            throw EncodeError("CLIPBOARD_TABLE_ITEM ERROR must have zero hash");
        }
    } else {
        const auto max_total = clipboard_table::max_total_for(m.kind);
        if (m.total == 0 || m.total > max_total) {
            throw EncodeError("CLIPBOARD_TABLE_ITEM total out of range");
        }
        if (m.data.empty()) throw EncodeError("CLIPBOARD_TABLE_ITEM data must not be empty");
    }
    Writer w;
    w.u32(m.req_id);
    w.u8(m.table);
    w.u64(m.id);
    w.u8(m.kind);
    w.u32(m.total);
    w.raw(m.sha256);
    w.u8(flags);
    w.raw(m.data);
    return std::move(w).take();
}

Bytes encode_clipboard_table_item_ack(const ClipboardTableItemAck& m) {
    if (m.req_id == 0) throw EncodeError("CLIPBOARD_TABLE_ITEM_ACK reqId must not be 0");
    if (!clipboard_table::is_valid_table(m.table)) {
        throw EncodeError("CLIPBOARD_TABLE_ITEM_ACK table out of range");
    }
    if (m.id == 0) throw EncodeError("CLIPBOARD_TABLE_ITEM_ACK id must not be 0");
    require_range(m.result, clipboard_table::result::Ok,
                  clipboard_table::result::Disabled, "CLIPBOARD_TABLE_ITEM_ACK result");
    Writer w;
    w.u32(m.req_id);
    w.u8(m.table);
    w.u64(m.id);
    w.u8(m.result);
    return std::move(w).take();
}

Bytes encode_clipboard_table_op(const ClipboardTableOp& m) {
    if (m.req_id == 0) throw EncodeError("CLIPBOARD_TABLE_OP reqId must not be 0");
    if (!clipboard_table::is_valid_table(m.table)) {
        throw EncodeError("CLIPBOARD_TABLE_OP table out of range");
    }
    if (!clipboard_table::op_action::is_valid(m.action)) {
        throw EncodeError("CLIPBOARD_TABLE_OP action out of range");
    }
    const bool needs_id = m.action == clipboard_table::op_action::Pin ||
                          m.action == clipboard_table::op_action::Unpin ||
                          m.action == clipboard_table::op_action::Remove;
    if (needs_id && m.id == 0) throw EncodeError("CLIPBOARD_TABLE_OP id must not be 0");
    if (!needs_id && m.id != 0) throw EncodeError("CLIPBOARD_TABLE_OP id must be 0");
    Writer w;
    w.u32(m.req_id);
    w.u8(m.table);
    w.u8(m.action);
    w.u64(m.id);
    return std::move(w).take();
}

Bytes encode_clipboard_table_result(const ClipboardTableResult& m) {
    if (m.req_id == 0) throw EncodeError("CLIPBOARD_TABLE_RESULT reqId must not be 0");
    if (!clipboard_table::is_valid_table(m.table)) {
        throw EncodeError("CLIPBOARD_TABLE_RESULT table out of range");
    }
    if (!clipboard_table::op_action::is_valid(m.action)) {
        throw EncodeError("CLIPBOARD_TABLE_RESULT action out of range");
    }
    require_range(m.result, clipboard_table::result::Ok,
                  clipboard_table::result::Disabled, "CLIPBOARD_TABLE_RESULT result");
    Writer w;
    w.u32(m.req_id);
    w.u8(m.table);
    w.u8(m.action);
    w.u8(m.result);
    w.u64(m.revision);
    return std::move(w).take();
}

Bytes encode_clipboard_paste_by_entry(const ClipboardPasteByEntry& m) {
    if (m.req_id == 0) throw EncodeError("CLIPBOARD_PASTE_BY_ENTRY reqId must not be 0");
    if (!clipboard_table::is_valid_table(m.table)) {
        throw EncodeError("CLIPBOARD_PASTE_BY_ENTRY table out of range");
    }
    if (m.id == 0) throw EncodeError("CLIPBOARD_PASTE_BY_ENTRY id must not be 0");
    if ((m.flags & ~clipboard_table::PasteFlagCopyOnly) != 0) {
        throw EncodeError("CLIPBOARD_PASTE_BY_ENTRY flags reserved");
    }
    Writer w;
    w.u32(m.req_id);
    w.u8(m.table);
    w.u64(m.id);
    w.u8(m.flags);
    return std::move(w).take();
}

Bytes encode_clipboard_paste_result(const ClipboardPasteResult& m) {
    if (m.req_id == 0) throw EncodeError("CLIPBOARD_PASTE_RESULT reqId must not be 0");
    if (!clipboard_table::is_valid_table(m.table)) {
        throw EncodeError("CLIPBOARD_PASTE_RESULT table out of range");
    }
    require_range(m.result, clipboard_table::result::Ok,
                  clipboard_table::result::Disabled, "CLIPBOARD_PASTE_RESULT result");
    Writer w;
    w.u32(m.req_id);
    w.u8(m.table);
    w.u64(m.id);
    w.u8(m.result);
    return std::move(w).take();
}

Bytes encode_clipboard_apply_entry(const ClipboardApplyEntry& m) {
    if (m.req_id == 0) throw EncodeError("CLIPBOARD_APPLY_ENTRY reqId must not be 0");
    if (!clipboard_table::is_valid_table(m.table)) {
        throw EncodeError("CLIPBOARD_APPLY_ENTRY table out of range");
    }
    if (m.id == 0) throw EncodeError("CLIPBOARD_APPLY_ENTRY id must not be 0");
    if (m.flags != 0) throw EncodeError("CLIPBOARD_APPLY_ENTRY flags reserved");
    Writer w;
    w.u32(m.req_id);
    w.u8(m.table);
    w.u64(m.id);
    w.u8(m.flags);
    return std::move(w).take();
}

Bytes encode_clipboard_apply_result(const ClipboardApplyResult& m) {
    if (m.req_id == 0) throw EncodeError("CLIPBOARD_APPLY_RESULT reqId must not be 0");
    if (!clipboard_table::is_valid_table(m.table)) {
        throw EncodeError("CLIPBOARD_APPLY_RESULT table out of range");
    }
    require_range(m.result, clipboard_table::result::Ok,
                  clipboard_table::result::Disabled, "CLIPBOARD_APPLY_RESULT result");
    Writer w;
    w.u32(m.req_id);
    w.u8(m.table);
    w.u64(m.id);
    w.u8(m.result);
    return std::move(w).take();
}

Bytes encode_clipboard_apply_content(const ClipboardApplyContent& m) {
    if (m.req_id == 0) throw EncodeError("CLIPBOARD_APPLY_CONTENT reqId must not be 0");
    if (!clipboard_table::is_valid_kind(m.kind)) {
        throw EncodeError("CLIPBOARD_APPLY_CONTENT kind out of range");
    }
    const auto max_total = clipboard_table::max_total_for(m.kind);
    if (m.total == 0 || m.total > max_total) {
        throw EncodeError("CLIPBOARD_APPLY_CONTENT total out of range");
    }
    require_max(m.data.size(), clipboard_table::ApplyChunkDataBytes,
                "CLIPBOARD_APPLY_CONTENT chunk");
    Writer w;
    w.u32(m.req_id);
    w.u8(m.kind);
    w.u32(m.total);
    w.u8(m.fin ? clipboard_table::ItemFlagFin : 0x00);
    w.raw(m.data);
    return std::move(w).take();
}

Bytes encode_clipboard_content_result(const ClipboardContentResult& m) {
    if (m.req_id == 0) throw EncodeError("CLIPBOARD_CONTENT_RESULT reqId must not be 0");
    require_range(m.result, clipboard_table::result::Ok,
                  clipboard_table::result::Disabled, "CLIPBOARD_CONTENT_RESULT result");
    Writer w;
    w.u32(m.req_id);
    w.u8(m.result);
    return std::move(w).take();
}

Bytes encode_clipboard_table_import(const ClipboardTableImport& m) {
    if (m.req_id == 0) throw EncodeError("CLIPBOARD_TABLE_IMPORT reqId must not be 0");
    if (!clipboard_table::is_valid_kind(m.kind)) {
        throw EncodeError("CLIPBOARD_TABLE_IMPORT kind out of range");
    }
    const auto max_total = clipboard_table::max_total_for(m.kind);
    if (m.total == 0 || m.total > max_total) {
        throw EncodeError("CLIPBOARD_TABLE_IMPORT total out of range");
    }
    require_max(m.data.size(), clipboard_table::ImportChunkDataBytes,
                "CLIPBOARD_TABLE_IMPORT chunk");
    Writer w;
    w.u32(m.req_id);
    w.u8(m.kind);
    w.u64(m.created_at_ms);
    w.u32(m.total);
    w.raw(m.sha256);
    w.u8(m.fin ? clipboard_table::ImportFlagFin : 0x00);
    w.raw(m.data);
    return std::move(w).take();
}

Bytes encode_clipboard_table_import_result(const ClipboardTableImportResult& m) {
    if (m.req_id == 0) throw EncodeError("CLIPBOARD_TABLE_IMPORT_RESULT reqId must not be 0");
    require_range(m.result, clipboard_table::result::Ok,
                  clipboard_table::result::Disabled,
                  "CLIPBOARD_TABLE_IMPORT_RESULT result");
    Writer w;
    w.u32(m.req_id);
    w.u8(m.result);
    w.u64(m.id);
    return std::move(w).take();
}

ClipboardTableSnapshot decode_clipboard_table_snapshot(Reader& r) {
    if (r.remaining() < clipboard_table::SnapshotHeaderBytes) {
        throw DecodeError("CLIPBOARD_TABLE_SNAPSHOT header truncated");
    }
    ClipboardTableSnapshot m;
    m.table = r.u8();
    require_table(m.table, "CLIPBOARD_TABLE_SNAPSHOT");
    m.revision = r.u64();
    m.start = r.u16();
    m.total = r.u16();
    m.flags = r.u8();
    if (m.flags != 0) throw DecodeError("CLIPBOARD_TABLE_SNAPSHOT flags reserved");
    if (m.total > clipboard_table::MaxEntries) {
        throw DecodeError("CLIPBOARD_TABLE_SNAPSHOT total exceeds 100");
    }
    if (m.total == 0) {
        if (m.start != 0 || r.remaining() != 0) {
            throw DecodeError("CLIPBOARD_TABLE_SNAPSHOT empty table malformed");
        }
        return m;
    }
    if (m.start >= m.total) throw DecodeError("CLIPBOARD_TABLE_SNAPSHOT start exceeds total");
    while (r.remaining() > 0) {
        if (m.entries.size() == clipboard_table::MaxEntriesPerSnapshot) {
            throw DecodeError("CLIPBOARD_TABLE_SNAPSHOT page exceeds 16");
        }
        auto e = decode_entry_metadata(r, "CLIPBOARD_TABLE_SNAPSHOT", true);
        for (const auto& existing : m.entries) {
            if (existing.id == e.id) {
                throw DecodeError("CLIPBOARD_TABLE_SNAPSHOT duplicate id");
            }
        }
        m.entries.push_back(std::move(e));
    }
    if (m.entries.empty()) throw DecodeError("CLIPBOARD_TABLE_SNAPSHOT page empty");
    if (static_cast<std::size_t>(m.start) + m.entries.size() > m.total) {
        throw DecodeError("CLIPBOARD_TABLE_SNAPSHOT page exceeds total");
    }
    return m;
}

ClipboardTableDelta decode_clipboard_table_delta(Reader& r) {
    if (r.remaining() < clipboard_table::DeltaHeaderBytes) {
        throw DecodeError("CLIPBOARD_TABLE_DELTA header truncated");
    }
    ClipboardTableDelta m;
    m.table = r.u8();
    require_table(m.table, "CLIPBOARD_TABLE_DELTA");
    m.revision = r.u64();
    m.action = r.u8();
    if (!clipboard_table::delta_action::is_valid(m.action)) {
        throw DecodeError("CLIPBOARD_TABLE_DELTA action out of range");
    }
    m.id = r.u64();
    const bool has_metadata = clipboard_table::delta_action::has_metadata(m.action);
    if (has_metadata) {
        if (m.id == 0) throw DecodeError("CLIPBOARD_TABLE_DELTA metadata id must not be 0");
        m.entry = decode_entry_metadata(r, "CLIPBOARD_TABLE_DELTA", false);
        m.entry.id = m.id;
        r.end("CLIPBOARD_TABLE_DELTA");
        return m;
    }
    if (m.action == clipboard_table::delta_action::Remove) {
        if (m.id == 0) throw DecodeError("CLIPBOARD_TABLE_DELTA remove id must not be 0");
    } else if (m.id != 0) {
        throw DecodeError("CLIPBOARD_TABLE_DELTA clear/trim/reset id must be 0");
    }
    if (r.remaining() != 0) throw DecodeError("CLIPBOARD_TABLE_DELTA trailing bytes");
    return m;
}

ClipboardTableItemRequest decode_clipboard_table_item_req(Reader& r) {
    r.expect_size(47, "CLIPBOARD_TABLE_ITEM_REQ");
    ClipboardTableItemRequest m;
    m.req_id = r.u32();
    if (m.req_id == 0) throw DecodeError("CLIPBOARD_TABLE_ITEM_REQ reqId must not be 0");
    m.table = r.u8();
    require_table(m.table, "CLIPBOARD_TABLE_ITEM_REQ");
    m.id = r.u64();
    if (m.id == 0) throw DecodeError("CLIPBOARD_TABLE_ITEM_REQ id must not be 0");
    m.kind = r.u8();
    require_kind(m.kind, "CLIPBOARD_TABLE_ITEM_REQ");
    const auto hash = r.take(32);
    std::copy(hash.begin(), hash.end(), m.sha256.begin());
    m.flags = r.u8();
    if (m.flags != 0) throw DecodeError("CLIPBOARD_TABLE_ITEM_REQ flags reserved");
    return m;
}

ClipboardTableItem decode_clipboard_table_item(Reader& r) {
    if (r.remaining() < clipboard_table::ItemHeaderBytes) {
        throw DecodeError("CLIPBOARD_TABLE_ITEM header truncated");
    }
    ClipboardTableItem m;
    m.req_id = r.u32();
    if (m.req_id == 0) throw DecodeError("CLIPBOARD_TABLE_ITEM reqId must not be 0");
    m.table = r.u8();
    require_table(m.table, "CLIPBOARD_TABLE_ITEM");
    m.id = r.u64();
    if (m.id == 0) throw DecodeError("CLIPBOARD_TABLE_ITEM id must not be 0");
    m.kind = r.u8();
    require_kind(m.kind, "CLIPBOARD_TABLE_ITEM");
    m.total = r.u32();
    const auto hash = r.take(32);
    std::copy(hash.begin(), hash.end(), m.sha256.begin());
    const auto flags = r.u8();
    if ((flags & ~(clipboard_table::ItemFlagFin | clipboard_table::ItemFlagError)) != 0) {
        throw DecodeError("CLIPBOARD_TABLE_ITEM flags reserved");
    }
    m.fin = (flags & clipboard_table::ItemFlagFin) != 0;
    m.error = (flags & clipboard_table::ItemFlagError) != 0;
    if (m.error) {
        if (!m.fin || m.total != 0 || r.remaining() != 0) {
            throw DecodeError("CLIPBOARD_TABLE_ITEM ERROR malformed");
        }
        if (std::any_of(m.sha256.begin(), m.sha256.end(),
                        [](std::uint8_t b) { return b != 0; })) {
            throw DecodeError("CLIPBOARD_TABLE_ITEM ERROR hash must be zero");
        }
        return m;
    }
    if (m.total == 0 || m.total > clipboard_table::max_total_for(m.kind)) {
        throw DecodeError("CLIPBOARD_TABLE_ITEM total out of range");
    }
    if (r.remaining() == 0) throw DecodeError("CLIPBOARD_TABLE_ITEM data empty");
    if (r.remaining() > clipboard_table::ItemChunkDataBytes) {
        throw DecodeError("CLIPBOARD_TABLE_ITEM chunk exceeds 4045");
    }
    if (r.remaining() > m.total) {
        throw DecodeError("CLIPBOARD_TABLE_ITEM chunk exceeds total");
    }
    m.data = decode_rest(r);
    return m;
}

ClipboardTableItemAck decode_clipboard_table_item_ack(Reader& r) {
    r.expect_size(14, "CLIPBOARD_TABLE_ITEM_ACK");
    ClipboardTableItemAck m;
    m.req_id = r.u32();
    if (m.req_id == 0) throw DecodeError("CLIPBOARD_TABLE_ITEM_ACK reqId must not be 0");
    m.table = r.u8();
    require_table(m.table, "CLIPBOARD_TABLE_ITEM_ACK");
    m.id = r.u64();
    if (m.id == 0) throw DecodeError("CLIPBOARD_TABLE_ITEM_ACK id must not be 0");
    m.result = r.u8();
    require_result(m.result, "CLIPBOARD_TABLE_ITEM_ACK");
    return m;
}

ClipboardTableOp decode_clipboard_table_op(Reader& r) {
    r.expect_size(14, "CLIPBOARD_TABLE_OP");
    ClipboardTableOp m;
    m.req_id = r.u32();
    if (m.req_id == 0) throw DecodeError("CLIPBOARD_TABLE_OP reqId must not be 0");
    m.table = r.u8();
    require_table(m.table, "CLIPBOARD_TABLE_OP");
    m.action = r.u8();
    if (!clipboard_table::op_action::is_valid(m.action)) {
        throw DecodeError("CLIPBOARD_TABLE_OP action out of range");
    }
    m.id = r.u64();
    const bool needs_id = m.action == clipboard_table::op_action::Pin ||
                          m.action == clipboard_table::op_action::Unpin ||
                          m.action == clipboard_table::op_action::Remove;
    if (needs_id && m.id == 0) throw DecodeError("CLIPBOARD_TABLE_OP id must not be 0");
    if (!needs_id && m.id != 0) throw DecodeError("CLIPBOARD_TABLE_OP id must be 0");
    return m;
}

ClipboardTableResult decode_clipboard_table_result(Reader& r) {
    r.expect_size(15, "CLIPBOARD_TABLE_RESULT");
    ClipboardTableResult m;
    m.req_id = r.u32();
    if (m.req_id == 0) throw DecodeError("CLIPBOARD_TABLE_RESULT reqId must not be 0");
    m.table = r.u8();
    require_table(m.table, "CLIPBOARD_TABLE_RESULT");
    m.action = r.u8();
    if (!clipboard_table::op_action::is_valid(m.action)) {
        throw DecodeError("CLIPBOARD_TABLE_RESULT action out of range");
    }
    m.result = r.u8();
    require_result(m.result, "CLIPBOARD_TABLE_RESULT");
    m.revision = r.u64();
    return m;
}

ClipboardPasteByEntry decode_clipboard_paste_by_entry(Reader& r) {
    r.expect_size(14, "CLIPBOARD_PASTE_BY_ENTRY");
    ClipboardPasteByEntry m;
    m.req_id = r.u32();
    if (m.req_id == 0) throw DecodeError("CLIPBOARD_PASTE_BY_ENTRY reqId must not be 0");
    m.table = r.u8();
    require_table(m.table, "CLIPBOARD_PASTE_BY_ENTRY");
    m.id = r.u64();
    if (m.id == 0) throw DecodeError("CLIPBOARD_PASTE_BY_ENTRY id must not be 0");
    m.flags = r.u8();
    if ((m.flags & ~clipboard_table::PasteFlagCopyOnly) != 0) {
        throw DecodeError("CLIPBOARD_PASTE_BY_ENTRY flags reserved");
    }
    return m;
}

ClipboardPasteResult decode_clipboard_paste_result(Reader& r) {
    r.expect_size(14, "CLIPBOARD_PASTE_RESULT");
    ClipboardPasteResult m;
    m.req_id = r.u32();
    if (m.req_id == 0) throw DecodeError("CLIPBOARD_PASTE_RESULT reqId must not be 0");
    m.table = r.u8();
    require_table(m.table, "CLIPBOARD_PASTE_RESULT");
    m.id = r.u64();
    m.result = r.u8();
    require_result(m.result, "CLIPBOARD_PASTE_RESULT");
    return m;
}

ClipboardApplyEntry decode_clipboard_apply_entry(Reader& r) {
    r.expect_size(14, "CLIPBOARD_APPLY_ENTRY");
    ClipboardApplyEntry m;
    m.req_id = r.u32();
    if (m.req_id == 0) throw DecodeError("CLIPBOARD_APPLY_ENTRY reqId must not be 0");
    m.table = r.u8();
    require_table(m.table, "CLIPBOARD_APPLY_ENTRY");
    m.id = r.u64();
    if (m.id == 0) throw DecodeError("CLIPBOARD_APPLY_ENTRY id must not be 0");
    m.flags = r.u8();
    if (m.flags != 0) throw DecodeError("CLIPBOARD_APPLY_ENTRY flags reserved");
    return m;
}

ClipboardApplyResult decode_clipboard_apply_result(Reader& r) {
    r.expect_size(14, "CLIPBOARD_APPLY_RESULT");
    ClipboardApplyResult m;
    m.req_id = r.u32();
    if (m.req_id == 0) throw DecodeError("CLIPBOARD_APPLY_RESULT reqId must not be 0");
    m.table = r.u8();
    require_table(m.table, "CLIPBOARD_APPLY_RESULT");
    m.id = r.u64();
    m.result = r.u8();
    require_result(m.result, "CLIPBOARD_APPLY_RESULT");
    return m;
}

ClipboardApplyContent decode_clipboard_apply_content(Reader& r) {
    if (r.remaining() < clipboard_table::ApplyHeaderBytes) {
        throw DecodeError("CLIPBOARD_APPLY_CONTENT header truncated");
    }
    ClipboardApplyContent m;
    m.req_id = r.u32();
    if (m.req_id == 0) throw DecodeError("CLIPBOARD_APPLY_CONTENT reqId must not be 0");
    m.kind = r.u8();
    require_kind(m.kind, "CLIPBOARD_APPLY_CONTENT");
    m.total = r.u32();
    if (m.total == 0 || m.total > clipboard_table::max_total_for(m.kind)) {
        throw DecodeError("CLIPBOARD_APPLY_CONTENT total out of range");
    }
    const auto flags = r.u8();
    if ((flags & ~clipboard_table::ItemFlagFin) != 0) {
        throw DecodeError("CLIPBOARD_APPLY_CONTENT flags reserved");
    }
    m.fin = (flags & clipboard_table::ItemFlagFin) != 0;
    if (r.remaining() > clipboard_table::ApplyChunkDataBytes) {
        throw DecodeError("CLIPBOARD_APPLY_CONTENT chunk exceeds 4086");
    }
    m.data = decode_rest(r);
    return m;
}

ClipboardContentResult decode_clipboard_content_result(Reader& r) {
    r.expect_size(5, "CLIPBOARD_CONTENT_RESULT");
    ClipboardContentResult m;
    m.req_id = r.u32();
    if (m.req_id == 0) throw DecodeError("CLIPBOARD_CONTENT_RESULT reqId must not be 0");
    m.result = r.u8();
    require_result(m.result, "CLIPBOARD_CONTENT_RESULT");
    return m;
}

ClipboardTableImport decode_clipboard_table_import(Reader& r) {
    if (r.remaining() < clipboard_table::ImportHeaderBytes) {
        throw DecodeError("CLIPBOARD_TABLE_IMPORT header truncated");
    }
    ClipboardTableImport m;
    m.req_id = r.u32();
    if (m.req_id == 0) throw DecodeError("CLIPBOARD_TABLE_IMPORT reqId must not be 0");
    m.kind = r.u8();
    require_kind(m.kind, "CLIPBOARD_TABLE_IMPORT");
    m.created_at_ms = r.u64();
    m.total = r.u32();
    if (m.total == 0 || m.total > clipboard_table::max_total_for(m.kind)) {
        throw DecodeError("CLIPBOARD_TABLE_IMPORT total out of range");
    }
    const auto hash = r.take(32);
    std::copy(hash.begin(), hash.end(), m.sha256.begin());
    const auto flags = r.u8();
    if ((flags & ~clipboard_table::ImportFlagFin) != 0) {
        throw DecodeError("CLIPBOARD_TABLE_IMPORT flags reserved");
    }
    m.fin = (flags & clipboard_table::ImportFlagFin) != 0;
    if (r.remaining() > clipboard_table::ImportChunkDataBytes) {
        throw DecodeError("CLIPBOARD_TABLE_IMPORT chunk exceeds 4046");
    }
    m.data = decode_rest(r);
    return m;
}

ClipboardTableImportResult decode_clipboard_table_import_result(Reader& r) {
    r.expect_size(13, "CLIPBOARD_TABLE_IMPORT_RESULT");
    ClipboardTableImportResult m;
    m.req_id = r.u32();
    if (m.req_id == 0) throw DecodeError("CLIPBOARD_TABLE_IMPORT_RESULT reqId must not be 0");
    m.result = r.u8();
    require_result(m.result, "CLIPBOARD_TABLE_IMPORT_RESULT");
    m.id = r.u64();
    return m;
}

ClipboardImage decode_clipboard_image(Reader& r) {
    if (r.remaining() < 9) throw DecodeError("CLIPBOARD_IMAGE too short");
    ClipboardImage m;
    m.id = r.u32();
    m.total = r.u32();
    if (m.total < 1 || m.total > clipboard_image::MaxTotalBytes) {
        throw DecodeError("CLIPBOARD_IMAGE total out of range");
    }
    m.fin = (r.u8() & 0x01) != 0;
    m.data = decode_rest(r);
    if (m.data.size() > clipboard_image::MaxChunkDataBytes) {
        throw DecodeError("CLIPBOARD_IMAGE chunk too large");
    }
    return m;
}

ClipboardImageAck decode_clipboard_image_ack(Reader& r) {
    r.expect_size(5, "CLIPBOARD_IMAGE_ACK");
    ClipboardImageAck m{r.u32(), 0};
    m.result = r.u8();
    if (!clipboard_image::result::is_valid(m.result)) {
        throw DecodeError("CLIPBOARD_IMAGE_ACK result out of range");
    }
    return m;
}

ClipboardPaste decode_clipboard_paste(Reader& r) {
    if (r.remaining() < 11) throw DecodeError("CLIPBOARD_PASTE too short");
    ClipboardPaste m;
    m.id = r.u32();
    if (m.id == 0) throw DecodeError("CLIPBOARD_PASTE id must not be 0");
    m.kind = r.u8();
    if (!clipboard_paste::is_valid_kind(m.kind)) throw DecodeError("CLIPBOARD_PASTE kind out of range");
    m.total = r.u32();
    const auto max_total = clipboard_paste::max_total_for(m.kind);
    if (m.total < 1 || m.total > max_total) throw DecodeError("CLIPBOARD_PASTE total out of range");
    m.fin = (r.u8() & 0x01) != 0;
    m.data = decode_rest(r);
    if (m.data.size() > clipboard_paste::MaxChunkDataBytes) {
        throw DecodeError("CLIPBOARD_PASTE chunk too large");
    }
    return m;
}

ClipboardPasteAck decode_clipboard_paste_ack(Reader& r) {
    r.expect_size(5, "CLIPBOARD_PASTE_ACK");
    ClipboardPasteAck m{r.u32(), 0};
    m.result = r.u8();
    if (!clipboard_paste::result::is_valid(m.result)) {
        throw DecodeError("CLIPBOARD_PASTE_ACK result out of range");
    }
    return m;
}


}  // namespace fennec::protocol::codec_detail

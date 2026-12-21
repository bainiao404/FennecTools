#include "codec_detail.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fennec::protocol::codec_detail {

Bytes encode_folder_sync(const FolderSync& m) {
    require_max(m.roots.size(), folder::MaxRoots, "FOLDER_SYNC root count");
    Writer w;
    w.u8(static_cast<std::uint8_t>(m.roots.size()));
    for (const auto& root : m.roots) {
        require_max(root.name.size(), folder::RootNameMaxBytes, "FOLDER_SYNC name");
        require_max(root.path.size(), folder::RootPathMaxBytes, "FOLDER_SYNC path");
        w.hex16(root.id, "FOLDER_SYNC rootId");
        std::uint8_t flags = 0;
        if (root.available) flags |= folder::RootFlagAvailable;
        if (root.writable) flags |= folder::RootFlagWritable;
        if (root.sync_ready) flags |= folder::RootFlagSyncReady;
        w.u8(flags);
        w.u8(static_cast<std::uint8_t>(root.name.size()));
        w.str(root.name);
        w.u16(static_cast<std::uint16_t>(root.path.size()));
        w.str(root.path);
        w.u16(root.item_count);
    }
    return std::move(w).take();
}

Bytes encode_folder_list_request(const FolderListRequest& m) {
    require_max(m.relative_path.size(), folder::MaxRelPathBytes, "FOLDER_LIST_REQ path");
    Writer w;
    w.u16(m.req_id);
    w.hex16(m.root_id, "FOLDER_LIST_REQ rootId");
    w.u16(m.start_index);
    w.u16(static_cast<std::uint16_t>(m.relative_path.size()));
    w.str(m.relative_path);
    return std::move(w).take();
}

Bytes encode_folder_list(const FolderList& m) {
    require_max(m.entries.size(), folder::MaxEntriesPerFrame, "FOLDER_LIST entry count");
    if (!folder::list_result::is_valid(m.result)) throw EncodeError("FOLDER_LIST result invalid");
    if ((m.flags & ~folder::ListFlagTruncated) != 0) {
        throw EncodeError("FOLDER_LIST flags reserved bits set");
    }
    if (m.total > folder::MaxEntries) throw EncodeError("FOLDER_LIST total exceeds 5000");
    Writer w;
    w.u16(m.req_id);
    w.hex16(m.root_id, "FOLDER_LIST rootId");
    w.u16(m.start_index);
    w.u16(m.total);
    w.u16(static_cast<std::uint16_t>(m.entries.size()));
    w.u8(m.result);
    w.u8(m.flags);
    for (const auto& entry : m.entries) {
        require_range(static_cast<int>(entry.name.size()), 1,
                      static_cast<int>(folder::EntryNameMaxBytes), "FOLDER_LIST name");
        constexpr std::uint8_t allowed = folder::EntryFlagDir | folder::EntryFlagThumb |
                                         folder::EntryFlagPreviewImage |
                                         folder::EntryFlagPreviewText;
        if ((entry.flags & ~allowed) != 0) {
            throw EncodeError("FOLDER_LIST entry flags reserved bits set");
        }
        w.u8(static_cast<std::uint8_t>(entry.name.size()));
        w.str(entry.name);
        w.u8(entry.flags);
        w.u64(entry.size);
        w.u32(entry.mtime);
        w.hex16(entry.thumb_id, "FOLDER_LIST thumbId");
    }
    const auto payload = std::move(w).take();
    require_max(payload.size(), kMaxPayloadSize, "FOLDER_LIST payload");
    return payload;
}

Bytes encode_folder_action(const FolderAction& m) {
    if (!folder::action::is_valid_request(m.action)) {
        throw EncodeError("FOLDER_ACTION action out of range");
    }
    require_max(m.relative_path.size(), folder::MaxRelPathBytes, "FOLDER_ACTION path");
    Writer w;
    w.u16(m.req_id);
    w.hex16(m.root_id, "FOLDER_ACTION rootId");
    w.u8(m.action);
    w.u16(static_cast<std::uint16_t>(m.relative_path.size()));
    w.str(m.relative_path);
    return std::move(w).take();
}

Bytes encode_folder_result(const FolderResult& m) {
    if (!folder::action::is_valid_result_action(m.action)) {
        throw EncodeError("FOLDER_RESULT action out of range");
    }
    if (!folder::result::is_valid(m.result)) throw EncodeError("FOLDER_RESULT result invalid");
    Writer w;
    w.u16(m.req_id);
    w.u8(m.action);
    w.u8(m.result);
    return std::move(w).take();
}

Bytes encode_folder_thumb_request(const FolderThumbRequest& m) {
    Writer w;
    w.hex16(m.thumb_id, "FOLDER_THUMB_REQ thumbId");
    return std::move(w).take();
}

Bytes encode_folder_thumb(const FolderThumb& m) {
    require_range(static_cast<int>(m.data.size()), 1,
                  static_cast<int>(folder::ThumbChunkDataBytes), "FOLDER_THUMB chunk");
    Writer w;
    w.hex16(m.thumb_id, "FOLDER_THUMB thumbId");
    w.u8(m.fin ? 0x01 : 0x00);
    w.raw(m.data);
    return std::move(w).take();
}

Bytes encode_folder_preview_request(const FolderPreviewRequest& m) {
    if (!folder::preview_kind::is_valid(m.kind)) {
        throw EncodeError("FOLDER_PREVIEW_REQ kind out of range");
    }
    require_max(m.relative_path.size(), folder::MaxRelPathBytes, "FOLDER_PREVIEW_REQ path");
    Writer w;
    w.u16(m.req_id);
    w.hex16(m.root_id, "FOLDER_PREVIEW_REQ rootId");
    w.u8(m.kind);
    w.u16(static_cast<std::uint16_t>(m.relative_path.size()));
    w.str(m.relative_path);
    return std::move(w).take();
}

Bytes encode_folder_preview(const FolderPreview& m) {
    if (!folder::preview_kind::is_valid(m.kind)) {
        throw EncodeError("FOLDER_PREVIEW kind out of range");
    }
    const auto max_total = m.kind == folder::preview_kind::Image ? folder::MaxPreviewImageBytes
                                                                : folder::MaxPreviewTextBytes;
    if (m.total < 1 || m.total > max_total) throw EncodeError("FOLDER_PREVIEW total out of range");
    require_range(static_cast<int>(m.data.size()), 1,
                  static_cast<int>(folder::PreviewChunkDataBytes), "FOLDER_PREVIEW chunk");
    if (m.data.size() > m.total) throw EncodeError("FOLDER_PREVIEW chunk exceeds total");
    const std::uint8_t flags = static_cast<std::uint8_t>(
        (m.fin ? folder::PreviewFlagFin : 0) | (m.truncated ? folder::PreviewFlagTruncated : 0));
    Writer w;
    w.u16(m.req_id);
    w.u8(m.kind);
    w.u32(m.total);
    w.u8(flags);
    w.raw(m.data);
    return std::move(w).take();
}

FolderSync decode_folder_sync(Reader& r) {
    if (r.remaining() < 1) throw DecodeError("FOLDER_SYNC missing count");
    const auto count = r.u8();
    if (count > folder::MaxRoots) throw DecodeError("FOLDER_SYNC count exceeds 8");
    FolderSync m;
    m.roots.reserve(count);
    for (std::uint8_t n = 0; n < count; ++n) {
        if (r.remaining() < folder::RootIdBytes + 2) throw DecodeError("FOLDER_SYNC root truncated");
        FolderRootInfo root;
        root.id = r.hex16();
        const auto flags = r.u8();
        constexpr std::uint8_t allowed = folder::RootFlagAvailable | folder::RootFlagWritable |
                                         folder::RootFlagSyncReady;
        if ((flags & ~allowed) != 0) {
            throw DecodeError("FOLDER_SYNC flags reserved bits set");
        }
        root.available = (flags & folder::RootFlagAvailable) != 0;
        root.writable = (flags & folder::RootFlagWritable) != 0;
        root.sync_ready = (flags & folder::RootFlagSyncReady) != 0;
        const auto name_len = r.u8();
        if (name_len > folder::RootNameMaxBytes) throw DecodeError("FOLDER_SYNC name too long");
        if (r.remaining() < name_len) throw DecodeError("FOLDER_SYNC name truncated");
        root.name = r.str(name_len);
        if (r.remaining() < 2) throw DecodeError("FOLDER_SYNC missing pathLen");
        const auto path_len = r.u16();
        if (path_len > folder::RootPathMaxBytes) throw DecodeError("FOLDER_SYNC path too long");
        if (r.remaining() < path_len) throw DecodeError("FOLDER_SYNC path truncated");
        root.path = r.str(path_len);
        if (r.remaining() < 2) throw DecodeError("FOLDER_SYNC missing itemCount");
        root.item_count = r.u16();
        m.roots.push_back(std::move(root));
    }
    r.end("FOLDER_SYNC");
    return m;
}

FolderListRequest decode_folder_list_request(Reader& r) {
    constexpr std::size_t fixed = 2 + folder::RootIdBytes + 2 + 2;
    if (r.remaining() < fixed) throw DecodeError("FOLDER_LIST_REQ too short");
    FolderListRequest m;
    m.req_id = r.u16();
    m.root_id = r.hex16();
    m.start_index = r.u16();
    const auto path_len = r.u16();
    if (path_len > folder::MaxRelPathBytes) throw DecodeError("FOLDER_LIST_REQ path too long");
    if (r.remaining() != path_len) throw DecodeError("FOLDER_LIST_REQ length mismatch");
    m.relative_path = r.str(path_len);
    return m;
}

FolderList decode_folder_list(Reader& r) {
    constexpr std::size_t header = 2 + folder::RootIdBytes + 2 + 2 + 2 + 1 + 1;
    if (r.remaining() < header) throw DecodeError("FOLDER_LIST too short");
    FolderList m;
    m.req_id = r.u16();
    m.root_id = r.hex16();
    m.start_index = r.u16();
    m.total = r.u16();
    const auto count = r.u16();
    m.result = r.u8();
    m.flags = r.u8();
    if (count > folder::MaxEntriesPerFrame) throw DecodeError("FOLDER_LIST count exceeds 200");
    if (!folder::list_result::is_valid(m.result)) throw DecodeError("FOLDER_LIST result invalid");
    if ((m.flags & ~folder::ListFlagTruncated) != 0) {
        throw DecodeError("FOLDER_LIST flags reserved bits set");
    }
    if (m.total > folder::MaxEntries) throw DecodeError("FOLDER_LIST total exceeds 5000");
    m.entries.reserve(count);
    constexpr std::uint8_t allowed = folder::EntryFlagDir | folder::EntryFlagThumb |
                                     folder::EntryFlagPreviewImage | folder::EntryFlagPreviewText;
    for (std::uint16_t n = 0; n < count; ++n) {
        if (r.remaining() < 1) throw DecodeError("FOLDER_LIST entry missing nameLen");
        const auto name_len = r.u8();
        if (name_len < 1 || name_len > folder::EntryNameMaxBytes) {
            throw DecodeError("FOLDER_LIST entry nameLen out of range");
        }
        constexpr std::size_t fixed_entry = 1 + 8 + 4 + folder::ThumbIdBytes;
        if (r.remaining() < static_cast<std::size_t>(name_len) + fixed_entry) {
            throw DecodeError("FOLDER_LIST entry truncated");
        }
        FolderEntryInfo entry;
        entry.name = r.str(name_len);
        entry.flags = r.u8();
        if ((entry.flags & ~allowed) != 0) throw DecodeError("FOLDER_LIST entry flags invalid");
        entry.size = r.u64();
        entry.mtime = r.u32();
        entry.thumb_id = r.hex16();
        m.entries.push_back(std::move(entry));
    }
    r.end("FOLDER_LIST");
    return m;
}

FolderAction decode_folder_action(Reader& r) {
    constexpr std::size_t fixed = 2 + folder::RootIdBytes + 1 + 2;
    if (r.remaining() < fixed) throw DecodeError("FOLDER_ACTION too short");
    FolderAction m;
    m.req_id = r.u16();
    m.root_id = r.hex16();
    m.action = r.u8();
    if (!folder::action::is_valid_request(m.action)) throw DecodeError("FOLDER_ACTION action invalid");
    const auto path_len = r.u16();
    if (path_len > folder::MaxRelPathBytes) throw DecodeError("FOLDER_ACTION path too long");
    if (r.remaining() != path_len) throw DecodeError("FOLDER_ACTION length mismatch");
    m.relative_path = r.str(path_len);
    return m;
}

FolderResult decode_folder_result(Reader& r) {
    r.expect_size(4, "FOLDER_RESULT");
    FolderResult m{r.u16(), 0, 0};
    m.action = r.u8();
    m.result = r.u8();
    if (!folder::action::is_valid_result_action(m.action)) throw DecodeError("FOLDER_RESULT action invalid");
    if (!folder::result::is_valid(m.result)) throw DecodeError("FOLDER_RESULT result invalid");
    return m;
}

FolderThumbRequest decode_folder_thumb_req(Reader& r) {
    r.expect_size(folder::ThumbIdBytes, "FOLDER_THUMB_REQ");
    return FolderThumbRequest{r.hex16()};
}

FolderThumb decode_folder_thumb(Reader& r) {
    if (r.remaining() < folder::ThumbIdBytes + 1) throw DecodeError("FOLDER_THUMB too short");
    FolderThumb m;
    m.thumb_id = r.hex16();
    const auto flags = r.u8();
    if ((flags & ~0x01) != 0) throw DecodeError("FOLDER_THUMB flags reserved bits set");
    m.fin = (flags & 0x01) != 0;
    m.data = decode_rest(r);
    if (m.data.size() > folder::ThumbChunkDataBytes) {
        throw DecodeError("FOLDER_THUMB chunk size out of range");
    }
    return m;
}

FolderPreviewRequest decode_folder_preview_req(Reader& r) {
    constexpr std::size_t fixed = 2 + folder::RootIdBytes + 1 + 2;
    if (r.remaining() < fixed) throw DecodeError("FOLDER_PREVIEW_REQ too short");
    FolderPreviewRequest m;
    m.req_id = r.u16();
    m.root_id = r.hex16();
    m.kind = r.u8();
    if (!folder::preview_kind::is_valid(m.kind)) throw DecodeError("FOLDER_PREVIEW_REQ kind invalid");
    const auto path_len = r.u16();
    if (path_len > folder::MaxRelPathBytes) throw DecodeError("FOLDER_PREVIEW_REQ path too long");
    if (r.remaining() != path_len) throw DecodeError("FOLDER_PREVIEW_REQ length mismatch");
    m.relative_path = r.str(path_len);
    return m;
}

FolderPreview decode_folder_preview(Reader& r) {
    if (r.remaining() < 8) throw DecodeError("FOLDER_PREVIEW too short");
    FolderPreview m;
    m.req_id = r.u16();
    m.kind = r.u8();
    if (!folder::preview_kind::is_valid(m.kind)) throw DecodeError("FOLDER_PREVIEW kind invalid");
    m.total = r.u32();
    const auto max_total = m.kind == folder::preview_kind::Image ? folder::MaxPreviewImageBytes
                                                                : folder::MaxPreviewTextBytes;
    if (m.total < 1 || m.total > max_total) throw DecodeError("FOLDER_PREVIEW total out of range");
    const auto flags = r.u8();
    if ((flags & ~(folder::PreviewFlagFin | folder::PreviewFlagTruncated)) != 0) {
        throw DecodeError("FOLDER_PREVIEW flags reserved bits set");
    }
    m.fin = (flags & folder::PreviewFlagFin) != 0;
    m.truncated = (flags & folder::PreviewFlagTruncated) != 0;
    m.data = decode_rest(r);
    if (m.data.empty() || m.data.size() > folder::PreviewChunkDataBytes) {
        throw DecodeError("FOLDER_PREVIEW chunk size out of range");
    }
    if (m.data.size() > m.total) throw DecodeError("FOLDER_PREVIEW chunk exceeds total");
    return m;
}


}  // namespace fennec::protocol::codec_detail

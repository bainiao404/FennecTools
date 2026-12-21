#include "codec_detail.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fennec::protocol::codec_detail {

Bytes encode_sync_changed(const SyncChanged& m) {
    Writer w;
    w.hex16(m.root_id, "SYNC_CHANGED rootId");
    w.u32(m.generation);
    return std::move(w).take();
}

Bytes encode_sync_begin(const SyncBegin& m) {
    if (m.flags != 0) throw EncodeError("SYNC_BEGIN flags V1 must be 0");
    Writer w;
    w.u32(m.session_id);
    w.hex16(m.root_id, "SYNC_BEGIN rootId");
    w.u8(m.flags);
    return std::move(w).take();
}

Bytes encode_sync_begin_ack(const SyncBeginAck& m) {
    if (!sync::begin_result::is_valid(m.result)) {
        throw EncodeError("SYNC_BEGIN_ACK result invalid");
    }
    Writer w;
    w.u32(m.session_id);
    w.hex16(m.root_id, "SYNC_BEGIN_ACK rootId");
    w.u8(m.result);
    w.u32(m.generation);
    return std::move(w).take();
}

Bytes encode_sync_manifest(const SyncManifest& m) {
    require_max(m.entries.size(), sync::MaxEntries, "SYNC_MANIFEST entries");
    if (m.total > sync::MaxEntries) throw EncodeError("SYNC_MANIFEST total exceeds 20000");
    std::uint8_t flags = 0;
    if (m.fin) flags |= sync::ManifestFlagFin;
    if (m.truncated) flags |= sync::ManifestFlagTruncated;
    if (m.case_collision) flags |= sync::ManifestFlagCaseCollision;
    Writer w;
    w.u32(m.session_id);
    w.u32(m.generation);
    w.u16(m.seq);
    w.u16(m.total);
    w.u8(flags);
    w.u16(static_cast<std::uint16_t>(m.entries.size()));
    for (const auto& entry : m.entries) {
        write_sync_path(w, entry.path, "SYNC_MANIFEST");
        w.u8(entry.is_dir ? sync::EntryFlagDir : 0x00);
        if (entry.size < 0 || entry.mtime_ms < 0) {
            throw EncodeError("SYNC_MANIFEST size/mtime must not be negative");
        }
        w.u64(static_cast<std::uint64_t>(entry.size));
        w.u64(static_cast<std::uint64_t>(entry.mtime_ms));
    }
    const auto payload = std::move(w).take();
    require_max(payload.size(), kMaxPayloadSize, "SYNC_MANIFEST payload");
    return payload;
}

Bytes encode_sync_hash_req(const SyncHashReq& m) {
    return path_batch(m.session_id, m.req_id, m.paths, "SYNC_HASH_REQ");
}

Bytes encode_sync_hash(const SyncHash& m) {
    require_max(m.items.size(), 0xFFFFu, "SYNC_HASH items");
    Writer w;
    w.u32(m.session_id);
    w.u16(m.req_id);
    w.u16(static_cast<std::uint16_t>(m.items.size()));
    for (const auto& item : m.items) {
        write_sync_path(w, item.path, "SYNC_HASH");
        w.raw(item.sha256);
    }
    const auto payload = std::move(w).take();
    require_max(payload.size(), kMaxPayloadSize, "SYNC_HASH payload");
    return payload;
}

Bytes encode_sync_mkdir(const SyncMkdir& m) {
    return path_batch(m.session_id, m.req_id, m.paths, "SYNC_MKDIR");
}

Bytes encode_sync_delete(const SyncDelete& m) {
    return path_batch(m.session_id, m.req_id, m.paths, "SYNC_DELETE");
}

Bytes encode_sync_op_result(const SyncOpResult& m) {
    if (!sync::op::is_valid(m.op)) throw EncodeError("SYNC_OP_RESULT op invalid");
    if (!sync::op_result::is_valid(m.result)) throw EncodeError("SYNC_OP_RESULT result invalid");
    Writer w;
    w.u32(m.session_id);
    w.u16(m.req_id);
    w.u8(m.op);
    w.u8(m.result);
    w.u16(m.failed);
    return std::move(w).take();
}

Bytes encode_sync_pull_req(const SyncPullReq& m) {
    if (m.expected_size < 0 || m.expected_mtime_ms < 0) {
        throw EncodeError("SYNC_PULL_REQ expected values must not be negative");
    }
    Writer w;
    w.u32(m.session_id);
    w.u32(m.xfer_id);
    write_sync_path(w, m.path, "SYNC_PULL_REQ");
    w.u64(static_cast<std::uint64_t>(m.expected_size));
    w.u64(static_cast<std::uint64_t>(m.expected_mtime_ms));
    return std::move(w).take();
}

Bytes encode_sync_pull_begin(const SyncPullBegin& m) {
    if (m.size < 0 || m.mtime_ms < 0 || m.offset < 0) {
        throw EncodeError("SYNC_PULL_BEGIN metadata must not be negative");
    }
    Writer w;
    w.u32(m.session_id);
    w.u32(m.xfer_id);
    write_sync_path(w, m.path, "SYNC_PULL_BEGIN");
    w.u64(static_cast<std::uint64_t>(m.size));
    w.u64(static_cast<std::uint64_t>(m.mtime_ms));
    w.raw(m.sha256);
    w.u64(static_cast<std::uint64_t>(m.offset));
    return std::move(w).take();
}

Bytes encode_sync_push_begin(const SyncPushBegin& m) {
    if (m.size < 0 || m.mtime_ms < 0) {
        throw EncodeError("SYNC_PUSH_BEGIN metadata must not be negative");
    }
    if ((m.flags & ~sync::PushFlagOverwrite) != 0) {
        throw EncodeError("SYNC_PUSH_BEGIN flags reserved bits set");
    }
    Writer w;
    w.u32(m.session_id);
    w.u32(m.xfer_id);
    write_sync_path(w, m.path, "SYNC_PUSH_BEGIN");
    w.u64(static_cast<std::uint64_t>(m.size));
    w.u64(static_cast<std::uint64_t>(m.mtime_ms));
    w.raw(m.sha256);
    w.u8(m.flags);
    return std::move(w).take();
}

Bytes encode_sync_file_accept(const SyncFileAccept& m) {
    if (!sync::file_accept::is_valid(m.result)) {
        throw EncodeError("SYNC_FILE_ACCEPT result invalid");
    }
    Writer w;
    w.u32(m.session_id);
    w.u32(m.xfer_id);
    w.u8(m.result);
    return std::move(w).take();
}

Bytes encode_sync_file_data(const SyncFileData& m) {
    if (m.offset < 0) throw EncodeError("SYNC_FILE_DATA offset must not be negative");
    require_max(m.data.size(), sync::MaxFileChunkBytes, "SYNC_FILE_DATA chunk");
    Writer w;
    w.u32(m.session_id);
    w.u32(m.xfer_id);
    w.u64(static_cast<std::uint64_t>(m.offset));
    w.u8(m.fin ? sync::FileDataFlagFin : 0x00);
    w.raw(m.data);
    return std::move(w).take();
}

Bytes encode_sync_file_result(const SyncFileResult& m) {
    if (!sync::file_result::is_valid(m.result)) throw EncodeError("SYNC_FILE_RESULT result invalid");
    if (m.detail.size() > 255) throw EncodeError("SYNC_FILE_RESULT detail exceeds 255 bytes");
    Writer w;
    w.u32(m.session_id);
    w.u32(m.xfer_id);
    w.u8(m.result);
    w.u8(static_cast<std::uint8_t>(m.detail.size()));
    w.str(m.detail);
    return std::move(w).take();
}

Bytes encode_sync_end(const SyncEnd& m) {
    if (!sync::end_result::is_valid(m.result)) throw EncodeError("SYNC_END result invalid");
    Writer w;
    w.u32(m.session_id);
    w.u8(m.result);
    w.u32(m.added);
    w.u32(m.updated);
    w.u32(m.deleted);
    w.u32(m.conflicts);
    w.u32(m.failed);
    return std::move(w).take();
}

Bytes encode_sync_cancel(const SyncCancel& m) {
    Writer w;
    w.u32(m.session_id);
    return std::move(w).take();
}

SyncChanged decode_sync_changed(Reader& r) {
    r.expect_size(20, "SYNC_CHANGED");
    SyncChanged m;
    m.root_id = r.hex16();
    m.generation = r.u32();
    return m;
}

SyncBegin decode_sync_begin(Reader& r) {
    r.expect_size(21, "SYNC_BEGIN");
    SyncBegin m;
    m.session_id = r.u32();
    m.root_id = r.hex16();
    m.flags = r.u8();
    if (m.flags != 0) throw DecodeError("SYNC_BEGIN flags V1 must be 0");
    return m;
}

SyncBeginAck decode_sync_begin_ack(Reader& r) {
    r.expect_size(25, "SYNC_BEGIN_ACK");
    SyncBeginAck m;
    m.session_id = r.u32();
    m.root_id = r.hex16();
    m.result = r.u8();
    if (!sync::begin_result::is_valid(m.result)) {
        throw DecodeError("SYNC_BEGIN_ACK result invalid");
    }
    m.generation = r.u32();
    return m;
}

SyncManifest decode_sync_manifest(Reader& r) {
    if (r.remaining() < sync::ManifestHeaderBytes) {
        throw DecodeError("SYNC_MANIFEST header truncated");
    }
    SyncManifest m;
    m.session_id = r.u32();
    m.generation = r.u32();
    m.seq = r.u16();
    m.total = r.u16();
    if (m.total > sync::MaxEntries) throw DecodeError("SYNC_MANIFEST total exceeds 20000");
    const auto flags = r.u8();
    if ((flags & ~(sync::ManifestFlagFin | sync::ManifestFlagTruncated |
                   sync::ManifestFlagCaseCollision)) != 0) {
        throw DecodeError("SYNC_MANIFEST flags reserved bits set");
    }
    m.fin = (flags & sync::ManifestFlagFin) != 0;
    m.truncated = (flags & sync::ManifestFlagTruncated) != 0;
    m.case_collision = (flags & sync::ManifestFlagCaseCollision) != 0;
    const auto count = r.u16();
    if (count > sync::MaxEntries) throw DecodeError("SYNC_MANIFEST count exceeds 20000");
    m.entries.reserve(count);
    for (std::uint16_t n = 0; n < count; ++n) {
        SyncManifestEntry entry;
        entry.path = read_sync_path(r, "SYNC_MANIFEST");
        const auto entry_flags = r.u8();
        if ((entry_flags & ~sync::EntryFlagDir) != 0) {
            throw DecodeError("SYNC_MANIFEST entry flags reserved bits set");
        }
        entry.is_dir = (entry_flags & sync::EntryFlagDir) != 0;
        const auto size = r.u64();
        const auto mtime = r.u64();
        if (size > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) ||
            mtime > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
            throw DecodeError("SYNC_MANIFEST size/mtime overflow");
        }
        entry.size = static_cast<std::int64_t>(size);
        entry.mtime_ms = static_cast<std::int64_t>(mtime);
        m.entries.push_back(std::move(entry));
    }
    r.end("SYNC_MANIFEST");
    return m;
}

SyncHashReq decode_sync_hash_req(Reader& r) {
    auto batch = decode_path_batch(r, "SYNC_HASH_REQ");
    return SyncHashReq{batch.session_id, batch.req_id, std::move(batch.paths)};
}

SyncHash decode_sync_hash(Reader& r) {
    if (r.remaining() < 8) throw DecodeError("SYNC_HASH header truncated");
    SyncHash m;
    m.session_id = r.u32();
    m.req_id = r.u16();
    const auto count = r.u16();
    m.items.reserve(count);
    for (std::uint16_t n = 0; n < count; ++n) {
        SyncHashItem item;
        item.path = read_sync_path(r, "SYNC_HASH");
        const auto sha = r.take(32);
        std::copy(sha.begin(), sha.end(), item.sha256.begin());
        m.items.push_back(std::move(item));
    }
    r.end("SYNC_HASH");
    return m;
}

SyncMkdir decode_sync_mkdir(Reader& r) {
    auto batch = decode_path_batch(r, "SYNC_MKDIR");
    return SyncMkdir{batch.session_id, batch.req_id, std::move(batch.paths)};
}

SyncDelete decode_sync_delete(Reader& r) {
    auto batch = decode_path_batch(r, "SYNC_DELETE");
    return SyncDelete{batch.session_id, batch.req_id, std::move(batch.paths)};
}

SyncOpResult decode_sync_op_result(Reader& r) {
    r.expect_size(10, "SYNC_OP_RESULT");
    SyncOpResult m;
    m.session_id = r.u32();
    m.req_id = r.u16();
    m.op = r.u8();
    m.result = r.u8();
    m.failed = r.u16();
    if (!sync::op::is_valid(m.op)) throw DecodeError("SYNC_OP_RESULT op invalid");
    if (!sync::op_result::is_valid(m.result)) throw DecodeError("SYNC_OP_RESULT result invalid");
    return m;
}

SyncPullReq decode_sync_pull_req(Reader& r) {
    if (r.remaining() < 8) throw DecodeError("SYNC_PULL_REQ header truncated");
    SyncPullReq m;
    m.session_id = r.u32();
    m.xfer_id = r.u32();
    m.path = read_sync_path(r, "SYNC_PULL_REQ");
    const auto expected_size = r.u64();
    const auto expected_mtime = r.u64();
    if (expected_size > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) ||
        expected_mtime > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        throw DecodeError("SYNC_PULL_REQ expected value overflow");
    }
    m.expected_size = static_cast<std::int64_t>(expected_size);
    m.expected_mtime_ms = static_cast<std::int64_t>(expected_mtime);
    r.end("SYNC_PULL_REQ");
    return m;
}

SyncPullBegin decode_sync_pull_begin(Reader& r) {
    if (r.remaining() < 8) throw DecodeError("SYNC_PULL_BEGIN header truncated");
    SyncPullBegin m;
    m.session_id = r.u32();
    m.xfer_id = r.u32();
    m.path = read_sync_path(r, "SYNC_PULL_BEGIN");
    const auto size = r.u64();
    const auto mtime = r.u64();
    if (size > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) ||
        mtime > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        throw DecodeError("SYNC_PULL_BEGIN metadata overflow");
    }
    const auto sha = r.take(32);
    std::copy(sha.begin(), sha.end(), m.sha256.begin());
    const auto offset = r.u64();
    if (offset > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        throw DecodeError("SYNC_PULL_BEGIN offset overflow");
    }
    m.size = static_cast<std::int64_t>(size);
    m.mtime_ms = static_cast<std::int64_t>(mtime);
    m.offset = static_cast<std::int64_t>(offset);
    r.end("SYNC_PULL_BEGIN");
    return m;
}

SyncPushBegin decode_sync_push_begin(Reader& r) {
    if (r.remaining() < 8) throw DecodeError("SYNC_PUSH_BEGIN header truncated");
    SyncPushBegin m;
    m.session_id = r.u32();
    m.xfer_id = r.u32();
    m.path = read_sync_path(r, "SYNC_PUSH_BEGIN");
    const auto size = r.u64();
    const auto mtime = r.u64();
    if (size > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()) ||
        mtime > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        throw DecodeError("SYNC_PUSH_BEGIN metadata overflow");
    }
    const auto sha = r.take(32);
    std::copy(sha.begin(), sha.end(), m.sha256.begin());
    m.flags = r.u8();
    if ((m.flags & ~sync::PushFlagOverwrite) != 0) {
        throw DecodeError("SYNC_PUSH_BEGIN flags reserved bits set");
    }
    m.size = static_cast<std::int64_t>(size);
    m.mtime_ms = static_cast<std::int64_t>(mtime);
    r.end("SYNC_PUSH_BEGIN");
    return m;
}

SyncFileAccept decode_sync_file_accept(Reader& r) {
    r.expect_size(9, "SYNC_FILE_ACCEPT");
    SyncFileAccept m;
    m.session_id = r.u32();
    m.xfer_id = r.u32();
    m.result = r.u8();
    if (!sync::file_accept::is_valid(m.result)) {
        throw DecodeError("SYNC_FILE_ACCEPT result invalid");
    }
    return m;
}

SyncFileData decode_sync_file_data(Reader& r) {
    if (r.remaining() < sync::FileDataHeaderBytes) {
        throw DecodeError("SYNC_FILE_DATA header truncated");
    }
    SyncFileData m;
    m.session_id = r.u32();
    m.xfer_id = r.u32();
    const auto offset = r.u64();
    if (offset > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
        throw DecodeError("SYNC_FILE_DATA offset overflow");
    }
    m.offset = static_cast<std::int64_t>(offset);
    const auto flags = r.u8();
    if ((flags & ~sync::FileDataFlagFin) != 0) {
        throw DecodeError("SYNC_FILE_DATA flags reserved bits set");
    }
    m.fin = (flags & sync::FileDataFlagFin) != 0;
    m.data = decode_rest(r);
    if (m.data.size() > sync::MaxFileChunkBytes) {
        throw DecodeError("SYNC_FILE_DATA chunk exceeds 4079");
    }
    return m;
}

SyncFileResult decode_sync_file_result(Reader& r) {
    if (r.remaining() < 10) throw DecodeError("SYNC_FILE_RESULT header truncated");
    SyncFileResult m;
    m.session_id = r.u32();
    m.xfer_id = r.u32();
    m.result = r.u8();
    if (!sync::file_result::is_valid(m.result)) throw DecodeError("SYNC_FILE_RESULT result invalid");
    const auto detail_len = r.u8();
    m.detail = r.str(detail_len);
    r.end("SYNC_FILE_RESULT");
    return m;
}

SyncEnd decode_sync_end(Reader& r) {
    r.expect_size(25, "SYNC_END");
    SyncEnd m;
    m.session_id = r.u32();
    m.result = r.u8();
    if (!sync::end_result::is_valid(m.result)) throw DecodeError("SYNC_END result invalid");
    m.added = r.u32();
    m.updated = r.u32();
    m.deleted = r.u32();
    m.conflicts = r.u32();
    m.failed = r.u32();
    return m;
}

SyncCancel decode_sync_cancel(Reader& r) {
    r.expect_size(4, "SYNC_CANCEL");
    return SyncCancel{r.u32()};
}


}  // namespace fennec::protocol::codec_detail

#include "codec_detail.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace fennec::protocol::codec_detail {

Bytes encode_taskbar_sync(const TaskbarSync& m) {
    require_max(m.items.size(), taskbar::MaxItems, "TASKBAR_SYNC item count");
    Writer w;
    w.u8(static_cast<std::uint8_t>(m.items.size()));
    for (const auto& item : m.items) {
        require_max(item.title.size(), taskbar::TitleMaxBytes, "TASKBAR_SYNC title");
        require_range(item.state, taskbar::item_state::Normal,
                      taskbar::item_state::PinnedNotRunning, "TASKBAR_SYNC state");
        w.u64(static_cast<std::uint64_t>(item.id));
        w.u8(item.state);
        w.hex16(item.icon_id, "TASKBAR_SYNC iconId");
        w.u8(static_cast<std::uint8_t>(item.title.size()));
        w.str(item.title);
    }
    return std::move(w).take();
}

Bytes encode_taskbar_action(const TaskbarAction& m) {
    require_range(m.action, taskbar::action::Activate, taskbar::action::Launch,
                  "TASKBAR_ACTION action");
    Writer w;
    w.u64(static_cast<std::uint64_t>(m.id));
    w.u8(m.action);
    return std::move(w).take();
}

Bytes encode_taskbar_icon_request(const TaskbarIconRequest& m) {
    Writer w;
    w.hex16(m.icon_id, "TASKBAR_ICON_REQ iconId");
    return std::move(w).take();
}

Bytes encode_taskbar_icon(const TaskbarIcon& m) {
    require_max(m.data.size(), taskbar::MaxChunkDataBytes, "TASKBAR_ICON chunk");
    Writer w;
    w.hex16(m.icon_id, "TASKBAR_ICON iconId");
    w.u8(m.fin ? 0x01 : 0x00);
    w.raw(m.data);
    return std::move(w).take();
}

Bytes encode_tile_sync(const TileSync& m) {
    require_range(static_cast<int>(m.total), 1, static_cast<int>(tile::MaxSyncBytes),
                  "TILE_SYNC total");
    if (m.offset >= m.total) throw EncodeError("TILE_SYNC offset exceeds total");
    require_max(m.data.size(), tile::SyncChunkDataBytes, "TILE_SYNC chunk");
    if (static_cast<std::uint32_t>(m.offset + m.data.size()) > m.total) {
        throw EncodeError("TILE_SYNC offset+size exceeds total");
    }
    const bool complete = m.offset + m.data.size() == m.total;
    if (m.fin != complete) throw EncodeError("TILE_SYNC FIN must match total boundary");
    Writer w;
    w.u32(m.revision);
    w.u32(m.total);
    w.u16(m.offset);
    w.u8(m.fin ? tile::SyncFlagFin : 0x00);
    w.raw(m.data);
    return std::move(w).take();
}

Bytes encode_tile_action(const TileAction& m) {
    if (m.tile_id == 0) throw EncodeError("TILE_ACTION tileId must be non-zero");
    Writer w;
    w.hex16(m.board_id, "TILE_ACTION boardId");
    w.u16(m.tile_id);
    return std::move(w).take();
}

Bytes encode_tile_result(const TileResult& m) {
    if (m.tile_id == 0) throw EncodeError("TILE_RESULT tileId must be non-zero");
    require_range(m.result, tile::result::Ok, tile::result::Busy, "TILE_RESULT result");
    Writer w;
    w.hex16(m.board_id, "TILE_RESULT boardId");
    w.u16(m.tile_id);
    w.u8(m.result);
    return std::move(w).take();
}

Bytes encode_tile_icon_request(const TileIconRequest& m) {
    Writer w;
    w.hex16(m.icon_id, "TILE_ICON_REQ iconId");
    return std::move(w).take();
}

Bytes encode_tile_icon(const TileIcon& m) {
    require_range(static_cast<int>(m.total), 0, static_cast<int>(tile::MaxIconBytes),
                  "TILE_ICON total");
    require_max(m.data.size(), tile::IconChunkDataBytes, "TILE_ICON chunk");
    if (m.error) {
        if (!m.fin) throw EncodeError("TILE_ICON ERROR must be FIN");
        if (m.total != 0 || !m.data.empty()) {
            throw EncodeError("TILE_ICON ERROR must have total=0 and no data");
        }
    } else {
        if (m.total == 0) throw EncodeError("TILE_ICON total must be non-zero");
        if (m.data.empty()) throw EncodeError("TILE_ICON data must be non-empty");
    }
    std::uint8_t flags = m.fin ? tile::IconFlagFin : 0;
    if (m.error) flags |= tile::IconFlagError;
    Writer w;
    w.hex16(m.icon_id, "TILE_ICON iconId");
    w.u32(m.total);
    w.u8(flags);
    w.raw(m.data);
    return std::move(w).take();
}

TaskbarSync decode_taskbar_sync(Reader& r) {
    if (r.remaining() < 1) throw DecodeError("TASKBAR_SYNC missing count");
    const auto count = r.u8();
    if (count > taskbar::MaxItems) throw DecodeError("TASKBAR_SYNC count exceeds 32");
    TaskbarSync m;
    m.items.reserve(count);
    for (std::uint8_t n = 0; n < count; ++n) {
        if (r.remaining() < 8 + 1 + taskbar::IconIdBytes + 1) {
            throw DecodeError("TASKBAR_SYNC item truncated");
        }
        TaskbarItemInfo item;
        item.id = r.i64();
        item.state = r.u8();
        if (!taskbar::item_state::is_valid(item.state)) {
            throw DecodeError("TASKBAR_SYNC state out of range");
        }
        item.icon_id = r.hex16();
        const auto title_len = r.u8();
        if (r.remaining() < title_len) throw DecodeError("TASKBAR_SYNC title truncated");
        item.title = r.str(title_len);
        m.items.push_back(std::move(item));
    }
    r.end("TASKBAR_SYNC");
    return m;
}

TaskbarAction decode_taskbar_action(Reader& r) {
    r.expect_size(9, "TASKBAR_ACTION");
    TaskbarAction m;
    m.id = r.i64();
    m.action = r.u8();
    if (!taskbar::action::is_valid(m.action)) throw DecodeError("TASKBAR_ACTION action out of range");
    return m;
}

TaskbarIconRequest decode_taskbar_icon_req(Reader& r) {
    r.expect_size(taskbar::IconIdBytes, "TASKBAR_ICON_REQ");
    return TaskbarIconRequest{r.hex16()};
}

TaskbarIcon decode_taskbar_icon(Reader& r) {
    if (r.remaining() < taskbar::IconIdBytes + 1) throw DecodeError("TASKBAR_ICON truncated");
    TaskbarIcon m;
    m.icon_id = r.hex16();
    m.fin = (r.u8() & 0x01) != 0;
    m.data = decode_rest(r);
    if (m.data.size() > taskbar::MaxChunkDataBytes) throw DecodeError("TASKBAR_ICON chunk too large");
    return m;
}

TileSync decode_tile_sync(Reader& r) {
    if (r.remaining() < tile::SyncHeaderBytes) throw DecodeError("TILE_SYNC too short");
    TileSync m;
    m.revision = r.u32();
    m.total = r.u32();
    m.offset = r.u16();
    const auto flags = r.u8();
    if ((flags & ~tile::SyncFlagFin) != 0) throw DecodeError("TILE_SYNC reserved flags set");
    if (m.total < 1 || m.total > tile::MaxSyncBytes) throw DecodeError("TILE_SYNC total out of range");
    if (m.offset >= m.total) throw DecodeError("TILE_SYNC offset exceeds total");
    m.fin = (flags & tile::SyncFlagFin) != 0;
    m.data = decode_rest(r);
    if (m.data.size() > tile::SyncChunkDataBytes) throw DecodeError("TILE_SYNC chunk too large");
    if (static_cast<std::uint32_t>(m.offset + m.data.size()) > m.total) {
        throw DecodeError("TILE_SYNC offset+size exceeds total");
    }
    const bool complete = m.offset + m.data.size() == m.total;
    if (m.fin != complete) throw DecodeError("TILE_SYNC FIN/total mismatch");
    return m;
}

TileAction decode_tile_action(Reader& r) {
    r.expect_size(18, "TILE_ACTION");
    TileAction m;
    m.board_id = r.hex16();
    m.tile_id = r.u16();
    if (m.tile_id == 0) throw DecodeError("TILE_ACTION tileId must be non-zero");
    return m;
}

TileResult decode_tile_result(Reader& r) {
    r.expect_size(19, "TILE_RESULT");
    TileResult m;
    m.board_id = r.hex16();
    m.tile_id = r.u16();
    if (m.tile_id == 0) throw DecodeError("TILE_RESULT tileId must be non-zero");
    m.result = r.u8();
    if (!tile::result::is_valid(m.result)) throw DecodeError("TILE_RESULT result out of range");
    return m;
}

TileIconRequest decode_tile_icon_req(Reader& r) {
    r.expect_size(tile::IconIdBytes, "TILE_ICON_REQ");
    return TileIconRequest{r.hex16()};
}

TileIcon decode_tile_icon(Reader& r) {
    if (r.remaining() < tile::IconHeaderBytes) throw DecodeError("TILE_ICON truncated");
    TileIcon m;
    m.icon_id = r.hex16();
    m.total = r.u32();
    const auto flags = r.u8();
    if ((flags & ~(tile::IconFlagFin | tile::IconFlagError)) != 0) {
        throw DecodeError("TILE_ICON reserved flags set");
    }
    m.fin = (flags & tile::IconFlagFin) != 0;
    m.error = (flags & tile::IconFlagError) != 0;
    m.data = decode_rest(r);
    if (m.data.size() > tile::IconChunkDataBytes) throw DecodeError("TILE_ICON chunk too large");
    if (m.total > tile::MaxIconBytes) throw DecodeError("TILE_ICON total out of range");
    if (m.error) {
        if (!m.fin) throw DecodeError("TILE_ICON ERROR must be FIN");
        if (m.total != 0 || !m.data.empty()) {
            throw DecodeError("TILE_ICON ERROR must have total=0 and no data");
        }
    } else {
        if (m.total == 0) throw DecodeError("TILE_ICON total must be non-zero");
        if (m.data.empty()) throw DecodeError("TILE_ICON data must be non-empty");
    }
    return m;
}


}  // namespace fennec::protocol::codec_detail

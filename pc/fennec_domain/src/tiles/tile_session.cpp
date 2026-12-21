#include "fennec/domain/tiles/tile_session.h"

#include <QDebug>

#include <algorithm>
#include <cctype>

#include "fennec/protocol/constants.h"

namespace fennec::domain {
namespace {

bool is_hex32(const std::string& value) {
    if (value.size() != 32) return false;
    for (const auto ch : value) {
        if (!std::isxdigit(static_cast<unsigned char>(ch))) return false;
    }
    return true;
}

}  // namespace

TileSession::TileSession(CoreExecutor& core, ControlSend send_control, IconSend send_icon,
                         TileHost host)
    : core_(core),
      send_control_(std::move(send_control)),
      send_icon_(std::move(send_icon)),
      host_(std::move(host)),
      alive_(std::make_shared<bool>(true)) {}

TileSession::~TileSession() {
    *alive_ = false;
}

void TileSession::set_session_active(bool active) {
    if (active_ == active) return;
    active_ = active;
    ++icon_generation_;
    if (active_) send_sync();
}

void TileSession::notify_layout_changed() {
    if (active_) send_sync();
}

void TileSession::reset() {
    active_ = false;
    ++icon_generation_;
}

void TileSession::send_sync() {
    if (!host_.document) return;
    const auto snapshot = host_.document();
    if (snapshot.payload.empty()) return;
    if (snapshot.payload.size() > fennec::protocol::tile::MaxSyncBytes) {
        qWarning() << "[tile] layout document exceeds 128KiB, not sent";
        return;
    }
    const auto total = static_cast<std::uint32_t>(snapshot.payload.size());
    std::size_t offset = 0;
    int chunks = 0;
    while (offset < snapshot.payload.size()) {
        const auto chunk = std::min<std::size_t>(
            fennec::protocol::tile::SyncChunkDataBytes, snapshot.payload.size() - offset);
        const bool fin = offset + chunk >= snapshot.payload.size();
        fennec::protocol::TileSync message;
        message.revision = snapshot.revision;
        message.total = total;
        message.offset = static_cast<std::uint16_t>(offset);
        message.fin = fin;
        message.data.assign(snapshot.payload.begin() + static_cast<std::ptrdiff_t>(offset),
                            snapshot.payload.begin() + static_cast<std::ptrdiff_t>(offset + chunk));
        send_control_(message);
        offset += chunk;
        ++chunks;
    }
    qInfo() << "[tile] TILE_SYNC rev=" << snapshot.revision << "bytes=" << total
            << "chunks=" << chunks;
}

void TileSession::handle_action(const fennec::protocol::TileAction& action) {
    std::uint8_t result = fennec::protocol::tile::result::NotFound;
    if (is_hex32(action.board_id) && action.tile_id != 0) {
        try {
            result = host_.perform_action(action.board_id, action.tile_id);
        } catch (const std::exception& e) {
            qWarning() << "[tile] action failed:" << e.what();
            result = fennec::protocol::tile::result::Failed;
        }
    } else {
        qWarning() << "[tile] TILE_ACTION invalid board/tile id";
    }
    send_control_(fennec::protocol::TileResult{action.board_id, action.tile_id, result});
    qInfo() << "[tile] TILE_ACTION board=" << QString::fromStdString(action.board_id.substr(0, 8))
            << "tile=" << action.tile_id << "result=" << static_cast<int>(result);
}

void TileSession::handle_icon_request(const fennec::protocol::TileIconRequest& request) {
    if (!active_ || !is_hex32(request.icon_id)) {
        qWarning() << "[tile] TILE_ICON_REQ invalid or inactive";
        return;
    }
    const auto generation = icon_generation_;
    const auto icon_id = request.icon_id;
    host_.request_icon(
        icon_id,
        [this, alive = alive_, generation, icon_id](std::optional<std::string> png, bool error) {
            core_.post([this, alive, generation, icon_id, png = std::move(png), error]() mutable {
                if (!*alive || generation != icon_generation_ || !active_) return;
                if (error || !png.has_value() || png->empty()) {
                    fennec::protocol::TileIcon message;
                    message.icon_id = icon_id;
                    message.total = 0;
                    message.fin = true;
                    message.error = true;
                    send_icon_(message);
                    return;
                }
                send_icon_frames(icon_id, *png);
                qInfo() << "[tile] TILE_ICON id=" << QString::fromStdString(icon_id.substr(0, 8))
                        << "bytes=" << png->size();
            });
        });
}

void TileSession::send_icon_frames(const std::string& icon_id, const std::string& png) {
    if (png.size() > fennec::protocol::tile::MaxIconBytes) {
        qWarning() << "[tile] icon exceeds 512KiB:" << icon_id.substr(0, 8);
        return;
    }
    const auto total = static_cast<std::uint32_t>(png.size());
    std::size_t offset = 0;
    while (offset < png.size()) {
        const auto chunk =
            std::min<std::size_t>(fennec::protocol::tile::IconChunkDataBytes, png.size() - offset);
        const bool fin = offset + chunk >= png.size();
        fennec::protocol::TileIcon message;
        message.icon_id = icon_id;
        message.total = total;
        message.fin = fin;
        message.error = false;
        message.data.assign(
            reinterpret_cast<const std::uint8_t*>(png.data() + offset),
            reinterpret_cast<const std::uint8_t*>(png.data() + offset + chunk));
        if (!send_icon_(message)) {
            qWarning() << "[tile] TILE_ICON enqueue failed";
            return;
        }
        offset += chunk;
    }
}

}  // namespace fennec::domain
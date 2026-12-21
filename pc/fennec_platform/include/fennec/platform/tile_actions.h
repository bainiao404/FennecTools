// PC-side tile action execution (protocol v2.2). Targets come only from the PC-owned
// tile layout; the phone never supplies paths/URLs/commands.
#pragma once

#include <QString>

#include <cstdint>

#include "fennec/domain/tiles/tile_layout.h"

namespace fennec::platform {

// Returns fennec::protocol::tile::result::Ok/NotFound/Denied/Failed.
std::uint8_t perform_tile_action(const fennec::domain::TileAction& action);

}  // namespace fennec::platform
// Pure taskbar snapshot helpers (protocol v1.6): diff, title truncation, stable ids.
#pragma once

#include <QString>

#include <cstdint>
#include <vector>

#include "fennec/domain/ports/i_taskbar_port.h"

namespace fennec::domain::taskbar {

bool has_changed(const std::vector<TaskbarItem>& old_items,
                 const std::vector<TaskbarItem>& new_items);

// UTF-8 truncation to <=max_bytes on a code-point boundary.
QString truncate_title(const QString& title, int max_bytes = 60);

// MD5(UTF-8(lower(identity))) as 32 lowercase hex (16-byte icon cache key).
QString compute_icon_id(const QString& identity);

// MD5(UTF-8(lower(lnk_path))) first 8 bytes little-endian (stable pinned item id).
std::int64_t stable_item_id(const QString& lnk_path);

}  // namespace fennec::domain::taskbar
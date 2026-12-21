// Tile editor 共享的基础颜色/尺寸常量（画布与页面逻辑共用）。
#pragma once

#include <QColor>
#include <QString>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace fennec::ui {

inline constexpr std::array<std::uint32_t, 8> kDefaultColors = {
    0xFF0078D4u, 0xFF8764B8u, 0xFF00B294u, 0xFFFF9F0Au,
    0xFFE3008Cu, 0xFF4C4A48u, 0xFF744DA9u, 0xFF018574u,
};

inline QString color_css(std::uint32_t argb) {
    return QColor::fromRgba(argb).name(QColor::HexRgb);
}

inline QString default_color(int index) {
    const auto slot = static_cast<std::size_t>(std::max(0, index)) % kDefaultColors.size();
    return color_css(kDefaultColors[slot]);
}

}  // namespace fennec::ui

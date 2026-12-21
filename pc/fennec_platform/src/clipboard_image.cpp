#include "fennec/platform/clipboard_image.h"

#include <QBuffer>
#include <QImage>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <limits>

namespace fennec::platform {
namespace {

std::uint16_t read_u16(const char* p) {
    const auto* b = reinterpret_cast<const std::uint8_t*>(p);
    return static_cast<std::uint16_t>(b[0] | (b[1] << 8));
}

std::uint32_t read_u32(const char* p) {
    const auto* b = reinterpret_cast<const std::uint8_t*>(p);
    return static_cast<std::uint32_t>(b[0]) | (static_cast<std::uint32_t>(b[1]) << 8) |
           (static_cast<std::uint32_t>(b[2]) << 16) |
           (static_cast<std::uint32_t>(b[3]) << 24);
}

std::int32_t read_i32(const char* p) { return static_cast<std::int32_t>(read_u32(p)); }

void write_u16(char* p, std::uint16_t v) {
    auto* b = reinterpret_cast<std::uint8_t*>(p);
    b[0] = static_cast<std::uint8_t>(v & 0xFF);
    b[1] = static_cast<std::uint8_t>((v >> 8) & 0xFF);
}

void write_u32(char* p, std::uint32_t v) {
    auto* b = reinterpret_cast<std::uint8_t*>(p);
    for (int i = 0; i < 4; ++i) b[i] = static_cast<std::uint8_t>((v >> (8 * i)) & 0xFF);
}

bool looks_like_png(const QByteArray& bytes) {
    static constexpr std::uint8_t kSig[8] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    if (bytes.size() < 8) return false;
    return std::memcmp(bytes.constData(), kSig, 8) == 0;
}

}  // namespace

QImage dibToImage(const QByteArray& dib) {
    if (dib.size() < 40) return {};
    const char* p = dib.constData();

    const auto header_size = read_u32(p + 0);
    const auto width = read_i32(p + 4);
    const auto raw_height = read_i32(p + 8);
    const auto bit_count = read_u16(p + 14);
    const auto compression = read_u32(p + 16);

    if (header_size < 40 || width <= 0 || raw_height == 0) return {};
    if (bit_count != 24 && bit_count != 32) return {};
    if (compression != 0 && compression != 3) return {};
    if (compression == 3 && bit_count != 32) return {};

    const int height = raw_height < 0 ? -raw_height : raw_height;
    const bool top_down = raw_height < 0;
    const int bytes_per_pixel = bit_count / 8;
    const std::int64_t stride =
        ((static_cast<std::int64_t>(width) * bit_count + 31) / 32) * 4;
    std::int64_t pixel_offset = 40;
    if (compression == 3) pixel_offset += 12;  // three color masks
    const std::int64_t needed = pixel_offset + stride * height;
    if (dib.size() < needed) return {};

    QImage image(width, height, QImage::Format_ARGB32);
    if (image.isNull()) return {};

    bool has_alpha = false;
    for (int y = 0; y < height; ++y) {
        const std::int64_t src_row =
            pixel_offset + static_cast<std::int64_t>(top_down ? y : height - 1 - y) * stride;
        const auto* src = reinterpret_cast<const std::uint8_t*>(dib.constData() + src_row);
        auto* dst = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < width; ++x) {
            const auto* s = src + static_cast<std::int64_t>(x) * bytes_per_pixel;
            const std::uint8_t b = s[0];
            const std::uint8_t g = s[1];
            const std::uint8_t r = s[2];
            const std::uint8_t a =
                bytes_per_pixel == 4 ? s[3] : static_cast<std::uint8_t>(255);
            if (a != 0) has_alpha = true;
            dst[x] = qRgba(r, g, b, a);
        }
    }

    if (bytes_per_pixel == 4 && !has_alpha) {
        for (int y = 0; y < height; ++y) {
            auto* dst = reinterpret_cast<QRgb*>(image.scanLine(y));
            for (int x = 0; x < width; ++x) dst[x] = dst[x] | 0xFF000000u;
        }
    }
    return image;
}

QByteArray encodePng(const QImage& image) {
    if (image.isNull()) return {};
    QByteArray out;
    QBuffer buffer(&out);
    if (!buffer.open(QIODevice::WriteOnly)) return {};
    if (!image.save(&buffer, "PNG")) return {};
    return out;
}

QByteArray imageToDib(const QImage& image) {
    if (image.isNull()) return {};
    const QImage argb = image.convertToFormat(QImage::Format_ARGB32);
    if (argb.isNull()) return {};

    const int width = argb.width();
    const int height = argb.height();
    const std::int64_t stride = static_cast<std::int64_t>(width) * 4;
    const std::int64_t size = 40 + stride * height;
    if (size > static_cast<std::int64_t>(std::numeric_limits<int>::max())) return {};

    QByteArray out(static_cast<int>(size), '\0');
    char* p = out.data();
    write_u32(p + 0, 40);                             // biSize
    write_u32(p + 4, static_cast<std::uint32_t>(width));   // biWidth
    write_u32(p + 8, static_cast<std::uint32_t>(height));  // biHeight (bottom-up)
    write_u16(p + 12, 1);                             // biPlanes
    write_u16(p + 14, 32);                            // biBitCount
    write_u32(p + 16, 0);                             // BI_RGB
    write_u32(p + 20, static_cast<std::uint32_t>(stride * height));  // biSizeImage

    for (int y = 0; y < height; ++y) {
        const auto* src = reinterpret_cast<const QRgb*>(argb.constScanLine(height - 1 - y));
        auto* dst = reinterpret_cast<std::uint8_t*>(out.data() + 40 + stride * y);
        for (int x = 0; x < width; ++x) {
            const QRgb px = src[x];
            dst[x * 4 + 0] = static_cast<std::uint8_t>(qBlue(px));
            dst[x * 4 + 1] = static_cast<std::uint8_t>(qGreen(px));
            dst[x * 4 + 2] = static_cast<std::uint8_t>(qRed(px));
            dst[x * 4 + 3] = static_cast<std::uint8_t>(qAlpha(px));
        }
    }
    return out;
}

QSize pngSize(const QByteArray& png) {
    if (png.size() < 24 || !looks_like_png(png)) return QSize(0, 0);
    const auto* b = reinterpret_cast<const std::uint8_t*>(png.constData());
    const auto w = (static_cast<std::uint32_t>(b[16]) << 24) |
                   (static_cast<std::uint32_t>(b[17]) << 16) |
                   (static_cast<std::uint32_t>(b[18]) << 8) | b[19];
    const auto h = (static_cast<std::uint32_t>(b[20]) << 24) |
                   (static_cast<std::uint32_t>(b[21]) << 16) |
                   (static_cast<std::uint32_t>(b[22]) << 8) | b[23];
    return QSize(static_cast<int>(w), static_cast<int>(h));
}

}  // namespace fennec::platform
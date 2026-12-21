#include "doctest/doctest.h"

#include <QByteArray>
#include <QColor>
#include <QImage>

#include "fennec/platform/clipboard_image.h"

namespace {

char byte(unsigned value) { return static_cast<char>(static_cast<unsigned char>(value)); }

QByteArray header(int width, int height, std::uint16_t bit_count, std::uint32_t compression) {
    QByteArray h(40, '\0');
    auto put32 = [&h](int offset, std::uint32_t v) {
        h[offset + 0] = static_cast<char>(v & 0xFF);
        h[offset + 1] = static_cast<char>((v >> 8) & 0xFF);
        h[offset + 2] = static_cast<char>((v >> 16) & 0xFF);
        h[offset + 3] = static_cast<char>((v >> 24) & 0xFF);
    };
    put32(0, 40);
    put32(4, static_cast<std::uint32_t>(width));
    put32(8, static_cast<std::uint32_t>(height));
    h[12] = 1;
    h[14] = static_cast<char>(bit_count & 0xFF);
    h[15] = static_cast<char>((bit_count >> 8) & 0xFF);
    put32(16, compression);
    return h;
}

int stride(int width, int bit_count) { return ((width * bit_count + 31) / 32) * 4; }

QByteArray dib24_bottom_up() {
    const int s = stride(2, 24);  // 8
    QByteArray pixels(s * 2, '\0');
    // File row 1 = image bottom row (y=1): red red
    pixels[0] = 0x00; pixels[1] = 0x00; pixels[2] = byte(0xFF);
    pixels[3] = 0x00; pixels[4] = 0x00; pixels[5] = byte(0xFF);
    // File row 2 = image top row (y=0): blue green
    pixels[s + 0] = byte(0xFF); pixels[s + 1] = 0x00; pixels[s + 2] = 0x00;
    pixels[s + 3] = 0x00; pixels[s + 4] = byte(0xFF); pixels[s + 5] = 0x00;
    return header(2, 2, 24, 0) + pixels;
}

QByteArray dib32_zero_alpha() {
    const int s = stride(2, 32);  // 8
    QByteArray pixels(s * 2, '\0');
    // top-down: first row = y=0. BGRA, alpha all 0 (screenshot tool defect).
    pixels[0] = byte(0xFF); pixels[1] = 0x00; pixels[2] = 0x00; pixels[3] = 0x00;
    pixels[4] = 0x00; pixels[5] = byte(0xFF); pixels[6] = 0x00; pixels[7] = 0x00;
    pixels[s + 0] = 0x00; pixels[s + 1] = 0x00; pixels[s + 2] = byte(0xFF); pixels[s + 3] = 0x00;
    pixels[s + 4] = 0x00; pixels[s + 5] = 0x00; pixels[s + 6] = 0x00; pixels[s + 7] = 0x00;
    return header(2, -2, 32, 0) + pixels;
}

}  // namespace

TEST_SUITE("clipboard image") {
    TEST_CASE("DIB24 bottom-up: valid PNG and dimensions") {
        const auto image = fennec::platform::dibToImage(dib24_bottom_up());
        REQUIRE(!image.isNull());
        CHECK(image.width() == 2);
        CHECK(image.height() == 2);
        CHECK(image.pixelColor(0, 0) == QColor(0, 0, 255));  // blue
        CHECK(image.pixelColor(1, 0) == QColor(0, 255, 0));  // green
        CHECK(image.pixelColor(0, 1) == QColor(255, 0, 0));  // red
        CHECK(image.pixelColor(1, 1) == QColor(255, 0, 0));

        const auto png = fennec::platform::encodePng(image);
        REQUIRE(!png.isEmpty());
        CHECK(png.startsWith(QByteArray("\x89PNG\r\n\x1a\n", 8)));
        CHECK(fennec::platform::pngSize(png) == QSize(2, 2));
    }

    TEST_CASE("DIB32 alpha all zero: forced opaque") {
        const auto image = fennec::platform::dibToImage(dib32_zero_alpha());
        REQUIRE(!image.isNull());
        CHECK(image.width() == 2);
        CHECK(image.height() == 2);
        CHECK(image.pixelColor(0, 0) == QColor(0, 0, 255));
        CHECK(image.pixelColor(0, 0).alpha() == 255);
        CHECK(image.pixelColor(1, 0) == QColor(0, 255, 0));
        const auto png = fennec::platform::encodePng(image);
        CHECK(fennec::platform::pngSize(png) == QSize(2, 2));
    }

    TEST_CASE("DIB BI_BITFIELDS32 with 12-byte mask header") {
        QByteArray masks(12, '\0');
        masks[0] = 0x00; masks[1] = 0x00; masks[2] = byte(0xFF); masks[3] = 0x00;  // R
        masks[4] = 0x00; masks[5] = byte(0xFF); masks[6] = 0x00; masks[7] = 0x00;  // G
        masks[8] = byte(0xFF); masks[9] = 0x00; masks[10] = 0x00; masks[11] = 0x00;  // B
        const QByteArray pixel = QByteArray::fromHex("FF0000FF");  // BGRA blue
        const auto dib = header(1, -1, 32, 3) + masks + pixel;
        const auto image = fennec::platform::dibToImage(dib);
        REQUIRE(!image.isNull());
        CHECK(image.size() == QSize(1, 1));
        CHECK(image.pixelColor(0, 0) == QColor(0, 0, 255));
    }

    TEST_CASE("unsupported formats return null") {
        CHECK(fennec::platform::dibToImage(header(1, 1, 8, 0) + QByteArray(64, '\0')).isNull());
        CHECK(fennec::platform::dibToImage(header(1, 1, 24, 1) + QByteArray(64, '\0')).isNull());
        CHECK(fennec::platform::dibToImage(header(1, 1, 32, 4) + QByteArray(64, '\0')).isNull());
    }

    TEST_CASE("truncated or invalid header returns null") {
        CHECK(fennec::platform::dibToImage(QByteArray(10, '\0')).isNull());
        CHECK(fennec::platform::dibToImage(header(0, 1, 24, 0)).isNull());
        CHECK(fennec::platform::dibToImage(header(1, 0, 24, 0)).isNull());
        CHECK(fennec::platform::dibToImage(header(2, 2, 24, 0) + QByteArray(4, '\0')).isNull());
    }

    TEST_CASE("imageToDib round-trips through dibToImage") {
        QImage image(3, 2, QImage::Format_ARGB32);
        image.fill(QColor(10, 20, 30, 128));
        image.setPixelColor(2, 1, QColor(200, 100, 50, 255));
        const auto dib = fennec::platform::imageToDib(image);
        REQUIRE(!dib.isEmpty());
        const auto decoded = fennec::platform::dibToImage(dib);
        REQUIRE(!decoded.isNull());
        CHECK(decoded.size() == QSize(3, 2));
        CHECK(decoded.pixelColor(0, 0) == QColor(10, 20, 30, 128));
        CHECK(decoded.pixelColor(2, 1) == QColor(200, 100, 50, 255));
    }

    TEST_CASE("pngSize invalid input returns zero") {
        CHECK(fennec::platform::pngSize(QByteArray::fromHex("010203")) == QSize(0, 0));
        CHECK(fennec::platform::pngSize(QByteArray(64, '\0')) == QSize(0, 0));
    }
}
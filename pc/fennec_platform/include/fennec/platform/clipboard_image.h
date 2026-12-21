// DIB <-> QImage helpers (clipboard/taskbar icons). No GDI+.
#pragma once

#include <QByteArray>
#include <QImage>
#include <QSize>

namespace fennec::platform {

// CF_DIB (BITMAPINFOHEADER + pixels) -> QImage. Supports 24/32bpp BI_RGB and 32bpp
// BI_BITFIELDS (3 masks), top-down or bottom-up. Returns a null QImage on unsupported input.
// 32bpp DIBs whose alpha channel is entirely zero are treated as opaque (screenshot tools
// commonly zero it).
QImage dibToImage(const QByteArray& dib);

// QImage -> PNG bytes (Qt PNG encoder).
QByteArray encodePng(const QImage& image);

// QImage -> 32bpp bottom-up CF_DIB payload (BITMAPINFOHEADER + BGRA pixels).
QByteArray imageToDib(const QImage& image);

// Read width/height from a PNG IHDR; (0,0) on invalid input.
QSize pngSize(const QByteArray& png);

}  // namespace fennec::platform
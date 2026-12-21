#include "fennec/platform/windows_clipboard.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <QByteArray>
#include <QImage>
#include <QMetaObject>
#include <QString>

#include <cstring>
#include <mutex>

#include "fennec/platform/clipboard_image.h"

namespace fennec::platform {
namespace {

constexpr wchar_t kWindowClass[] = L"STClipboardMessageWindow";

UINT png_clipboard_format() {
    static const UINT format = RegisterClipboardFormatW(L"PNG");
    return format;
}

bool looks_like_png(const QByteArray& bytes) {
    static constexpr unsigned char kSig[8] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
    return bytes.size() > 8 && std::memcmp(bytes.constData(), kSig, 8) == 0;
}

void ensure_window_class() {
    static std::once_flag once;
    std::call_once(once, [] {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = &WindowsClipboard::wndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = kWindowClass;
        RegisterClassExW(&wc);
    });
}

QString read_clipboard_text_unlocked() {
    const HANDLE handle = GetClipboardData(CF_UNICODETEXT);
    if (handle == nullptr) return {};
    const auto* ptr = static_cast<const wchar_t*>(GlobalLock(handle));
    if (ptr == nullptr) return {};
    constexpr std::size_t kMaxChars = 1u << 20;
    std::size_t len = 0;
    while (len < kMaxChars && ptr[len] != L'\0') ++len;
    const QString text = QString::fromWCharArray(ptr, static_cast<int>(len));
    GlobalUnlock(handle);
    return text;
}

QByteArray read_registered_png_unlocked() {
    const UINT format = png_clipboard_format();
    if (format == 0 || !IsClipboardFormatAvailable(format)) return {};
    const HANDLE handle = GetClipboardData(format);
    if (handle == nullptr) return {};
    const auto* ptr = static_cast<const char*>(GlobalLock(handle));
    if (ptr == nullptr) return {};
    const auto size = static_cast<int>(GlobalSize(handle));
    QByteArray png;
    if (size > 0) png = QByteArray(ptr, size);
    GlobalUnlock(handle);
    return looks_like_png(png) ? png : QByteArray{};
}

QByteArray read_dib_as_png_unlocked() {
    if (!IsClipboardFormatAvailable(CF_DIB)) return {};
    const HANDLE handle = GetClipboardData(CF_DIB);
    if (handle == nullptr) return {};
    const auto* ptr = static_cast<const char*>(GlobalLock(handle));
    if (ptr == nullptr) return {};
    const auto size = static_cast<int>(GlobalSize(handle));
    QByteArray dib;
    if (size >= 40) dib = QByteArray(ptr, size);
    GlobalUnlock(handle);
    if (dib.isEmpty()) return {};
    return encodePng(dibToImage(dib));
}

}  // namespace

WindowsClipboard::WindowsClipboard(QObject* parent) : QObject(parent) {
    qRegisterMetaType<fennec::platform::ClipboardSnapshot>("fennec::platform::ClipboardSnapshot");
    debounce_.setSingleShot(true);
    connect(&debounce_, &QTimer::timeout, this, &WindowsClipboard::pollOnce);
    poll_.setInterval(250);
    connect(&poll_, &QTimer::timeout, this, &WindowsClipboard::pollOnce);
}

WindowsClipboard::~WindowsClipboard() { stopMonitoring(); }

bool WindowsClipboard::startMonitoring(QString* error) {
    if (monitoring_) return true;

    ensure_window_class();
    hwnd_ = CreateWindowExW(0, kWindowClass, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr,
                            GetModuleHandleW(nullptr), this);
    if (hwnd_ != nullptr) {
        SetWindowLongPtrW(hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        if (AddClipboardFormatListener(hwnd_)) {
            event_mode_ = true;
            monitoring_ = true;
            return true;
        }
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }

    // Fallback: 250ms polling (same degradation as the .NET implementation).
    event_mode_ = false;
    monitoring_ = true;
    poll_.start();
    if (error != nullptr) {
        *error = QStringLiteral("clipboard event listener unavailable; using 250ms polling");
    }
    return true;
}

void WindowsClipboard::stopMonitoring() {
    if (hwnd_ != nullptr) {
        RemoveClipboardFormatListener(hwnd_);
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    debounce_.stop();
    poll_.stop();
    monitoring_ = false;
    event_mode_ = false;
}

QString WindowsClipboard::monitorMode() const {
    if (!monitoring_) return QStringLiteral("off");
    return event_mode_ ? QStringLiteral("event") : QStringLiteral("poll");
}

ClipboardSnapshot WindowsClipboard::readContent() {
    ClipboardSnapshot snapshot;
    if (!openClipboardWithRetry()) return snapshot;
    const auto text = read_clipboard_text_unlocked();
    if (!text.isEmpty()) {
        snapshot.kind = ClipboardSnapshot::Kind::Text;
        snapshot.text = text;
        CloseClipboard();
        return snapshot;
    }

    const auto png = read_registered_png_unlocked();
    if (!png.isEmpty()) {
        const auto size = pngSize(png);
        snapshot.kind = ClipboardSnapshot::Kind::Image;
        snapshot.png = png;
        snapshot.width = size.width();
        snapshot.height = size.height();
        CloseClipboard();
        return snapshot;
    }

    const auto dib_png = read_dib_as_png_unlocked();
    if (!dib_png.isEmpty()) {
        const auto size = pngSize(dib_png);
        snapshot.kind = ClipboardSnapshot::Kind::Image;
        snapshot.png = dib_png;
        snapshot.width = size.width();
        snapshot.height = size.height();
    }
    CloseClipboard();
    return snapshot;
}

bool WindowsClipboard::setText(const QString& text) {
    if (!openClipboardWithRetry()) return false;
    if (!EmptyClipboard()) {
        CloseClipboard();
        return false;
    }
    const auto units = static_cast<std::size_t>(text.size()) + 1;
    HGLOBAL handle = GlobalAlloc(GMEM_MOVEABLE, units * sizeof(wchar_t));
    if (handle == nullptr) {
        CloseClipboard();
        return false;
    }
    auto* dst = static_cast<wchar_t*>(GlobalLock(handle));
    if (dst == nullptr) {
        GlobalFree(handle);
        CloseClipboard();
        return false;
    }
    std::memcpy(dst, text.utf16(), static_cast<std::size_t>(text.size()) * sizeof(wchar_t));
    dst[text.size()] = L'\0';
    GlobalUnlock(handle);
    if (SetClipboardData(CF_UNICODETEXT, handle) == nullptr) {
        GlobalFree(handle);
        CloseClipboard();
        return false;
    }
    CloseClipboard();

    last_ = ClipboardSnapshot{};
    last_.kind = ClipboardSnapshot::Kind::Text;
    last_.text = text;
    has_last_ = true;
    return true;
}

bool WindowsClipboard::setImagePng(const QByteArray& png) {
    const QImage image = QImage::fromData(png, "PNG");
    if (image.isNull()) return false;
    const QByteArray dib = imageToDib(image);
    if (dib.isEmpty()) return false;

    if (!openClipboardWithRetry()) return false;
    if (!EmptyClipboard()) {
        CloseClipboard();
        return false;
    }

    HGLOBAL dib_handle = GlobalAlloc(GMEM_MOVEABLE, static_cast<SIZE_T>(dib.size()));
    if (dib_handle == nullptr) {
        CloseClipboard();
        return false;
    }
    if (auto* dst = static_cast<char*>(GlobalLock(dib_handle)); dst != nullptr) {
        std::memcpy(dst, dib.constData(), static_cast<std::size_t>(dib.size()));
        GlobalUnlock(dib_handle);
    } else {
        GlobalFree(dib_handle);
        CloseClipboard();
        return false;
    }
    if (SetClipboardData(CF_DIB, dib_handle) == nullptr) {
        GlobalFree(dib_handle);
        CloseClipboard();
        return false;
    }

    const UINT png_format = png_clipboard_format();
    if (png_format != 0) {
        HGLOBAL png_handle = GlobalAlloc(GMEM_MOVEABLE, static_cast<SIZE_T>(png.size()));
        if (png_handle != nullptr) {
            if (auto* dst = static_cast<char*>(GlobalLock(png_handle)); dst != nullptr) {
                std::memcpy(dst, png.constData(), static_cast<std::size_t>(png.size()));
                GlobalUnlock(png_handle);
                if (SetClipboardData(png_format, png_handle) == nullptr) GlobalFree(png_handle);
            } else {
                GlobalFree(png_handle);
            }
        }
    }
    CloseClipboard();

    last_ = ClipboardSnapshot{};
    last_.kind = ClipboardSnapshot::Kind::Image;
    last_.png = png;
    last_.width = image.width();
    last_.height = image.height();
    has_last_ = true;
    return true;
}

LRESULT CALLBACK WindowsClipboard::wndProc(HWND hwnd, UINT msg, WPARAM wparam,
                                           LPARAM lparam) {
    if (msg == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lparam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    } else if (msg == WM_CLIPBOARDUPDATE) {
        auto* self = reinterpret_cast<WindowsClipboard*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (self != nullptr) {
            QMetaObject::invokeMethod(self, [self] { self->onClipboardUpdate(); },
                                      Qt::QueuedConnection);
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

void WindowsClipboard::onClipboardUpdate() {
    if (!monitoring_) return;
    debounce_.start(50);  // coalesce the burst of updates a single copy often produces
}

void WindowsClipboard::pollOnce() {
    if (!monitoring_) return;
    emitIfChanged(readContent());
}

void WindowsClipboard::emitIfChanged(const ClipboardSnapshot& snapshot) {
    if (has_last_ && last_.kind == snapshot.kind && last_.text == snapshot.text &&
        last_.png == snapshot.png) {
        return;
    }
    last_ = snapshot;
    has_last_ = true;
    emit contentChanged(snapshot);
}

bool WindowsClipboard::openClipboardWithRetry() {
    for (int i = 0; i < 200; ++i) {
        if (OpenClipboard(nullptr)) return true;
        Sleep(1);
    }
    return false;
}

}  // namespace fennec::platform
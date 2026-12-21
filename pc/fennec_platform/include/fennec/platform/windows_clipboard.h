// Windows clipboard monitor/writer (Phase-0 D8). Port of WindowsClipboard.cs:
// message-only window + WM_CLIPBOARDUPDATE, 50ms debounce, 250ms polling fallback,
// text-first read, registered "PNG" then CF_DIB, write CF_DIB + registered PNG.
#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QTimer>

namespace fennec::platform {

struct ClipboardSnapshot {
    enum class Kind { None, Text, Image };
    Kind kind = Kind::None;
    QString text;
    QByteArray png;
    int width = 0;
    int height = 0;
};

class WindowsClipboard : public QObject {
    Q_OBJECT

public:
    explicit WindowsClipboard(QObject* parent = nullptr);
    ~WindowsClipboard() override;

    // Start event-driven monitoring; falls back to 250ms polling if the message-only
    // window cannot be created. Idempotent.
    bool startMonitoring(QString* error = nullptr);
    void stopMonitoring();

    // "event" / "poll" / "off" (UI/status display).
    [[nodiscard]] QString monitorMode() const;

    // Text first; otherwise registered "PNG"; otherwise CF_DIB -> PNG.
    ClipboardSnapshot readContent();

    bool setText(const QString& text);
    bool setImagePng(const QByteArray& png);

    // Win32 callback (public so the class-registration helper can reference it).
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);

signals:
    void contentChanged(fennec::platform::ClipboardSnapshot snapshot);

private:
    void onClipboardUpdate();
    void pollOnce();
    void emitIfChanged(const ClipboardSnapshot& snapshot);
    static bool openClipboardWithRetry();

    HWND hwnd_ = nullptr;
    QTimer debounce_;
    QTimer poll_;
    ClipboardSnapshot last_;
    bool has_last_ = false;
    bool monitoring_ = false;
    bool event_mode_ = false;
};

}  // namespace fennec::platform

Q_DECLARE_METATYPE(fennec::platform::ClipboardSnapshot)
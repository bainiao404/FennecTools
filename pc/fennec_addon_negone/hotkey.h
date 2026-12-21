// Global hotkey owned by the add-on (not the host). A hidden Qt window receives
// WM_HOTKEY from RegisterHotKey; no application-wide low-level hook is installed.
#pragma once

#include <QString>
#include <QWidget>

#include <functional>

namespace fennec::negone {

class GlobalHotkey final : public QWidget {
public:
    explicit GlobalHotkey(QWidget* parent = nullptr);
    ~GlobalHotkey() override;

    GlobalHotkey(const GlobalHotkey&) = delete;
    GlobalHotkey& operator=(const GlobalHotkey&) = delete;

    bool registerSequence(const QString& sequence, QString* error = nullptr);
    void unregister();

    std::function<void()> onPressed;

protected:
    bool nativeEvent(const QByteArray& event_type, void* message, qintptr* result) override;

private:
    int id_ = 0;
};

}  // namespace fennec::negone
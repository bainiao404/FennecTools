#include "hotkey.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <QKeySequence>

namespace {
constexpr int kHotkeyId = 0xB001;

int qt_key_to_vk(Qt::Key key) {
    if (key >= Qt::Key_A && key <= Qt::Key_Z) {
        return 'A' + (key - Qt::Key_A);
    }
    if (key >= Qt::Key_0 && key <= Qt::Key_9) {
        return '0' + (key - Qt::Key_0);
    }
    if (key >= Qt::Key_F1 && key <= Qt::Key_F24) {
        return VK_F1 + (key - Qt::Key_F1);
    }
    switch (key) {
        case Qt::Key_Escape: return VK_ESCAPE;
        case Qt::Key_Tab: return VK_TAB;
        case Qt::Key_Backspace: return VK_BACK;
        case Qt::Key_Return:
        case Qt::Key_Enter: return VK_RETURN;
        case Qt::Key_Space: return VK_SPACE;
        case Qt::Key_Insert: return VK_INSERT;
        case Qt::Key_Delete: return VK_DELETE;
        case Qt::Key_Home: return VK_HOME;
        case Qt::Key_End: return VK_END;
        case Qt::Key_PageUp: return VK_PRIOR;
        case Qt::Key_PageDown: return VK_NEXT;
        case Qt::Key_Left: return VK_LEFT;
        case Qt::Key_Right: return VK_RIGHT;
        case Qt::Key_Up: return VK_UP;
        case Qt::Key_Down: return VK_DOWN;
        case Qt::Key_QuoteLeft: return VK_OEM_3;
        case Qt::Key_Minus: return VK_OEM_MINUS;
        case Qt::Key_Equal: return VK_OEM_PLUS;
        case Qt::Key_BracketLeft: return VK_OEM_4;
        case Qt::Key_BracketRight: return VK_OEM_6;
        case Qt::Key_Backslash: return VK_OEM_5;
        case Qt::Key_Semicolon: return VK_OEM_1;
        case Qt::Key_Apostrophe: return VK_OEM_7;
        case Qt::Key_Comma: return VK_OEM_COMMA;
        case Qt::Key_Period: return VK_OEM_PERIOD;
        case Qt::Key_Slash: return VK_OEM_2;
        default: return 0;
    }
}

}  // namespace

namespace fennec::negone {

GlobalHotkey::GlobalHotkey(QWidget* parent) : QWidget(parent, Qt::Tool) {
    setObjectName(QStringLiteral("negoneHotkeyWindow"));
    setAttribute(Qt::WA_DontShowOnScreen, true);
}

GlobalHotkey::~GlobalHotkey() { unregister(); }

void GlobalHotkey::unregister() {
    if (id_ == 0) return;
    UnregisterHotKey(reinterpret_cast<HWND>(winId()), id_);
    id_ = 0;
}

bool GlobalHotkey::registerSequence(const QString& sequence, QString* error) {
    unregister();
    const QKeySequence parsed(sequence);
    if (parsed.isEmpty() || parsed.count() != 1) {
        if (error != nullptr) *error = QStringLiteral("快捷键格式无效");
        return false;
    }
    const QKeyCombination combo = parsed[0];
    const int vk = qt_key_to_vk(combo.key());
    if (vk == 0) {
        if (error != nullptr) *error = QStringLiteral("不支持这个按键，请换一个组合");
        return false;
    }
    UINT modifiers = MOD_NOREPEAT;
    const auto qmods = combo.keyboardModifiers();
    if (qmods.testFlag(Qt::ControlModifier)) modifiers |= MOD_CONTROL;
    if (qmods.testFlag(Qt::AltModifier)) modifiers |= MOD_ALT;
    if (qmods.testFlag(Qt::ShiftModifier)) modifiers |= MOD_SHIFT;
    if (qmods.testFlag(Qt::MetaModifier)) modifiers |= MOD_WIN;

    const HWND hwnd = reinterpret_cast<HWND>(winId());
    if (hwnd == nullptr) {
        if (error != nullptr) *error = QStringLiteral("无法创建热键窗口");
        return false;
    }
    id_ = kHotkeyId;
    if (!RegisterHotKey(hwnd, id_, modifiers, static_cast<UINT>(vk))) {
        id_ = 0;
        if (error != nullptr) {
            *error = QStringLiteral("快捷键 %1 注册失败（可能被其他程序占用）")
                         .arg(parsed.toString(QKeySequence::NativeText));
        }
        return false;
    }
    return true;
}

bool GlobalHotkey::nativeEvent(const QByteArray& event_type, void* message,
                               qintptr* result) {
    static_cast<void>(event_type);
    static_cast<void>(result);
    auto* msg = static_cast<MSG*>(message);
    if (msg != nullptr && msg->message == WM_HOTKEY &&
        static_cast<int>(msg->wParam) == id_) {
        if (onPressed) onPressed();
        return true;
    }
    return false;
}

}  // namespace fennec::negone
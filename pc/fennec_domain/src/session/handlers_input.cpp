#include "fennec/domain/session.h"

#include <QDebug>

namespace fennec::domain {

void Session::registerInputHandlers() {
    frame_router_.on<fennec::protocol::MouseMove>([this](const fennec::protocol::MouseMove& move) {
        if (input_session_ != nullptr) input_session_->handleMouseMove(move);
    });
    frame_router_.on<fennec::protocol::MouseButton>([this](const fennec::protocol::MouseButton& button) {
        if (input_session_ != nullptr) input_session_->handleMouseButton(button);
    });
    frame_router_.on<fennec::protocol::MouseScroll>([this](const fennec::protocol::MouseScroll& scroll) {
        if (input_session_ != nullptr) input_session_->handleMouseScroll(scroll);
    });
    frame_router_.on<fennec::protocol::Key>([this](const fennec::protocol::Key& key) {
        if (input_session_ != nullptr) input_session_->handleKey(key);
    });
    frame_router_.on<fennec::protocol::Text>([this](const fennec::protocol::Text& text) {
        if (input_session_ != nullptr) input_session_->handleText(text);
    });
    frame_router_.on<fennec::protocol::Hotkey>([this](const fennec::protocol::Hotkey& hotkey) {
        if (input_session_ != nullptr) input_session_->handleHotkey(hotkey);
    });
    frame_router_.on<fennec::protocol::HotkeyKeys>([this](const fennec::protocol::HotkeyKeys& keys) {
        if (input_session_ != nullptr) input_session_->handleHotkeyKeys(keys);
    });
    frame_router_.on<fennec::protocol::GamepadTap>([this](const fennec::protocol::GamepadTap& tap) {
        if (input_session_ != nullptr) input_session_->handleGamepadTap(tap);
    });
    frame_router_.on<fennec::protocol::GamepadBtn>([this](const fennec::protocol::GamepadBtn& button) {
        if (input_session_ != nullptr) input_session_->handleGamepadButton(button);
    });
    frame_router_.on<fennec::protocol::GamepadAxis>([this](const fennec::protocol::GamepadAxis& axis) {
        if (input_session_ != nullptr) input_session_->handleGamepadAxis(axis);
    });
}

}  // namespace fennec::domain

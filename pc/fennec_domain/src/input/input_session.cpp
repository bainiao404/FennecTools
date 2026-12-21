#include "fennec/domain/input/input_session.h"

#include <QDebug>
#include <QString>
#include <QStringList>

#include <algorithm>
#include <utility>

#include "fennec/protocol/constants.h"

namespace fennec::domain {
namespace {

constexpr int kGamepadTapHoldMs = 30;

int scale_delta(std::int16_t delta, double scale) {
    const auto scaled = static_cast<int>(std::lround(static_cast<double>(delta) * scale));
    return std::clamp(scaled, -32768, 32767);
}

}  // namespace

InputSession::InputSession(InjectWorker& injector, const HotkeyMap* hotkeys,
                           const IGamepad* gamepad)
    : injector_(injector), hotkeys_(hotkeys), gamepad_(gamepad) {}

void InputSession::setMoveScale(double scale) {
    move_scale_ = std::clamp(scale, 0.1, 3.0);
}

bool InputSession::gamepadAvailable() const {
    return gamepad_ != nullptr && gamepad_->available();
}

void InputSession::reset() {
    pending_text_.clear();
    moves_ = buttons_ = keys_ = gamepad_axes_ = 0;
}

void InputSession::releaseAll() {
    const bool released = injector_.releaseAllAsync();
    qInfo() << "[session] totals: moves=" << moves_ << "buttons=" << buttons_
            << "keys=" << keys_ << "releaseAll=" << (released ? "queued" : "rejected");
}

void InputSession::handleMouseMove(const fennec::protocol::MouseMove& move) {
    injector_.mouseMove(scale_delta(move.dx, move_scale_),
                        scale_delta(move.dy, move_scale_));
    ++moves_;
    if (moves_ == 1 || moves_ % 100 == 0) {
        qInfo() << "[session] MOUSE_MOVE count=" << moves_ << "last=" << move.dx << move.dy;
    }
}

void InputSession::handleMouseButton(const fennec::protocol::MouseButton& button) {
    injector_.mouseButton(button.button,
                          button.action == fennec::protocol::press_action::Down);
    ++buttons_;
    qInfo() << "[session] MOUSE_BUTTON" << button.button << "action=" << button.action;
}

void InputSession::handleMouseScroll(const fennec::protocol::MouseScroll& scroll) {
    injector_.mouseScroll(scroll.dx, scroll.dy);
}

void InputSession::handleKey(const fennec::protocol::Key& key) {
    injector_.keyPress(key.code, key.action == fennec::protocol::press_action::Down, key.mods);
    ++keys_;
    if (keys_ <= 10) qInfo() << "[session] KEY code=0x" << Qt::hex << key.code;
}

void InputSession::handleText(const fennec::protocol::Text& text) {
    pending_text_.insert(pending_text_.end(), text.data.begin(), text.data.end());
    if (pending_text_.size() > 1024 * 1024) {
        qWarning() << "[session] TEXT accumulation exceeded 1MiB; dropping";
        pending_text_.clear();
        return;
    }
    if (!text.fin) return;
    const auto qtext = QString::fromUtf8(
        reinterpret_cast<const char*>(pending_text_.data()),
        static_cast<qsizetype>(pending_text_.size()));
    pending_text_.clear();
    std::u16string units(reinterpret_cast<const char16_t*>(qtext.utf16()),
                         static_cast<std::size_t>(qtext.size()));
    injector_.text(std::move(units));
    qInfo().noquote() << "[session] TEXT injected:" << qtext.size() << "chars";
}

void InputSession::handleHotkey(const fennec::protocol::Hotkey& hotkey) {
    const HotkeyPreset* preset =
        hotkeys_ == nullptr ? nullptr : hotkeys_->find(hotkey.preset_id);
    if (preset == nullptr) {
        qWarning() << "[session] HOTKEY unknown presetId=" << hotkey.preset_id
                   << "(compat: ignored)";
        return;
    }
    qInfo().noquote() << "[session] HOTKEY presetId=" << hotkey.preset_id << "→"
                      << QString::fromStdString(preset->name) << "vk=0x"
                      << QString::number(preset->vk, 16) << "mods=0x"
                      << QString::number(preset->mods, 16);
    injector_.tapKey(preset->vk, preset->mods, preset->hold_ms);
}

void InputSession::handleHotkeyKeys(const fennec::protocol::HotkeyKeys& keys) {
    std::vector<InjectWorker::HotkeyStep> steps;
    steps.reserve(keys.steps.size());
    QStringList description;
    for (const auto& step : keys.steps) {
        steps.push_back(InjectWorker::HotkeyStep{step.mods, step.vk});
        description << QStringLiteral("mods=0x%1 vk=0x%2")
                           .arg(step.mods, 2, 16, QLatin1Char('0'))
                           .arg(step.vk, 4, 16, QLatin1Char('0'));
    }
    qInfo().noquote() << "[session] HOTKEY_KEYS count=" << steps.size() << "["
                      << description.join(QStringLiteral(" → ")) << "]";
    injector_.hotkeySequence(std::move(steps), kHotkeyKeysHoldMs, kHotkeyKeysStepGapMs);
}

void InputSession::handleGamepadTap(const fennec::protocol::GamepadTap& tap) {
    qInfo() << "[session] GAMEPAD_TAP button=0x" << Qt::hex << tap.button;
    injector_.gamepadTap(tap.button, kGamepadTapHoldMs);
}

void InputSession::handleGamepadButton(const fennec::protocol::GamepadBtn& button) {
    qInfo() << "[session] GAMEPAD_BTN button=0x" << Qt::hex << button.button
            << (button.down ? "down" : "up");
    injector_.gamepadButton(button.button, button.down);
}

void InputSession::handleGamepadAxis(const fennec::protocol::GamepadAxis& axis) {
    injector_.gamepadAxis(axis.x, axis.y);
    ++gamepad_axes_;
    if (gamepad_axes_ == 1 || gamepad_axes_ % 100 == 0) {
        qInfo() << "[session] GAMEPAD_AXIS count=" << gamepad_axes_ << "x=" << axis.x
                << "y=" << axis.y;
    }
}

}  // namespace fennec::domain
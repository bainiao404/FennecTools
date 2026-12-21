#include "fennec/platform/vigem_gamepad.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <QCoreApplication>
#include <QDebug>
#include <QDir>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>
#include <cstdint>
#include <mutex>
#include <unordered_set>

namespace fennec::platform {
namespace {

constexpr std::uint32_t kErrorNone = 0x20000000;

// XUSB_REPORT from ViGEm/Common.h: USHORT wButtons; BYTE bLeftTrigger; BYTE bRightTrigger;
// SHORT sThumbLX/LY/RX/RY. Natural alignment keeps it at 12 bytes on x64.
struct XusbReport {
    std::uint16_t buttons = 0;
    std::uint8_t left_trigger = 0;
    std::uint8_t right_trigger = 0;
    std::int16_t thumb_lx = 0;
    std::int16_t thumb_ly = 0;
    std::int16_t thumb_rx = 0;
    std::int16_t thumb_ry = 0;
};
static_assert(sizeof(XusbReport) == 12, "XUSB_REPORT layout mismatch");

constexpr std::uint16_t kDpadUp = 0x0001;
constexpr std::uint16_t kDpadDown = 0x0002;
constexpr std::uint16_t kDpadLeft = 0x0004;
constexpr std::uint16_t kDpadRight = 0x0008;
constexpr std::uint16_t kStart = 0x0010;
constexpr std::uint16_t kBack = 0x0020;
constexpr std::uint16_t kLeftThumb = 0x0040;
constexpr std::uint16_t kRightThumb = 0x0080;
constexpr std::uint16_t kLeftShoulder = 0x0100;
constexpr std::uint16_t kRightShoulder = 0x0200;
constexpr std::uint16_t kA = 0x1000;
constexpr std::uint16_t kB = 0x2000;
constexpr std::uint16_t kX = 0x4000;
constexpr std::uint16_t kY = 0x8000;

// Protocol GamepadButton ids (ProtocolConsts.GamepadButton).
constexpr std::uint8_t kButtonA = 0x01;
constexpr std::uint8_t kButtonB = 0x02;
constexpr std::uint8_t kButtonX = 0x03;
constexpr std::uint8_t kButtonY = 0x04;
constexpr std::uint8_t kButtonLb = 0x05;
constexpr std::uint8_t kButtonRb = 0x06;
constexpr std::uint8_t kButtonBack = 0x07;
constexpr std::uint8_t kButtonStart = 0x08;
constexpr std::uint8_t kButtonLs = 0x09;
constexpr std::uint8_t kButtonRs = 0x0A;
constexpr std::uint8_t kButtonLt = 0x0B;
constexpr std::uint8_t kButtonRt = 0x0C;
constexpr std::uint8_t kButtonDpadUp = 0x0D;
constexpr std::uint8_t kButtonDpadDown = 0x0E;
constexpr std::uint8_t kButtonDpadLeft = 0x0F;
constexpr std::uint8_t kButtonDpadRight = 0x10;

class VigemGamepad final : public fennec::domain::IGamepad {
public:
    VigemGamepad() {
        loadLibrary();
        if (lib_ == nullptr) return;
        if (!resolveFunctions()) {
            FreeLibrary(lib_);
            lib_ = nullptr;
            return;
        }

        client_ = alloc_();
        if (client_ == nullptr) {
            qWarning() << "[vigem] vigem_alloc failed";
            return;
        }
        const auto connect = connect_(client_);
        if (connect != kErrorNone) {
            qWarning().nospace() << "[vigem] vigem_connect failed 0x"
                                 << QString::number(connect, 16);
            free_(client_);
            client_ = nullptr;
            return;
        }
        connected_ = true;

        target_ = target_alloc_();
        if (target_ == nullptr) {
            qWarning() << "[vigem] vigem_target_x360_alloc failed";
            cleanup();
            return;
        }
        const auto added = target_add_(client_, target_);
        if (added != kErrorNone) {
            qWarning().nospace() << "[vigem] vigem_target_add failed 0x"
                                 << QString::number(added, 16);
            cleanup();
            return;
        }
        attached_ = true;
        available_ = true;
        qInfo() << "[vigem] virtual Xbox 360 gamepad ready";
    }

    ~VigemGamepad() override {
        {
            std::lock_guard lock(mutex_);
            if (available_) {
                report_ = XusbReport{};
                submit();
            }
        }
        cleanup();
    }

    VigemGamepad(const VigemGamepad&) = delete;
    VigemGamepad& operator=(const VigemGamepad&) = delete;

    [[nodiscard]] bool available() const override { return available_.load(); }

    void tap(std::uint8_t button, int hold_ms) override {
        if (!available()) return;
        std::lock_guard lock(mutex_);
        setButton(button, true);
        submit();
        const int hold = std::clamp(hold_ms, 10, 200);
        std::this_thread::sleep_for(std::chrono::milliseconds(hold));
        setButton(button, false);
        submit();
        // A GAMEPAD_BTN hold on the same button must survive the tap's release.
        if (held_.contains(button)) {
            setButton(button, true);
            submit();
        }
    }

    void button(std::uint8_t button, bool down) override {
        if (!available()) return;
        std::lock_guard lock(mutex_);
        setButton(button, down);
        if (down) {
            held_.insert(button);
        } else {
            held_.erase(button);
        }
        submit();
    }

    void axis(std::int16_t x, std::int16_t y) override {
        if (!available()) return;
        std::lock_guard lock(mutex_);
        report_.thumb_lx = x;
        report_.thumb_ly = y;
        axis_x_ = x;
        axis_y_ = y;
        submit();
    }

    void releaseAll() override {
        if (!available()) return;
        std::lock_guard lock(mutex_);
        report_ = XusbReport{};
        held_.clear();
        axis_x_ = axis_y_ = 0;
        submit();
    }

private:
    using AllocFn = void* (*)();
    using ConnectFn = std::int32_t (*)(void*);
    using DisconnectFn = void (*)(void*);
    using FreeFn = void (*)(void*);
    using TargetAllocFn = void* (*)();
    using TargetFreeFn = void (*)(void*);
    using TargetAddFn = std::int32_t (*)(void*, void*);
    using TargetRemoveFn = std::int32_t (*)(void*, void*);
    using X360UpdateFn = std::int32_t (*)(void*, void*, XusbReport);

    void loadLibrary() {
        const QString local = QDir(QCoreApplication::applicationDirPath())
                                  .filePath(QStringLiteral("ViGEmClient.dll"));
        lib_ = LoadLibraryW(reinterpret_cast<LPCWSTR>(local.utf16()));
        if (lib_ == nullptr) {
            lib_ = LoadLibraryW(L"ViGEmClient.dll");
        }
        if (lib_ == nullptr) {
            qInfo() << "[vigem] ViGEmClient.dll not found; gamepad disabled";
        }
    }

    bool resolveFunctions() {
        alloc_ = reinterpret_cast<AllocFn>(GetProcAddress(lib_, "vigem_alloc"));
        connect_ = reinterpret_cast<ConnectFn>(GetProcAddress(lib_, "vigem_connect"));
        disconnect_ =
            reinterpret_cast<DisconnectFn>(GetProcAddress(lib_, "vigem_disconnect"));
        free_ = reinterpret_cast<FreeFn>(GetProcAddress(lib_, "vigem_free"));
        target_alloc_ =
            reinterpret_cast<TargetAllocFn>(GetProcAddress(lib_, "vigem_target_x360_alloc"));
        target_free_ =
            reinterpret_cast<TargetFreeFn>(GetProcAddress(lib_, "vigem_target_free"));
        target_add_ = reinterpret_cast<TargetAddFn>(GetProcAddress(lib_, "vigem_target_add"));
        target_remove_ =
            reinterpret_cast<TargetRemoveFn>(GetProcAddress(lib_, "vigem_target_remove"));
        update_ =
            reinterpret_cast<X360UpdateFn>(GetProcAddress(lib_, "vigem_target_x360_update"));
        const bool ok = alloc_ && connect_ && disconnect_ && free_ && target_alloc_ &&
                        target_free_ && target_add_ && target_remove_ && update_;
        if (!ok) {
            qWarning() << "[vigem] ViGEmClient.dll export mismatch; gamepad disabled";
        }
        return ok;
    }

    void cleanup() {
        if (target_ != nullptr) {
            if (attached_) target_remove_(client_, target_);
            target_free_(target_);
            target_ = nullptr;
            attached_ = false;
        }
        if (client_ != nullptr) {
            if (connected_) disconnect_(client_);
            free_(client_);
            client_ = nullptr;
            connected_ = false;
        }
        if (lib_ != nullptr) {
            FreeLibrary(lib_);
            lib_ = nullptr;
        }
        available_ = false;
    }

    void setButton(std::uint8_t button, bool pressed) {
        switch (button) {
            case kButtonA: setBit(kA, pressed); break;
            case kButtonB: setBit(kB, pressed); break;
            case kButtonX: setBit(kX, pressed); break;
            case kButtonY: setBit(kY, pressed); break;
            case kButtonLb: setBit(kLeftShoulder, pressed); break;
            case kButtonRb: setBit(kRightShoulder, pressed); break;
            case kButtonBack: setBit(kBack, pressed); break;
            case kButtonStart: setBit(kStart, pressed); break;
            case kButtonLs: setBit(kLeftThumb, pressed); break;
            case kButtonRs: setBit(kRightThumb, pressed); break;
            case kButtonLt: report_.left_trigger = pressed ? 0xFF : 0x00; break;
            case kButtonRt: report_.right_trigger = pressed ? 0xFF : 0x00; break;
            case kButtonDpadUp: setBit(kDpadUp, pressed); break;
            case kButtonDpadDown: setBit(kDpadDown, pressed); break;
            case kButtonDpadLeft: setBit(kDpadLeft, pressed); break;
            case kButtonDpadRight: setBit(kDpadRight, pressed); break;
            default:
                qWarning() << "[vigem] unknown button" << button;
                break;
        }
    }

    void setBit(std::uint16_t bit, bool pressed) {
        if (pressed) {
            report_.buttons |= bit;
        } else {
            report_.buttons &= static_cast<std::uint16_t>(~bit);
        }
    }

    void submit() {
        if (!available_.load()) return;
        const auto error = update_(client_, target_, report_);
        if (error != kErrorNone && error != last_error_) {
            qWarning().nospace() << "[vigem] update failed 0x" << QString::number(error, 16);
            last_error_ = error;
        }
    }

    HMODULE lib_ = nullptr;
    void* client_ = nullptr;
    void* target_ = nullptr;
    bool connected_ = false;
    bool attached_ = false;
    std::atomic<bool> available_{false};

    AllocFn alloc_ = nullptr;
    ConnectFn connect_ = nullptr;
    DisconnectFn disconnect_ = nullptr;
    FreeFn free_ = nullptr;
    TargetAllocFn target_alloc_ = nullptr;
    TargetFreeFn target_free_ = nullptr;
    TargetAddFn target_add_ = nullptr;
    TargetRemoveFn target_remove_ = nullptr;
    X360UpdateFn update_ = nullptr;

    std::mutex mutex_;
    XusbReport report_;
    std::unordered_set<std::uint8_t> held_;
    std::int16_t axis_x_ = 0;
    std::int16_t axis_y_ = 0;
    std::int32_t last_error_ = 0;
};

}  // namespace

std::unique_ptr<fennec::domain::IGamepad> create_vigem_gamepad() {
    return std::make_unique<VigemGamepad>();
}

}  // namespace fennec::platform
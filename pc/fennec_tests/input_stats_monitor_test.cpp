#include "doctest/doctest.h"

#include <QString>
#include <QThread>

#include <algorithm>
#include <atomic>
#include <thread>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "fennec/platform/input_stats_monitor.h"

using fennec::platform::InputStatsMonitor;

TEST_CASE("input stats monitor: dedicated hook thread lifecycle") {
    InputStatsMonitor monitor;
    QString error;
    const bool started = monitor.start(&error);
    if (!started) {
        MESSAGE("input hooks unavailable in this session: " << error.toStdString());
        return;
    }
    CHECK(monitor.running());

    // These are GUI-thread calls while the hook thread owns the callbacks.
    monitor.set_enabled(false);
    monitor.set_enabled(true);
    monitor.set_include_injected(false);
    monitor.set_detailed_enabled(false);
    monitor.set_detailed_enabled(true);
    monitor.sample_pointer_cell();
    monitor.set_enabled(false);
    static_cast<void>(monitor.take_delta());

    InputStatsMonitor second;
    QString second_error;
    CHECK_FALSE(second.start(&second_error));
    CHECK_FALSE(second_error.isEmpty());

    monitor.stop();
    CHECK_FALSE(monitor.running());

    // A stopped monitor can be restarted; the old hook thread must be gone.
    REQUIRE(monitor.start(&error));
    CHECK(monitor.running());
    monitor.stop();
    CHECK_FALSE(monitor.running());
}

TEST_CASE("input stats monitor: worker counts while caller blocks") {
    InputStatsMonitor monitor;
    QString error;
    if (!monitor.start(&error)) {
        MESSAGE("input hooks unavailable in this session: " << error.toStdString());
        return;
    }
    monitor.set_enabled(true);
    monitor.set_detailed_enabled(false);
    monitor.set_include_injected(true);

    POINT original = {};
    if (!GetCursorPos(&original)) {
        monitor.stop();
        return;
    }
    const int safe_x = std::min(300, GetSystemMetrics(SM_CXSCREEN) / 2);
    const int safe_y = std::min(300, GetSystemMetrics(SM_CYSCREEN) / 2);
    if (!SetCursorPos(safe_x, safe_y)) {
        monitor.stop();
        return;
    }
    const auto send_move = [](LONG dx) {
        INPUT input = {};
        input.type = INPUT_MOUSE;
        input.mi.dx = dx;
        input.mi.dy = 0;
        input.mi.dwFlags = MOUSEEVENTF_MOVE;
        return SendInput(1, &input, sizeof(input)) == 1;
    };
    if (!send_move(1)) {
        SetCursorPos(original.x, original.y);
        monitor.stop();
        MESSAGE("SendInput unavailable in this session");
        return;
    }
    QThread::msleep(80);
    static_cast<void>(monitor.take_delta());

    std::atomic<bool> helper_done{false};
    std::atomic<quint64> moved{0};
    std::thread helper([&]() {
        QThread::msleep(100);
        for (int i = 0; i < 4; ++i) {
            send_move(1);
            QThread::msleep(30);
        }
        QThread::msleep(100);
        const auto delta = monitor.take_delta();
        moved.store(delta.mouse_move_px);
        helper_done.store(true);
    });

    // Simulate a blocked GUI thread. The hook callback must not depend on it.
    QThread::msleep(1500);
    const bool done_before_release = helper_done.load();
    helper.join();

    CHECK(done_before_release);
    CHECK(moved.load() >= 1);
    SetCursorPos(original.x, original.y);
    monitor.stop();
}

TEST_CASE("input stats monitor: stop is idempotent") {
    InputStatsMonitor monitor;
    monitor.stop();
    CHECK_FALSE(monitor.running());
    QString error;
    if (!monitor.start(&error)) {
        MESSAGE("input hooks unavailable in this session: " << error.toStdString());
        return;
    }
    monitor.stop();
    monitor.stop();
    CHECK_FALSE(monitor.running());
}
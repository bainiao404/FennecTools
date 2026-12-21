// FennecTools — CLI and hardware probes.
// Wired: --version, --selftest (protocol vectors), --ping (RFCOMM handshake + RTT),
// --session, and the platform probes listed by --help.
#include <QBluetoothAddress>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QThread>
#include <QTimer>

#include <windows.h>
#include <xinput.h>
#include <objbase.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "fennec/domain/config/app_paths.h"
#include "fennec/domain/config/hotkey_map.h"
#include "fennec/domain/core_executor.h"
#include "fennec/domain/inject_worker.h"
#include "fennec/domain/session.h"
#include "fennec/host/connection/link_runner.h"
#include "fennec/platform/audio_capture.h"
#include "fennec/platform/audio_decode.h"
#include "fennec/platform/audio_endpoints.h"
#include "fennec/platform/audio_mic.h"
#include "fennec/platform/audio_probe.h"
#include "fennec/platform/audio_route.h"
#include "fennec/platform/desktop_monitor.h"
#include "fennec/platform/input_stats_monitor.h"
#include "fennec/platform/input_probe.h"
#include "fennec/platform/taskbar_probe.h"
#include "fennec/platform/windows_clipboard.h"
#include "fennec/platform/windows_clipboard_port.h"
#include "fennec/platform/vigem_gamepad.h"
#include "fennec/platform/windows_input_injector.h"
#include "fennec/protocol/codec.h"
#include "fennec/protocol/constants.h"
#include "fennec/transport/frame_writer.h"
#include "fennec/transport/rfcomm_transport.h"

#ifndef FENNEC_APP_VERSION
#error "FENNEC_APP_VERSION must be provided by CMake (repository-root VERSION)"
#endif

namespace {

using Bytes = std::vector<std::uint8_t>;
using fennec::protocol::Message;
using fennec::protocol::ParsedFrame;

constexpr std::uint32_t kBaseCaps =
    fennec::protocol::caps::TextInject | fennec::protocol::caps::Clipboard |
    fennec::protocol::caps::Macros | fennec::protocol::caps::Consumer |
    fennec::protocol::caps::CustomKeys | fennec::protocol::caps::Attachment |
    fennec::protocol::caps::Taskbar | fennec::protocol::caps::ClipboardImage |
    fennec::protocol::caps::ClipboardPaste | fennec::protocol::caps::Folder |
    fennec::protocol::caps::Lan | fennec::protocol::caps::Chat | fennec::protocol::caps::Tiles;

QString find_vectors(const QString& explicit_path) {
    QStringList candidates;
    if (!explicit_path.isEmpty()) candidates << explicit_path;

    auto add_tree = [&candidates](const QDir& start) {
        QDir dir = start;
        for (int depth = 0; depth < 8; ++depth) {
            candidates << dir.filePath(QStringLiteral("docs/protocol/test-vectors.json"));
            if (!dir.cdUp()) break;
        }
    };
    add_tree(QDir::current());
    add_tree(QDir(QCoreApplication::applicationDirPath()));

    for (const auto& candidate : candidates) {
        if (QFile::exists(candidate)) return candidate;
    }
    return {};
}

int run_selftest(const QString& explicit_path) {
    const auto path = find_vectors(explicit_path);
    if (path.isEmpty()) {
        std::fprintf(stderr, "selftest: docs/protocol/test-vectors.json not found\n");
        return 2;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        std::fprintf(stderr, "selftest: cannot open %s\n", path.toUtf8().constData());
        return 2;
    }
    QJsonParseError parse_error{};
    const auto doc = QJsonDocument::fromJson(file.readAll(), &parse_error);
    if (parse_error.error != QJsonParseError::NoError || !doc.isObject()) {
        std::fprintf(stderr, "selftest: JSON parse error: %s\n",
                     parse_error.errorString().toUtf8().constData());
        return 2;
    }

    const auto vectors = doc.object().value(QStringLiteral("vectors")).toArray();
    if (vectors.isEmpty()) {
        std::fprintf(stderr, "selftest: vectors array is empty\n");
        return 2;
    }

    int failed = 0;
    for (const QJsonValue value : vectors) {
        const auto obj = value.toObject();
        const auto name = obj.value(QStringLiteral("name")).toString().toStdString();
        const auto raw = QByteArray::fromHex(
            obj.value(QStringLiteral("hex")).toString().toLatin1());
        const Bytes bytes(reinterpret_cast<const std::uint8_t*>(raw.constData()),
                          reinterpret_cast<const std::uint8_t*>(raw.constData()) + raw.size());

        const auto frame = fennec::protocol::decode(bytes);
        if (!frame.ok()) {
            std::printf("FAIL %-32s decode: %s\n", name.c_str(), frame.error().c_str());
            ++failed;
            continue;
        }
        const auto encoded = fennec::protocol::encode(frame.value().message, frame.value().seq);
        if (!encoded.ok()) {
            std::printf("FAIL %-32s encode: %s\n", name.c_str(), encoded.error().c_str());
            ++failed;
            continue;
        }
        if (encoded.value() != bytes) {
            std::printf("FAIL %-32s re-encode mismatch\n", name.c_str());
            ++failed;
        }
    }

    std::printf("selftest: %d vectors, %d failed (%s)\n", static_cast<int>(vectors.size()),
                failed, failed == 0 ? "PASS" : "FAIL");
    return failed == 0 ? 0 : 1;
}

void print_version() {
    std::printf("FennecTools %s (Qt %s, protocol v%u)\n", FENNEC_APP_VERSION, qVersion(),
                static_cast<unsigned>(fennec::protocol::kProtocolVersion));
}

bool wait_until(const std::function<bool()>& predicate, int timeout_ms) {
    QElapsedTimer timer;
    timer.start();
    while (!predicate() && timer.elapsed() < timeout_ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
    return predicate();
}

void pump_events(int ms) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
}

void print_endpoints(const QList<fennec::platform::AudioEndpointInfo>& endpoints, const char* label) {
    std::printf("%s (%d):\n", label, static_cast<int>(endpoints.size()));
    for (const auto& endpoint : endpoints) {
        std::printf("  %s [%s] %s\n      id=%s\n", endpoint.is_default ? "*" : " ",
                    endpoint.suspected_virtual ? "virtual" : "physical",
                    endpoint.displayName().toUtf8().constData(),
                    endpoint.id.toUtf8().constData());
    }
}

int run_decode_probe(const QString& frames_path, const QString& asc_hex, int sample_rate,
                     int channels, const QString& render_name, const QString& capture_name) {
    const auto result = fennec::platform::run_audio_decode_a2(
        frames_path, asc_hex, sample_rate, channels, render_name, capture_name);
    if (!result.ok) {
        std::printf("A2 FAIL: %s\n", result.error.toUtf8().constData());
        return 1;
    }
    std::printf(
        "A2: decoded=%d frames/%lld samples rms=%.1f; rendered=%.2fs; captured=%lld frames "
        "rms=%.1f; render=%s capture=%s\n",
        result.decoded_frames, static_cast<long long>(result.decoded_samples),
        result.decoded_rms, result.render_seconds, static_cast<long long>(result.captured_frames),
        result.captured_rms, result.render_endpoint.toUtf8().constData(),
        result.capture_endpoint.toUtf8().constData());
    std::printf("A2 PASS (decoded_rms=%s captured_rms=%s)\n",
                result.decoded_rms > 100.0 ? "OK" : "SILENT",
                result.captured_rms > 100.0 ? "OK" : "SILENT");
    return 0;
}

int run_route_probe(const QString& set_target, bool restore, bool keep,
                    const QString& state_path) {
    const auto renders = fennec::platform::listRenderEndpoints();
    const auto captures = fennec::platform::listCaptureEndpoints();
    print_endpoints(renders, "render endpoints");
    print_endpoints(captures, "capture endpoints");
    const auto current = fennec::platform::defaultRenderEndpointId();
    std::printf("default render = %s\n", current.toUtf8().constData());

    fennec::platform::AudioOutputRouter router(state_path);
    if (restore) {
        QString error;
        const bool ok = router.recoverStale(&error);
        std::printf("route restore: %s%s\n", ok ? "PASS" : "FAIL",
                    error.isEmpty() ? "" : (" — " + error).toUtf8().constData());
        return ok ? 0 : 1;
    }
    if (set_target.isEmpty()) return 0;

    QString target_id;
    for (const auto& endpoint : renders) {
        if (endpoint.id.compare(set_target, Qt::CaseInsensitive) == 0) {
            target_id = endpoint.id;
            break;
        }
    }
    if (target_id.isEmpty()) {
        for (const auto& endpoint : renders) {
            if (endpoint.displayName().contains(set_target, Qt::CaseInsensitive) ||
                endpoint.friendly_name.contains(set_target, Qt::CaseInsensitive)) {
                target_id = endpoint.id;
                std::printf("route target: %s\n", endpoint.displayName().toUtf8().constData());
                break;
            }
        }
    }
    if (target_id.isEmpty()) {
        std::printf("route: no render endpoint matches '%s'\n", set_target.toUtf8().constData());
        return 2;
    }

    QString error;
    const bool applied = router.apply(target_id, &error);
    std::printf("route apply: %s%s\n", applied ? "PASS" : "FAIL",
                error.isEmpty() ? "" : (" — " + error).toUtf8().constData());
    const auto after = fennec::platform::defaultRenderEndpointId();
    std::printf("default after apply = %s (target=%s)\n", after.toUtf8().constData(),
                target_id.toUtf8().constData());
    if (!applied) {
        if (!keep) router.restore(nullptr);
        return 1;
    }
    if (!keep) {
        QString restore_error;
        const bool restored = router.restore(&restore_error);
        const auto back = fennec::platform::defaultRenderEndpointId();
        std::printf("route restore: %s%s; default now = %s\n", restored ? "PASS" : "FAIL",
                    restore_error.isEmpty() ? ""
                                            : (" — " + restore_error).toUtf8().constData(),
                    back.toUtf8().constData());
        return restored ? 0 : 1;
    }
    std::printf("route kept applied; state=%s\n", state_path.toUtf8().constData());
    return 0;
}

int run_mirror_probe(int seconds, int bitrate_kbps, bool driver = false,
                     const QString& virtual_name = {}) {
    QString endpoint_id;
    std::unique_ptr<fennec::platform::AudioOutputRouter> router;
    if (driver) {
        const auto endpoints = fennec::platform::listRenderEndpoints();
        const fennec::platform::AudioEndpointInfo* selected = nullptr;
        for (const auto& endpoint : endpoints) {
            if (virtual_name.isEmpty()) break;
            if (endpoint.id.compare(virtual_name, Qt::CaseInsensitive) == 0 ||
                endpoint.friendly_name.contains(virtual_name, Qt::CaseInsensitive) ||
                endpoint.interface_name.contains(virtual_name, Qt::CaseInsensitive)) {
                selected = &endpoint;
                break;
            }
        }
        if (selected == nullptr) {
            for (const auto& endpoint : endpoints) {
                if (endpoint.suspected_virtual) {
                    selected = &endpoint;
                    break;
                }
            }
        }
        if (selected == nullptr) {
            std::printf("mirror FAIL: no virtual render endpoint\n");
            return 1;
        }
        router = std::make_unique<fennec::platform::AudioOutputRouter>(
            QStringLiteral("out/audio/mirror-route-state.json"));
        QString route_error;
        if (!router->apply(selected->id, &route_error)) {
            std::printf("mirror FAIL: route apply: %s\n", route_error.toUtf8().constData());
            return 1;
        }
        endpoint_id = selected->id;
        std::printf("mirror: driver mode → %s\n", selected->displayName().toUtf8().constData());
    }

    fennec::platform::AudioCaptureEngine engine;
    QString error;
    const bool started = endpoint_id.isEmpty() ? engine.start(bitrate_kbps, &error)
                                               : engine.startAt(bitrate_kbps, endpoint_id, &error);
    if (!started) {
        std::printf("mirror FAIL: %s\n", error.toUtf8().constData());
        if (router) router->restore(nullptr);
        return 1;
    }
    const auto info = engine.format();
    const double expected_fps = static_cast<double>(info.sample_rate) / 1024.0;
    std::printf("mirror: %d Hz %d ch %d kbps asc=%s expected %.2f fps\n", info.sample_rate,
                info.channels, info.bitrate_kbps, info.asc.toHex().constData(), expected_fps);

    QElapsedTimer clock;
    clock.start();
    const qint64 duration_ns = static_cast<qint64>(seconds) * 1'000'000'000LL;
    const qint64 frame_ns = 1024LL * 1'000'000'000LL / info.sample_rate;
    qint64 next_due = 0;
    qint64 frames = 0;
    qint64 bytes = 0;
    while (clock.nsecsElapsed() < duration_ns) {
        const auto aac = engine.encodeFrame();
        if (!aac.empty()) {
            ++frames;
            bytes += static_cast<qint64>(aac.size());
        }
        const qint64 now = clock.nsecsElapsed();
        next_due += frame_ns;
        if (now - next_due > frame_ns * 3) next_due = now;
        while (clock.nsecsElapsed() < duration_ns) {
            const qint64 remaining = next_due - clock.nsecsElapsed();
            if (remaining <= 0) break;
            const int ms = static_cast<int>(std::clamp<qint64>(remaining / 1'000'000LL, 1, 5));
            QThread::msleep(static_cast<unsigned long>(ms));
        }
    }
    const double elapsed = static_cast<double>(clock.nsecsElapsed()) / 1e9;
    const double fps = elapsed > 0.0 ? static_cast<double>(frames) / elapsed : 0.0;
    std::printf("mirror: frames=%lld bytes=%lld fps=%.2f droppedSamples=%llu "
                "underrunSamples=%llu elapsed=%.2fs\n",
                static_cast<long long>(frames), static_cast<long long>(bytes), fps,
                static_cast<unsigned long long>(engine.dropped_samples()),
                static_cast<unsigned long long>(engine.underrun_samples()), elapsed);
    const bool ok = expected_fps > 0.0 &&
                    std::abs(fps - expected_fps) / expected_fps <= 0.05;
    std::printf("mirror %s\n", ok ? "PASS" : "FAIL");
    if (router) {
        QString route_error;
        const bool restored = router->restore(&route_error);
        std::printf("mirror: route restore %s%s\n", restored ? "PASS" : "FAIL",
                    route_error.isEmpty() ? ""
                                          : (" — " + route_error).toUtf8().constData());
        if (!restored) return 1;
    }
    return ok ? 0 : 1;
}

int run_mic_level_probe(const QString& capture_name, int seconds) {
    QString endpoint_id = capture_name;
    if (endpoint_id.isEmpty() || endpoint_id.compare(QStringLiteral("auto"),
                                                     Qt::CaseInsensitive) == 0) {
        const auto captures = fennec::platform::listCaptureEndpoints();
        for (const auto& endpoint : captures) {
            if (endpoint.suspected_virtual) {
                endpoint_id = endpoint.id;
                break;
            }
        }
    }
    if (endpoint_id.isEmpty()) {
        std::printf("mic-level FAIL: no capture endpoint\n");
        return 1;
    }
    double rms = 0.0;
    std::int64_t frames = 0;
    QString error;
    if (!fennec::platform::measureCaptureLevel(endpoint_id, seconds, &rms, &frames, &error)) {
        std::printf("mic-level FAIL: %s\n", error.toUtf8().constData());
        return 1;
    }
    std::printf("mic-level: endpoint=%s frames=%lld rms=%.1f\n",
                endpoint_id.toUtf8().constData(), static_cast<long long>(frames), rms);
    return frames > 0 ? 0 : 1;
}

int run_audio_probe(int seconds, const QString& out_dir) {
    const auto result = fennec::platform::run_audio_a0(seconds, out_dir);
    if (!result.ok) {
        std::printf("A0 FAIL: %s\n", result.error.toUtf8().constData());
        return 1;
    }
    const double expected_fps = static_cast<double>(result.sample_rate) / 1024.0;
    const double actual_fps = static_cast<double>(result.aac_frames) / static_cast<double>(seconds);
    const bool frame_ok = expected_fps > 0.0 &&
                          std::abs(actual_fps - expected_fps) / expected_fps <= 0.05;
    const bool asc_ok = result.asc.size() == 2;
    std::printf(
        "A0: rate=%d ch=%d mixTag=0x%04X captured=%lld frames pcm=%lld B "
        "aac=%d frames/%lld B asc=%s fps=%.2f (expected %.2f) wall=%.2fs cpu=%.2fs (%.1f%%)\n",
        result.sample_rate, result.channels, result.mix_format_tag,
        static_cast<long long>(result.captured_frames), static_cast<long long>(result.pcm_bytes),
        result.aac_frames, static_cast<long long>(result.aac_bytes),
        result.asc.toHex().constData(), actual_fps, expected_fps, result.wall_seconds,
        result.cpu_seconds, result.cpu_percent);
    std::printf("A0 %s (frame_rate=%s asc=%s)\n",
                frame_ok && asc_ok ? "PASS" : "FAIL", frame_ok ? "OK" : "OUT_OF_RANGE",
                asc_ok ? "OK" : "BAD");
    return frame_ok && asc_ok ? 0 : 1;
}

int run_clipboard_probe(int seconds, const QString& set_text, const QString& set_png,
                        const QString& out_dir) {
    fennec::platform::WindowsClipboard clipboard;
    auto print_snapshot = [](const char* label, const fennec::platform::ClipboardSnapshot& snapshot) {
        if (snapshot.kind == fennec::platform::ClipboardSnapshot::Kind::Text) {
            std::printf("[clip] %s: text len=%d\n", label,
                        static_cast<int>(snapshot.text.size()));
        } else if (snapshot.kind == fennec::platform::ClipboardSnapshot::Kind::Image) {
            std::printf("[clip] %s: image %dx%d png=%d bytes\n", label, snapshot.width,
                        snapshot.height, static_cast<int>(snapshot.png.size()));
        } else {
            std::printf("[clip] %s: empty\n", label);
        }
    };
    int image_index = 0;
    QObject::connect(&clipboard, &fennec::platform::WindowsClipboard::contentChanged, &clipboard,
                     [&](fennec::platform::ClipboardSnapshot snapshot) {
                         if (snapshot.kind == fennec::platform::ClipboardSnapshot::Kind::Text) {
                             std::printf("[clip] text len=%d\n",
                                         static_cast<int>(snapshot.text.size()));
                         } else if (snapshot.kind ==
                                    fennec::platform::ClipboardSnapshot::Kind::Image) {
                             std::printf("[clip] image %dx%d png=%d bytes\n", snapshot.width,
                                         snapshot.height, static_cast<int>(snapshot.png.size()));
                             if (!out_dir.isEmpty()) {
                                 QDir().mkpath(out_dir);
                                 const auto path =
                                     QDir(out_dir).filePath(QStringLiteral("clip-%1.png")
                                                                .arg(image_index++));
                                 QFile file(path);
                                 if (file.open(QIODevice::WriteOnly)) file.write(snapshot.png);
                             }
                         } else {
                             std::printf("[clip] empty\n");
                         }
                     });

    QString error;
    clipboard.startMonitoring(&error);
    std::printf("clipboard monitor: %s%s\n", clipboard.monitorMode().toUtf8().constData(),
                error.isEmpty() ? "" : " (fallback)");
    if (!error.isEmpty()) std::printf("clipboard: %s\n", error.toUtf8().constData());
    print_snapshot("initial", clipboard.readContent());

    if (!set_text.isEmpty()) {
        std::printf("clipboard setText: %s\n",
                    clipboard.setText(set_text) ? "PASS" : "FAIL");
    }
    if (!set_png.isEmpty()) {
        QFile file(set_png);
        if (!file.open(QIODevice::ReadOnly)) {
            std::printf("clipboard setPng: cannot open %s\n", set_png.toUtf8().constData());
        } else {
            std::printf("clipboard setPng: %s\n",
                        clipboard.setImagePng(file.readAll()) ? "PASS" : "FAIL");
        }
    }
    if (!set_text.isEmpty() || !set_png.isEmpty()) {
        print_snapshot("after-set", clipboard.readContent());
    }

    std::printf("clipboard probe: running %d s\n", seconds);
    QTimer::singleShot(seconds * 1000, QCoreApplication::instance(),
                       []() { QCoreApplication::quit(); });
    QCoreApplication::exec();
    clipboard.stopMonitoring();
    return 0;
}

int run_taskbar_probe(const QString& out_dir, int icon_size) {
    const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(hr)) {
        std::fprintf(stderr, "taskbar: CoInitializeEx failed 0x%08lX\n",
                     static_cast<unsigned long>(hr));
        return 1;
    }

    const auto windows = fennec::platform::enumerateTaskbarWindows();
    std::printf("taskbar windows: %d\n", static_cast<int>(windows.size()));
    int index = 0;
    for (const auto& window : windows) {
        std::printf("  [win] hwnd=0x%llX state-unknown title='%s' exe='%s' aumid='%s'\n",
                    static_cast<unsigned long long>(window.hwnd),
                    window.title.toUtf8().constData(), window.exe_path.toUtf8().constData(),
                    window.aumid.toUtf8().constData());
        const auto png = fennec::platform::shellIconPng(window.identity, icon_size);
        std::printf("        icon=%d bytes\n", static_cast<int>(png.size()));
        if (!png.isEmpty() && !out_dir.isEmpty()) {
            QDir().mkpath(out_dir);
            QFile file(QDir(out_dir).filePath(QStringLiteral("win-%1.png").arg(index)));
            if (file.open(QIODevice::WriteOnly)) file.write(png);
        }
        ++index;
    }

    const auto pins = fennec::platform::enumeratePinnedItems();
    std::printf("taskbar pinned: %d\n", static_cast<int>(pins.size()));
    for (const auto& pin : pins) {
        std::printf("  [pin] title='%s' target='%s'\n", pin.title.toUtf8().constData(),
                    pin.target_path.toUtf8().constData());
        const auto png = fennec::platform::shellIconPng(pin.identity, icon_size);
        std::printf("        icon=%d bytes\n", static_cast<int>(png.size()));
        if (!png.isEmpty() && !out_dir.isEmpty()) {
            QDir().mkpath(out_dir);
            QFile file(QDir(out_dir).filePath(QStringLiteral("pin-%1.png").arg(index)));
            if (file.open(QIODevice::WriteOnly)) file.write(png);
        }
        ++index;
    }

    CoUninitialize();
    return 0;
}

bool send_control(fennec::transport::FrameWriter& writer, const fennec::protocol::Message& message,
                  const char* label) {
    const auto status = writer.send(message, fennec::transport::Lane::Control);
    if (status != fennec::transport::SendStatus::Queued) {
        std::fprintf(stderr, "send %s failed: status=%d\n", label,
                     static_cast<int>(status));
        return false;
    }
    return true;
}

bool wait_writer_idle(fennec::transport::FrameWriter& writer, int timeout_ms) {
    QElapsedTimer timer;
    timer.start();
    while (!writer.isIdle() && timer.elapsed() < timeout_ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
    return writer.isIdle();
}

void print_writer_stats(const fennec::transport::FrameWriterStats& stats) {
    const auto& control = stats.lanes[static_cast<int>(fennec::transport::Lane::Control)];
    const auto& bulk = stats.lanes[static_cast<int>(fennec::transport::Lane::Bulk)];
    std::printf(
        "tx stats: control=%llu frames/%llu B bulk=%llu frames/%llu B dropped=%llu "
        "backpressure=%llu busy=%llu writeErrors=%llu timeouts=%llu credit=%d\n",
        static_cast<unsigned long long>(control.sent_frames),
        static_cast<unsigned long long>(control.sent_bytes),
        static_cast<unsigned long long>(bulk.sent_frames),
        static_cast<unsigned long long>(bulk.sent_bytes),
        static_cast<unsigned long long>(control.dropped_frames + bulk.dropped_frames),
        static_cast<unsigned long long>(stats.backpressure_events),
        static_cast<unsigned long long>(stats.busy_events),
        static_cast<unsigned long long>(stats.write_errors),
        static_cast<unsigned long long>(stats.write_timeouts), stats.bulk_credit);
}

int run_session(const QString& device_name, const QString& address_text, int seconds,
                double move_scale, const QString& config_dir_arg, int max_retries) {
    auto injector = fennec::platform::create_windows_input_injector();
    auto gamepad = fennec::platform::create_vigem_gamepad();
    std::printf("gamepad: %s\n", gamepad->available() ? "ViGEm ready" : "unavailable");

    fennec::domain::CoreExecutor core;
    core.start();

    QString config_error;
    const QString config_dir = fennec::domain::resolveConfigDir(config_dir_arg, &config_error);
    if (!config_error.isEmpty()) {
        std::fprintf(stderr, "session: %s\n", config_error.toUtf8().constData());
    }
    fennec::domain::importLegacyConfigFile(config_dir, QStringLiteral("hotkeys.json"));
    QString hotkey_error;
    auto hotkeys = fennec::domain::HotkeyMap::loadOrCreate(
        QDir(config_dir).filePath(QStringLiteral("hotkeys.json")), &hotkey_error);
    if (!hotkey_error.isEmpty()) {
        std::fprintf(stderr, "session: hotkeys fallback to defaults: %s\n",
                     hotkey_error.toUtf8().constData());
    }
    std::printf("config: dir=%s hotkeys=%d\n", config_dir.toUtf8().constData(),
                static_cast<int>(hotkeys.size()));

    fennec::domain::InjectWorker injection(*injector, gamepad.get());
    injection.start();

    auto clipboard_port = fennec::platform::create_windows_clipboard_port();
    clipboard_port->setReadyCallback([](bool ok, std::string error) {
        if (!ok) {
            std::fprintf(stderr, "session: clipboard unavailable: %s\n", error.c_str());
        }
    });
    clipboard_port->start();

    fennec::host::LinkRunner runner(core, injection, hotkeys, clipboard_port.get(), nullptr,
                                gamepad.get());
    fennec::host::LinkConfig config;
    config.device_name = device_name;
    config.address = address_text;
    config.max_retries = max_retries;
    config.move_scale = move_scale;
    runner.setConfig(config);

    std::atomic<bool> shutdown_requested{false};
    bool exec_started = false;
    bool had_error = false;
    QString end_reason;

    auto cleanup = [&]() {
        runner.stop();
        core.stop();
        injection.stop();
        clipboard_port->stop();

        print_writer_stats(runner.stats().writer_stats);
        const auto inject_stats = injection.stats();
        std::printf(
            "inject stats: posted=%llu executed=%llu dropped=%llu tapGap=%llu (%llu ms) "
            "releaseAll=%llu textChunks=%llu tapKeys=%llu hotkeySteps=%llu "
            "gamepadTap=%llu gamepadBtn=%llu gamepadAxis=%llu maxQueue=%llu\n",
            static_cast<unsigned long long>(inject_stats.posted),
            static_cast<unsigned long long>(inject_stats.executed),
            static_cast<unsigned long long>(inject_stats.dropped),
            static_cast<unsigned long long>(inject_stats.tap_gap_delays),
            static_cast<unsigned long long>(inject_stats.tap_gap_ms_total),
            static_cast<unsigned long long>(inject_stats.release_all),
            static_cast<unsigned long long>(inject_stats.text_chunks),
            static_cast<unsigned long long>(inject_stats.tap_keys),
            static_cast<unsigned long long>(inject_stats.hotkey_steps),
            static_cast<unsigned long long>(inject_stats.gamepad_taps),
            static_cast<unsigned long long>(inject_stats.gamepad_buttons),
            static_cast<unsigned long long>(inject_stats.gamepad_axis),
            static_cast<unsigned long long>(inject_stats.max_depth));
        const auto link_stats = runner.stats();
        std::printf("link stats: attempts=%d reconnects=%d lastDelay=%dms\n",
                    link_stats.attempts, link_stats.reconnects, link_stats.last_delay_ms);
    };

    auto request_shutdown = [&](const QString& reason) {
        bool expected = false;
        if (!shutdown_requested.compare_exchange_strong(expected, true)) return;
        end_reason = reason;
        if (!exec_started) return;
        cleanup();
        QCoreApplication::quit();
    };

    QObject::connect(&runner, &fennec::host::LinkRunner::stateChanged,
                     QCoreApplication::instance(), [](const QString& status) {
                         std::printf("link: %s\n", status.toUtf8().constData());
                     });
    QObject::connect(&runner, &fennec::host::LinkRunner::connected,
                     QCoreApplication::instance(),
                     [&](const QString& peer, std::uint16_t version, std::uint32_t caps) {
                         had_error = false;
                         std::printf("session: peer='%s' ver=%u caps=0x%08X; injecting input\n",
                                     peer.toUtf8().constData(),
                                     static_cast<unsigned>(version),
                                     static_cast<unsigned>(caps));
                     });
    QObject::connect(&runner, &fennec::host::LinkRunner::linkEnded,
                     QCoreApplication::instance(), [](const QString& reason) {
                         std::fprintf(stderr, "session: disconnected: %s\n",
                                      reason.toUtf8().constData());
                     });
    QObject::connect(&runner, &fennec::host::LinkRunner::errorOccurred,
                     QCoreApplication::instance(), [&](const QString& message) {
                         std::fprintf(stderr, "session: %s\n", message.toUtf8().constData());
                         had_error = true;
                     });
    QObject::connect(&runner, &fennec::host::LinkRunner::gaveUp, QCoreApplication::instance(),
                     [&](const QString& reason) { request_shutdown(reason); });

    if (!address_text.isEmpty() && QBluetoothAddress(address_text).isNull()) {
        std::fprintf(stderr, "--address is not a valid Bluetooth address: %s\n",
                     address_text.toUtf8().constData());
        cleanup();
        return 2;
    }

    std::printf("session: running for %d s (moveScale=%.2f, reconnect=%d)\n", seconds,
                move_scale, max_retries);
    runner.start();

    if (shutdown_requested.load()) {
        cleanup();
        std::printf("session ended before start: %s\n", end_reason.toUtf8().constData());
        return 1;
    }

    QTimer::singleShot(seconds * 1000, QCoreApplication::instance(), [&]() {
        request_shutdown(QStringLiteral("seconds elapsed"));
    });
    exec_started = true;
    const int result = QCoreApplication::exec();
    if (!shutdown_requested) {
        cleanup();
    }
    std::printf("session ended: %s\n", end_reason.toUtf8().constData());
    return had_error ? 1 : result;
}

int run_ping(const QString& device_name, const QString& address_text, int count) {
    fennec::transport::RfcommTransport transport;
    fennec::transport::FrameWriter writer;
    writer.start(transport);

    bool connected = false;
    QString last_error;
    std::optional<fennec::protocol::Hello> peer_hello;
    std::optional<fennec::protocol::Pong> last_pong;

    QObject::connect(&transport, &fennec::transport::RfcommTransport::connected,
                     [&]() { connected = true; });
    QObject::connect(&transport, &fennec::transport::RfcommTransport::error,
                     [&](const QString& message) { last_error = message; });
    QObject::connect(&transport, &fennec::transport::RfcommTransport::disconnected,
                     [&](const QString& reason) {
                         if (last_error.isEmpty()) last_error = reason;
                     });
    QObject::connect(&transport, &fennec::transport::RfcommTransport::frameReceived,
                     [&](ParsedFrame frame) {
                         if (const auto* hello = std::get_if<fennec::protocol::Hello>(&frame.message)) {
                             peer_hello = *hello;
                         } else if (const auto* pong =
                                        std::get_if<fennec::protocol::Pong>(&frame.message)) {
                             last_pong = *pong;
                         }
                     });

    if (!address_text.isEmpty()) {
        const QBluetoothAddress address(address_text);
        if (address.isNull()) {
            std::fprintf(stderr, "--address is not a valid Bluetooth address: %s\n",
                         address_text.toUtf8().constData());
            return 2;
        }
        transport.startByAddress(address);
    } else {
        transport.startByName(device_name);
    }
    if (!wait_until([&]() { return connected || !last_error.isEmpty(); }, 15000)) {
        std::fprintf(stderr, "ping: connection timed out\n");
        writer.stop();
        return 1;
    }
    if (!connected) {
        std::fprintf(stderr, "ping: %s\n", last_error.toUtf8().constData());
        writer.stop();
        return 1;
    }
    std::printf("RFCOMM connected: peer='%s' address=%s\n",
                transport.peerName().toUtf8().constData(),
                transport.peerAddress().toUtf8().constData());

    if (!send_control(writer, fennec::protocol::Hello{fennec::protocol::kProtocolVersion, kBaseCaps,
                                                  "FennecTools.PC"},
                      "HELLO")) {
        writer.stop();
        return 1;
    }
    if (!wait_until([&]() { return peer_hello.has_value() || !last_error.isEmpty(); }, 5000)) {
        std::fprintf(stderr, "ping: peer HELLO timed out\n");
        writer.stop();
        return 1;
    }
    if (!peer_hello.has_value()) {
        std::fprintf(stderr, "ping: %s\n", last_error.toUtf8().constData());
        writer.stop();
        return 1;
    }
    if (peer_hello->version != fennec::protocol::kProtocolVersion) {
        std::fprintf(stderr, "ping: protocol version mismatch (peer=%u)\n",
                     static_cast<unsigned>(peer_hello->version));
        send_control(writer, fennec::protocol::Bye{fennec::protocol::bye_reason::VersionMismatch}, "BYE");
        wait_writer_idle(writer, 200);
        transport.stop();
        writer.stop();
        return 1;
    }
    std::printf("HELLO: peer='%s' ver=%u caps=0x%08X\n", peer_hello->name.c_str(),
                static_cast<unsigned>(peer_hello->version), peer_hello->caps);
    send_control(writer, fennec::protocol::Ready{}, "READY");

    std::vector<qint64> rtts;
    for (int i = 0; i < count; ++i) {
        last_pong.reset();
        last_error.clear();
        const qint64 timestamp = QDateTime::currentMSecsSinceEpoch();
        QElapsedTimer timer;
        timer.start();
        if (!send_control(writer, fennec::protocol::Ping{timestamp}, "PING")) {
            break;
        }
        if (!wait_until([&]() { return last_pong.has_value() || !last_error.isEmpty(); }, 5000)) {
            std::fprintf(stderr, "ping #%d: PONG timed out\n", i + 1);
            break;
        }
        if (!last_pong.has_value()) {
            std::fprintf(stderr, "ping #%d: %s\n", i + 1, last_error.toUtf8().constData());
            break;
        }
        const qint64 rtt = timer.elapsed();
        rtts.push_back(rtt);
        std::printf("PING #%d: %lld ms (ts=%lld)\n", i + 1, static_cast<long long>(rtt),
                    static_cast<long long>(last_pong->timestamp));
        pump_events(200);
    }

    send_control(writer, fennec::protocol::Bye{fennec::protocol::bye_reason::Normal}, "BYE");
    wait_writer_idle(writer, 300);
    transport.stop();
    writer.stop();
    print_writer_stats(writer.stats());

    if (!rtts.empty()) {
        std::sort(rtts.begin(), rtts.end());
        const auto n = rtts.size();
        const auto p50 = rtts[static_cast<std::size_t>(0.50 * static_cast<double>(n - 1) + 0.5)];
        const auto p95 = rtts[static_cast<std::size_t>(0.95 * static_cast<double>(n - 1) + 0.5)];
        long long sum = 0;
        for (const auto rtt : rtts) sum += rtt;
        std::printf("RTT: n=%d min=%lldms avg=%.1fms p50=%lldms p95=%lldms max=%lldms\n",
                    static_cast<int>(n), static_cast<long long>(rtts.front()),
                    static_cast<double>(sum) / static_cast<double>(n),
                    static_cast<long long>(p50), static_cast<long long>(p95),
                    static_cast<long long>(rtts.back()));
    }
    return rtts.size() == static_cast<std::size_t>(count) ? 0 : 1;
}

int run_hotkey_probe(const QString& config_dir_arg) {
    QString dir_error;
    const QString config_dir = fennec::domain::resolveConfigDir(config_dir_arg, &dir_error);
    if (!dir_error.isEmpty()) {
        std::fprintf(stderr, "hotkey: %s\n", dir_error.toUtf8().constData());
    }
    fennec::domain::importLegacyConfigFile(config_dir, QStringLiteral("hotkeys.json"));
    QString map_error;
    const auto hotkeys = fennec::domain::HotkeyMap::loadOrCreate(
        QDir(config_dir).filePath(QStringLiteral("hotkeys.json")), &map_error);
    if (!map_error.isEmpty()) {
        std::fprintf(stderr, "hotkey: %s\n", map_error.toUtf8().constData());
    }
    std::printf("hotkey: config=%s presets=%d\n", config_dir.toUtf8().constData(),
                static_cast<int>(hotkeys.size()));

    auto injector = fennec::platform::create_windows_input_injector();
    fennec::domain::InjectWorker worker(*injector);
    worker.start();

    auto read_volume = [](float* value) {
        bool muted = false;
        QString error;
        if (!fennec::platform::defaultRenderVolume(value, &muted, &error)) {
            std::fprintf(stderr, "hotkey: volume read failed: %s\n",
                         error.toUtf8().constData());
            return false;
        }
        return true;
    };

    auto tap = [&](std::uint16_t preset_id) {
        const auto* preset = hotkeys.find(preset_id);
        if (preset == nullptr) {
            std::fprintf(stderr, "hotkey: preset 0x%04X missing\n",
                         static_cast<unsigned>(preset_id));
            return false;
        }
        std::printf("hotkey: tap %s (vk=0x%02X mods=0x%02X hold=%dms)\n",
                    preset->name.c_str(), static_cast<unsigned>(preset->vk),
                    static_cast<unsigned>(preset->mods), preset->hold_ms);
        if (!worker.tapKey(preset->vk, preset->mods, preset->hold_ms)) {
            std::fprintf(stderr, "hotkey: tapKey rejected\n");
            return false;
        }
        if (!worker.flush(std::chrono::milliseconds(1000))) {
            std::fprintf(stderr, "hotkey: tapKey timeout\n");
            return false;
        }
        QThread::msleep(180);  // let the shell/AppCommand path apply the change
        return true;
    };

    float before = 0.0f;
    if (!read_volume(&before)) {
        worker.stop();
        return 1;
    }
    const bool raise = before < 0.98f;
    const std::uint16_t first = raise ? fennec::domain::hotkey_preset::VolumeUp
                                      : fennec::domain::hotkey_preset::VolumeDown;
    const std::uint16_t second = raise ? fennec::domain::hotkey_preset::VolumeDown
                                       : fennec::domain::hotkey_preset::VolumeUp;

    bool ok = tap(first);
    float middle = 0.0f;
    if (ok) ok = read_volume(&middle);
    const bool first_moved =
        raise ? (middle - before > 0.005f) : (middle - before < -0.005f);
    if (ok) ok = tap(second);
    float after = 0.0f;
    if (ok) ok = read_volume(&after);
    const bool second_moved =
        raise ? (after - middle < -0.005f) : (after - middle > 0.005f);

    std::printf(
        "hotkey: volume %.1f%% -> %.1f%% -> %.1f%% (%s then %s) -> %s\n",
        static_cast<double>(before) * 100.0, static_cast<double>(middle) * 100.0,
        static_cast<double>(after) * 100.0, raise ? "up" : "down",
        raise ? "down" : "up",
        (ok && first_moved && second_moved) ? "PASS" : "FAIL");
    worker.stop();
    return ok && first_moved && second_moved ? 0 : 1;
}

int run_gamepad_probe() {
    auto gamepad = fennec::platform::create_vigem_gamepad();
    if (!gamepad->available()) {
        std::printf("gamepad: ViGEm unavailable (driver/DLL missing) -> SKIP\n");
        return 0;
    }

    auto wait_pad = [](const std::function<bool(const XINPUT_GAMEPAD&)>& predicate,
                       int timeout_ms, XINPUT_GAMEPAD* out, DWORD* user_out) {
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < timeout_ms) {
            for (DWORD user = 0; user < 4; ++user) {
                XINPUT_STATE state{};
                if (XInputGetState(user, &state) != ERROR_SUCCESS) continue;
                if (!predicate(state.Gamepad)) continue;
                if (out != nullptr) *out = state.Gamepad;
                if (user_out != nullptr) *user_out = user;
                return true;
            }
            QThread::msleep(1);
        }
        return false;
    };

    DWORD user = 0xFFFFFFFF;
    int failures = 0;

    // 1) Held button (GAMEPAD_BTN semantics) and release.
    gamepad->button(0x01, true);  // A
    const bool a_seen = wait_pad(
        [](const XINPUT_GAMEPAD& pad) { return (pad.wButtons & 0x1000) != 0; }, 800,
        nullptr, &user);
    gamepad->button(0x01, false);
    const bool a_released = wait_pad(
        [](const XINPUT_GAMEPAD& pad) { return (pad.wButtons & 0x1000) == 0; }, 800,
        nullptr, nullptr);
    std::printf("gamepad: user=%lu A down=%s up=%s\n",
                static_cast<unsigned long>(user), a_seen ? "yes" : "no",
                a_released ? "yes" : "no");
    if (!a_seen || !a_released) ++failures;

    // 2) Tap (down -> 120ms -> up) observed by XInput polling.
    std::thread tapper([&]() { gamepad->tap(0x02, 120); });  // B
    const bool b_seen = wait_pad(
        [](const XINPUT_GAMEPAD& pad) { return (pad.wButtons & 0x2000) != 0; }, 800,
        nullptr, nullptr);
    tapper.join();
    const bool b_released = wait_pad(
        [](const XINPUT_GAMEPAD& pad) { return (pad.wButtons & 0x2000) == 0; }, 800,
        nullptr, nullptr);
    std::printf("gamepad: tap B seen=%s up=%s\n", b_seen ? "yes" : "no",
                b_released ? "yes" : "no");
    if (!b_seen || !b_released) ++failures;

    // 3) Left stick axis frame and recenter.
    gamepad->axis(20000, -15000);
    XINPUT_GAMEPAD axis_state{};
    const bool axis_seen = wait_pad(
        [](const XINPUT_GAMEPAD& pad) {
            return std::abs(static_cast<int>(pad.sThumbLX) - 20000) <= 250 &&
                   std::abs(static_cast<int>(pad.sThumbLY) + 15000) <= 250;
        },
        800, &axis_state, nullptr);
    gamepad->axis(0, 0);
    const bool axis_center = wait_pad(
        [](const XINPUT_GAMEPAD& pad) {
            return pad.sThumbLX == 0 && pad.sThumbLY == 0;
        },
        800, nullptr, nullptr);
    std::printf("gamepad: axis seen=%s (lx=%d ly=%d) center=%s\n",
                axis_seen ? "yes" : "no", static_cast<int>(axis_state.sThumbLX),
                static_cast<int>(axis_state.sThumbLY), axis_center ? "yes" : "no");
    if (!axis_seen || !axis_center) ++failures;

    // 4) releaseAll clears buttons/triggers/stick (disconnect safety).
    gamepad->button(0x01, true);
    gamepad->button(0x0B, true);  // LT digital trigger
    gamepad->axis(15000, 15000);
    const bool dirty = wait_pad(
        [](const XINPUT_GAMEPAD& pad) {
            return (pad.wButtons & 0x1000) != 0 && pad.bLeftTrigger > 200 &&
                   pad.sThumbLX > 10000;
        },
        800, nullptr, nullptr);
    gamepad->releaseAll();
    const bool cleared = wait_pad(
        [](const XINPUT_GAMEPAD& pad) {
            return pad.wButtons == 0 && pad.bLeftTrigger == 0 && pad.bRightTrigger == 0 &&
                   pad.sThumbLX == 0 && pad.sThumbLY == 0;
        },
        800, nullptr, nullptr);
    std::printf("gamepad: releaseAll dirty=%s cleared=%s\n", dirty ? "yes" : "no",
                cleared ? "yes" : "no");
    if (!dirty || !cleared) ++failures;

    std::printf("gamepad probe: %d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}

int run_input_probe(int tap_gap_ms, bool skip_text) {
    auto injector = fennec::platform::create_windows_input_injector();
    fennec::domain::InjectWorker worker(*injector);
    worker.setTapGap(std::chrono::milliseconds(tap_gap_ms));
    worker.start();

    const HWND previous_foreground = GetForegroundWindow();
    POINT saved_cursor{};
    const bool have_cursor = GetCursorPos(&saved_cursor) != 0;

    fennec::platform::InputProbeWindow window;
    const bool window_ok = window.create(L"FennecTools input probe (diagnostic)");
    bool foreground = false;
    if (window_ok) {
        window.clearText();
        for (int i = 0; i < 10; ++i) {
            window.pump();
            QThread::msleep(5);
        }
        foreground = window.activate();
    }
    std::printf("[input] probe window: %s, foreground=%s\n",
                window_ok ? "created" : "FAILED", foreground ? "yes" : "no");

    auto pump = [&](int milliseconds) {
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < milliseconds) {
            window.pump();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
            QThread::msleep(1);
        }
    };

    int failures = 0;

    if (foreground) {
        window.moveCursorToCenter();
        if ((GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0) {
            injector->mouseButton(0, false);
            pump(50);
        }

        QElapsedTimer timer;
        timer.start();
        const bool queued = worker.mouseButton(0, true) && worker.mouseButton(0, false);
        qint64 down_at = -1;
        qint64 up_at = -1;
        while (timer.elapsed() < 800) {
            const bool down = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
            if (down && down_at < 0) down_at = timer.elapsed();
            if (down_at >= 0 && !down) {
                up_at = timer.elapsed();
                break;
            }
            window.pump();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
            QThread::msleep(1);
        }
        const bool flushed = worker.flush(std::chrono::milliseconds(1000));
        const qint64 held = (down_at >= 0 && up_at > down_at) ? up_at - down_at : -1;
        const bool pass = queued && flushed && held >= 40;
        std::printf("[input] tap: held=%lldms (target>=%d) queued=%s flush=%s -> %s\n",
                    static_cast<long long>(held), tap_gap_ms, queued ? "yes" : "no",
                    flushed ? "yes" : "no", pass ? "PASS" : "FAIL");
        if (!pass) ++failures;
    } else {
        std::printf("[input] tap: SKIP (probe window is not foreground)\n");
    }

    // Keyboard release safety: press LShift via the worker, then release everything.
    worker.keyPress(0xE1, true, 0);
    const bool key_flushed = worker.flush(std::chrono::milliseconds(1000));
    const bool pressed = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
    QElapsedTimer release_timer;
    release_timer.start();
    const bool released_call = worker.releaseAllNow(std::chrono::milliseconds(1500));
    bool released = (GetAsyncKeyState(VK_SHIFT) & 0x8000) == 0;
    for (int i = 0; i < 100 && !released; ++i) {
        pump(2);
        released = (GetAsyncKeyState(VK_SHIFT) & 0x8000) == 0;
    }
    const auto release_ms = release_timer.elapsed();
    const bool release_pass = key_flushed && pressed && released_call && released &&
                              release_ms <= 500;
    std::printf(
        "[input] shift release: pressed=%s released=%s call=%s in %lldms -> %s\n",
        pressed ? "yes" : "no", released ? "yes" : "no",
        released_call ? "ok" : "timeout", static_cast<long long>(release_ms),
        release_pass ? "PASS" : "FAIL");
    if (!release_pass) ++failures;

    if (foreground && !skip_text) {
        window.clearText();
        pump(30);
        constexpr std::u16string_view kExpected = u"\u4E2D\u6587\u6CE8\u5165 \u2713 \u6D4B\u8BD5";
        const bool queued = worker.text(std::u16string(kExpected));
        const bool flushed = worker.flush(std::chrono::milliseconds(2000));
        pump(100);
        const auto received = window.text();
        const std::wstring expected_wide(kExpected.begin(), kExpected.end());
        const bool pass = queued && flushed && received == expected_wide;
        std::printf("[input] unicode text: sent=%zu chars received=%zu chars -> %s\n",
                    kExpected.size(), received.size(), pass ? "PASS" : "FAIL");
        if (!pass) {
            std::printf("[input] expected: %ls\n", expected_wide.c_str());
            std::printf("[input] received: %ls\n", received.c_str());
            ++failures;
        }
    } else {
        std::printf("[input] unicode text: SKIP (%s)\n",
                    skip_text ? "--skip-text" : "probe window is not foreground");
    }

    if (have_cursor) SetCursorPos(saved_cursor.x, saved_cursor.y);
    window.destroy();
    if (previous_foreground != nullptr && foreground) SetForegroundWindow(previous_foreground);
    worker.stop();

    std::printf("input probe: %d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}

int run_screen_time_probe(int seconds) {
    fennec::platform::DesktopMonitor monitor;
    QString error;
    if (!monitor.start(&error)) {
        std::fprintf(stderr, "screen-time probe: %s\n", error.toUtf8().constData());
        return 1;
    }
    QEventLoop loop;
    QTimer tick;
    tick.setInterval(1000);
    qint64 last_monotonic = -1;
    QObject::connect(&tick, &QTimer::timeout, &loop, [&]() {
        const auto sample = monitor.sample();
        qint64 dt_ms = 0;
        if (last_monotonic >= 0) dt_ms = sample.monotonic_ms - last_monotonic;
        last_monotonic = sample.monotonic_ms;
        QJsonObject json;
        json.insert(QStringLiteral("t"), static_cast<double>(sample.monotonic_ms));
        json.insert(QStringLiteral("app_key"), sample.app_key);
        json.insert(QStringLiteral("name"), sample.display_name);
        json.insert(QStringLiteral("idle_ms"), static_cast<double>(sample.idle_ms));
        json.insert(QStringLiteral("locked"), sample.locked);
        json.insert(QStringLiteral("display_on"), sample.display_on);
        json.insert(QStringLiteral("session_active"), sample.session_active);
        json.insert(QStringLiteral("dt_ms"), static_cast<double>(dt_ms));
        const QByteArray line = QJsonDocument(json).toJson(QJsonDocument::Compact);
        std::printf("%s\n", line.constData());
        std::fflush(stdout);
    });
    QTimer::singleShot(seconds * 1000, &loop, &QEventLoop::quit);
    tick.start();
    loop.exec();
    tick.stop();
    monitor.stop();
    return 0;
}

int run_input_stats_probe(int seconds, bool include_injected) {
    fennec::platform::InputStatsMonitor monitor;
    monitor.set_include_injected(include_injected);
    QString error;
    if (!monitor.start(&error)) {
        std::fprintf(stderr, "input-stats probe: %s\n", error.toUtf8().constData());
        return 1;
    }
    QEventLoop loop;
    QTimer tick;
    tick.setInterval(1000);
    QObject::connect(&tick, &QTimer::timeout, &loop, [&]() {
        monitor.sample_pointer_cell();
        const auto delta = monitor.take_delta();
        QJsonObject json;
        json.insert(QStringLiteral("keys"), static_cast<double>(delta.key_presses));
        json.insert(QStringLiteral("clicks"), static_cast<double>(delta.mouse_clicks));
        json.insert(QStringLiteral("wheel"), static_cast<double>(delta.wheel_notches));
        json.insert(QStringLiteral("move_px"), static_cast<double>(delta.mouse_move_px));
        const auto cells = [](const QHash<int, quint64>& values) {
            QJsonObject object;
            for (auto it = values.cbegin(); it != values.cend(); ++it) {
                object.insert(QString::number(it.key(), 16),
                              static_cast<double>(it.value()));
            }
            return object;
        };
        json.insert(QStringLiteral("key_counts"), cells(delta.key_counts));
        json.insert(QStringLiteral("move_cells"), cells(delta.move_cells));
        json.insert(QStringLiteral("click_cells"), cells(delta.click_cells));
        const QByteArray line = QJsonDocument(json).toJson(QJsonDocument::Compact);
        std::printf("%s\n", line.constData());
        std::fflush(stdout);
    });
    QTimer::singleShot(seconds * 1000, &loop, &QEventLoop::quit);
    tick.start();
    loop.exec();
    tick.stop();
    monitor.stop();
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();

    if (args.contains(QStringLiteral("--version"))) {
        print_version();
        return 0;
    }
    if (args.contains(QStringLiteral("--selftest"))) {
        const int index = args.indexOf(QStringLiteral("--selftest"));
        const QString explicit_path =
            index + 1 < args.size() && !args[index + 1].startsWith(QLatin1Char('-'))
                ? args[index + 1]
                : QString{};
        return run_selftest(explicit_path);
    }
    if (args.contains(QStringLiteral("--probe"))) {
        const int index = args.indexOf(QStringLiteral("--probe"));
        const QString sub = index + 1 < args.size() ? args[index + 1] : QString{};
        auto option = [&](const QString& name) {
            const int at = args.indexOf(name);
            return at >= 0 && at + 1 < args.size() ? args[at + 1] : QString{};
        };
        const QString out_dir = option(QStringLiteral("--out")).isEmpty()
                                    ? QStringLiteral("out/probe")
                                    : option(QStringLiteral("--out"));
        if (sub == QStringLiteral("clipboard")) {
            int seconds = 10;
            bool ok = false;
            const int parsed = option(QStringLiteral("--seconds")).toInt(&ok);
            if (ok && parsed > 0 && parsed <= 600) seconds = parsed;
            return run_clipboard_probe(seconds, option(QStringLiteral("--set-text")),
                                       option(QStringLiteral("--set-png")), out_dir);
        }
        if (sub == QStringLiteral("taskbar")) {
            int icon_size = 64;
            bool ok = false;
            const int parsed = option(QStringLiteral("--icon-size")).toInt(&ok);
            if (ok && parsed >= 16 && parsed <= 256) icon_size = parsed;
            return run_taskbar_probe(out_dir, icon_size);
        }
        if (sub == QStringLiteral("audio")) {
            int seconds = 10;
            bool ok = false;
            const int parsed = option(QStringLiteral("--seconds")).toInt(&ok);
            if (ok && parsed > 0 && parsed <= 60) seconds = parsed;
            return run_audio_probe(seconds, out_dir);
        }
        if (sub == QStringLiteral("mirror")) {
            int seconds = 10;
            bool ok = false;
            const int parsed = option(QStringLiteral("--seconds")).toInt(&ok);
            if (ok && parsed > 0 && parsed <= 60) seconds = parsed;
            int bitrate = 128;
            const int parsed_bitrate = option(QStringLiteral("--bitrate")).toInt(&ok);
            if (ok && parsed_bitrate >= 96 && parsed_bitrate <= 256) bitrate = parsed_bitrate;
            return run_mirror_probe(seconds, bitrate, args.contains(QStringLiteral("--driver")),
                                    option(QStringLiteral("--virtual")));
        }
        if (sub == QStringLiteral("mic-level")) {
            int seconds = 5;
            bool ok = false;
            const int parsed = option(QStringLiteral("--seconds")).toInt(&ok);
            if (ok && parsed > 0 && parsed <= 60) seconds = parsed;
            const QString capture = option(QStringLiteral("--capture"));
            return run_mic_level_probe(capture.isEmpty() ? QStringLiteral("auto") : capture,
                                       seconds);
        }
        if (sub == QStringLiteral("route")) {
            const QString state = option(QStringLiteral("--state")).isEmpty()
                                      ? QStringLiteral("out/audio/route-state.json")
                                      : option(QStringLiteral("--state"));
            return run_route_probe(option(QStringLiteral("--set")),
                                   args.contains(QStringLiteral("--restore")),
                                   args.contains(QStringLiteral("--keep")), state);
        }
        if (sub == QStringLiteral("decode")) {
            bool ok = false;
            int rate = option(QStringLiteral("--rate")).toInt(&ok);
            if (!ok || rate <= 0) rate = 48000;
            int channels = option(QStringLiteral("--channels")).toInt(&ok);
            if (!ok || channels < 1 || channels > 2) channels = 2;
            const QString frames = option(QStringLiteral("--frames")).isEmpty()
                                       ? QStringLiteral("out/audio/a0.frames")
                                       : option(QStringLiteral("--frames"));
            const QString asc = option(QStringLiteral("--asc")).isEmpty()
                                    ? QStringLiteral("1190")
                                    : option(QStringLiteral("--asc"));
            return run_decode_probe(frames, asc, rate, channels,
                                    option(QStringLiteral("--render")).isEmpty()
                                        ? QStringLiteral("CABLE Input")
                                        : option(QStringLiteral("--render")),
                                    option(QStringLiteral("--capture")).isEmpty()
                                        ? QStringLiteral("CABLE Output")
                                        : option(QStringLiteral("--capture")));
        }
        if (sub == QStringLiteral("volume")) {
            float scalar = 0.0f;
            bool muted = false;
            QString error;
            if (!fennec::platform::defaultRenderVolume(&scalar, &muted, &error)) {
                std::fprintf(stderr, "volume: %s\n", error.toUtf8().constData());
                return 1;
            }
            std::printf("volume: %.1f%% muted=%s\n",
                        static_cast<double>(scalar) * 100.0, muted ? "yes" : "no");
            return 0;
        }
        if (sub == QStringLiteral("gamepad")) {
            return run_gamepad_probe();
        }
        if (sub == QStringLiteral("hotkey")) {
            return run_hotkey_probe(option(QStringLiteral("--config-dir")));
        }
        if (sub == QStringLiteral("input")) {
            int gap_ms = 55;
            bool ok = false;
            const int parsed = option(QStringLiteral("--tap-gap-ms")).toInt(&ok);
            if (ok && parsed >= 10 && parsed <= 200) gap_ms = parsed;
            return run_input_probe(gap_ms, args.contains(QStringLiteral("--skip-text")));
        }
        if (sub == QStringLiteral("screen-time")) {
            int seconds = 10;
            bool ok = false;
            const int parsed = option(QStringLiteral("--seconds")).toInt(&ok);
            if (ok && parsed > 0 && parsed <= 600) seconds = parsed;
            return run_screen_time_probe(seconds);
        }
        if (sub == QStringLiteral("input-stats")) {
            int seconds = 10;
            bool ok = false;
            const int parsed = option(QStringLiteral("--seconds")).toInt(&ok);
            if (ok && parsed > 0 && parsed <= 600) seconds = parsed;
            return run_input_stats_probe(
                seconds, args.contains(QStringLiteral("--include-injected")));
        }
        std::fprintf(stderr, "usage: --probe clipboard [--seconds N] [--set-text X] "
                             "[--set-png file] [--out dir]\n");
        std::fprintf(stderr, "       --probe taskbar [--out dir] [--icon-size N]\n");
        std::fprintf(stderr, "       --probe audio [--seconds N] [--out dir]\n");
        std::fprintf(stderr, "       --probe route [--set <id|name>] [--restore] [--keep] "
                             "[--state file]\n");
        std::fprintf(stderr, "       --probe decode [--frames file] [--asc hex] [--rate N] "
                             "[--channels N] [--render name] [--capture name]\n");
        std::fprintf(stderr, "       --probe input [--tap-gap-ms N] [--skip-text]\n");
        std::fprintf(stderr, "       --probe screen-time [--seconds N]\n");
        std::fprintf(stderr, "       --probe input-stats [--seconds N] [--include-injected]\n");
        std::fprintf(stderr, "       --probe hotkey [--config-dir <dir>]\n");
        std::fprintf(stderr, "       --probe volume\n");
        return 2;
    }
    if (args.contains(QStringLiteral("--session"))) {
        const int index = args.indexOf(QStringLiteral("--session"));
        QString device = QStringLiteral("Xiaomi Pad 5 Pro");
        if (index + 1 < args.size() && !args[index + 1].startsWith(QLatin1Char('-'))) {
            device = args[index + 1];
        }
        QString address;
        const int address_index = args.indexOf(QStringLiteral("--address"));
        if (address_index >= 0 && address_index + 1 < args.size()) {
            address = args[address_index + 1];
        }
        int seconds = 60;
        const int seconds_index = args.indexOf(QStringLiteral("--seconds"));
        if (seconds_index >= 0 && seconds_index + 1 < args.size()) {
            bool ok = false;
            const int parsed = args[seconds_index + 1].toInt(&ok);
            if (ok && parsed > 0 && parsed <= 3600) seconds = parsed;
        }
        double move_scale = 1.0;
        const int scale_index = args.indexOf(QStringLiteral("--move-scale"));
        if (scale_index >= 0 && scale_index + 1 < args.size()) {
            bool ok = false;
            const double parsed = args[scale_index + 1].toDouble(&ok);
            if (ok && parsed >= 0.1 && parsed <= 3.0) move_scale = parsed;
        }
        QString config_dir;
        const int config_index = args.indexOf(QStringLiteral("--config-dir"));
        if (config_index >= 0 && config_index + 1 < args.size()) {
            config_dir = args[config_index + 1];
        }
        int max_retries = 0;
        const int reconnect_index = args.indexOf(QStringLiteral("--reconnect"));
        if (reconnect_index >= 0) {
            max_retries = 100;  // flag without a count: retry until --seconds expires
            if (reconnect_index + 1 < args.size()) {
                bool ok = false;
                const int parsed = args[reconnect_index + 1].toInt(&ok);
                if (ok && parsed >= 0 && parsed <= 1000) max_retries = parsed;
            }
        }
        return run_session(device, address, seconds, move_scale, config_dir, max_retries);
    }
    if (args.contains(QStringLiteral("--ping"))) {
        const int index = args.indexOf(QStringLiteral("--ping"));
        QString device = QStringLiteral("Xiaomi Pad 5 Pro");
        if (index + 1 < args.size() && !args[index + 1].startsWith(QLatin1Char('-'))) {
            device = args[index + 1];
        }
        QString address;
        const int address_index = args.indexOf(QStringLiteral("--address"));
        if (address_index >= 0 && address_index + 1 < args.size()) {
            address = args[address_index + 1];
        }
        int count = 30;
        const int count_index = args.indexOf(QStringLiteral("--count"));
        if (count_index >= 0 && count_index + 1 < args.size()) {
            bool ok = false;
            const int parsed = args[count_index + 1].toInt(&ok);
            if (ok && parsed > 0 && parsed <= 1000) count = parsed;
        }
        return run_ping(device, address, count);
    }

    std::printf("FennecTools %s — protocol v4\n", FENNEC_APP_VERSION);
    std::printf("Commands:\n");
    std::printf("  --version\n");
    std::printf("  --selftest [vectors.json]\n");
    std::printf("  --session [device-name] [--address <addr>] [--seconds N] [--move-scale X] "
                "[--config-dir <dir>] [--reconnect N]\n");
    std::printf("  --ping [device-name] [--address <addr>] [--count N]\n");
    std::printf("  --probe clipboard [--seconds N] [--set-text X] [--set-png file] [--out dir]\n");
    std::printf("  --probe taskbar [--out dir] [--icon-size N]\n");
    std::printf("  --probe audio [--seconds N] [--out dir]\n");
    std::printf("  --probe route [--set <id|name>] [--restore] [--keep] [--state file]\n");
    std::printf("  --probe decode [--frames file] [--asc hex] [--rate N] [--channels N] "
                "[--render name] [--capture name]\n");
    std::printf("  --probe input [--tap-gap-ms N] [--skip-text]\n");
    std::printf("  --probe hotkey [--config-dir <dir>]\n");
    std::printf("  --probe volume\n");
    return 0;
}
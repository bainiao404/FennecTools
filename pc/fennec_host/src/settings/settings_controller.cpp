#include "fennec/host/settings/settings_controller.h"

#include <algorithm>
#include <utility>

#include "fennec/host/audio/audio_stream_service.h"
#include "fennec/host/audio/mic_stream_service.h"
#include "fennec/platform/audio_endpoints.h"

namespace fennec::host {
namespace {

QVector<AudioEndpointChoice> mapEndpoints(const QList<fennec::platform::AudioEndpointInfo>& list) {
    QVector<AudioEndpointChoice> out;
    out.reserve(list.size());
    for (const auto& endpoint : list) {
        out.push_back(AudioEndpointChoice{endpoint.id, endpoint.friendly_name,
                                          endpoint.interface_name, endpoint.displayName(),
                                          endpoint.suspected_virtual});
    }
    return out;
}

}  // namespace

SettingsController::SettingsController(fennec::domain::AgentSettings& settings,
                                       SettingsControllerDeps deps)
    : settings_(settings), deps_(std::move(deps)) {}

void SettingsController::persist() {
    if (deps_.save_settings) deps_.save_settings();
}

void SettingsController::setMoveScale(double scale) {
    const double clamped = std::clamp(scale, 0.1, 3.0);
    if (settings_.move_scale == clamped) return;
    settings_.move_scale = clamped;
    persist();
    if (deps_.apply_move_scale) deps_.apply_move_scale(clamped);
}

bool SettingsController::audioAvailable() const {
    return deps_.audio != nullptr && deps_.audio->available();
}

QString SettingsController::audioActiveVirtualName() const {
    return deps_.audio != nullptr ? deps_.audio->activeVirtualName() : QString();
}

QVector<AudioEndpointChoice> SettingsController::audioRenderEndpoints() const {
    return mapEndpoints(fennec::platform::listRenderEndpoints());
}

QVector<AudioEndpointChoice> SettingsController::audioCaptureEndpoints() const {
    return mapEndpoints(fennec::platform::listCaptureEndpoints());
}

void SettingsController::setAudioBitrate(int kbps) {
    settings_.audio_bitrate_kbps = std::clamp(kbps, 96, 256);
    if (deps_.audio != nullptr) deps_.audio->setBitrate(settings_.audio_bitrate_kbps);
    persist();
}

bool SettingsController::setAudioOutputMode(const QString& mode) {
    if (mode != QStringLiteral("mirror") && mode != QStringLiteral("driver")) return false;
    settings_.audio_output_mode = mode;
    if (deps_.audio != nullptr) {
        deps_.audio->setOutputMode(mode == QStringLiteral("driver") ? AudioOutputMode::Driver
                                                                    : AudioOutputMode::Mirror);
    }
    persist();
    return true;
}

void SettingsController::setAudioVirtualDevice(const QString& id_or_name) {
    settings_.audio_virtual_device = id_or_name;
    if (deps_.audio != nullptr) deps_.audio->setPreferredVirtualEndpoint(id_or_name);
    persist();
}

bool SettingsController::micAvailable() const {
    return deps_.mic != nullptr && deps_.mic->available();
}

QString SettingsController::micActiveRenderName() const {
    return deps_.mic != nullptr ? deps_.mic->activeRenderName() : QString();
}

void SettingsController::setMicAutoTakeover(bool enabled) {
    settings_.mic_auto_takeover = enabled;
    if (deps_.mic != nullptr) deps_.mic->setAutoTakeover(enabled);
    persist();
}

void SettingsController::setMicPreferredEndpoints(const QString& render,
                                                  const QString& capture) {
    settings_.mic_preferred_render = render;
    settings_.mic_preferred_capture = capture;
    if (deps_.mic != nullptr) deps_.mic->setPreferredEndpoints(render, capture);
    persist();
}

}  // namespace fennec::host
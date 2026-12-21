// Audio endpoint enumeration + default-endpoint switching (Phase-0 D9 A1).
// Port of AudioEndpointManager.cs: IMMDeviceEnumerator + IPropertyStore +
// undocumented IPolicyConfig (CLSID_PolicyConfigClient / AudioSes.dll).
#pragma once

#include <QList>
#include <QString>

namespace fennec::platform {

struct AudioEndpointInfo {
    QString id;
    QString friendly_name;
    QString interface_name;
    bool is_default = false;
    bool suspected_virtual = false;

    [[nodiscard]] QString displayName() const;
};

QList<AudioEndpointInfo> listRenderEndpoints();
QList<AudioEndpointInfo> listCaptureEndpoints();
QString defaultRenderEndpointId();
QString defaultCaptureEndpointId();
bool isVirtualAudioName(const QString& friendly_name, const QString& interface_name);

// Virtual-cable selection / mic delivery pairing (M5-4, pure functions).
QString swapInputOutput(QString name);
AudioEndpointInfo selectVirtualRenderEndpoint(const QList<AudioEndpointInfo>& endpoints,
                                              const QString& preferred = {});
AudioEndpointInfo selectMicCaptureEndpoint(const AudioEndpointInfo& render,
                                           const QList<AudioEndpointInfo>& captures,
                                           const QString& preferred = {});

// Sets eConsole/eMultimedia/eCommunications to the given render endpoint id.
// Returns false and fills *error when IPolicyConfig is unavailable or a role fails.
bool setDefaultRenderEndpoint(const QString& endpoint_id, QString* error = nullptr);
bool setDefaultCaptureEndpoint(const QString& endpoint_id, QString* error = nullptr);

// Reads the default render endpoint master volume (0.0..1.0) and mute flag.
// Used by `--probe hotkey` to verify media-key scan-code routing end to end.
bool defaultRenderVolume(float* scalar, bool* muted, QString* error = nullptr);

}  // namespace fennec::platform
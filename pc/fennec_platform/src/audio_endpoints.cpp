#include "fennec/platform/audio_endpoints.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <mmreg.h>
#include <propsys.h>
#include <propvarutil.h>

#include <QSet>
#include <QStringList>

#include <cstdio>

namespace fennec::platform {
namespace {

const CLSID kClsidMMDeviceEnumerator = {
    0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}};
const CLSID kClsidPolicyConfigClient = {
    0x870AF99C, 0x171D, 0x4F9E, {0xAF, 0x0D, 0xE6, 0x3D, 0xF4, 0x0C, 0x2B, 0xC9}};

const PROPERTYKEY kPkeyDeviceFriendlyName = {
    {0xA45C254E, 0xDF1C, 0x4EFD, {0x80, 0x20, 0x67, 0xD1, 0x46, 0xA8, 0x50, 0xE0}}, 14};
const PROPERTYKEY kPkeyDeviceInterfaceFriendlyName = {
    {0x026E516E, 0xB814, 0x414B, {0x83, 0xCD, 0x85, 0x6D, 0x6F, 0xEF, 0x48, 0x22}}, 2};

// Undocumented IPolicyConfig (AudioSes.dll). 12 methods after IUnknown; only slots 10
// (SetDefaultEndpoint) and 11 (SetEndpointVisibility) matter. Layout matches the .NET
// interop declaration and has been stable Win7–Win11.
struct __declspec(uuid("F8679F50-850A-41CF-9C72-430F290290C8")) IPolicyConfig : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetMixFormat(LPCWSTR device_id, WAVEFORMATEX** format) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetDeviceFormat(LPCWSTR device_id, INT is_default,
                                                      WAVEFORMATEX** format) = 0;
    virtual HRESULT STDMETHODCALLTYPE ResetDeviceFormat(LPCWSTR device_id) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDeviceFormat(LPCWSTR device_id, WAVEFORMATEX* endpoint,
                                                      WAVEFORMATEX* mix) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetProcessingPeriod(LPCWSTR device_id, INT is_default,
                                                          LONGLONG* default_period,
                                                          LONGLONG* minimum_period) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetProcessingPeriod(LPCWSTR device_id, LONGLONG* period) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetShareMode(LPCWSTR device_id, void** mode) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetShareMode(LPCWSTR device_id, void* mode) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetPropertyValue(LPCWSTR device_id,
                                                       const PROPERTYKEY* key,
                                                       PROPVARIANT* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetPropertyValue(LPCWSTR device_id,
                                                       const PROPERTYKEY* key,
                                                       PROPVARIANT* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint(LPCWSTR device_id, DWORD role) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetEndpointVisibility(LPCWSTR device_id, INT visible) = 0;
};

bool ensure_com() {
    const HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    return SUCCEEDED(hr) || hr == RPC_E_CHANGED_MODE;
}

QString read_string_property(IPropertyStore* store, const PROPERTYKEY& key) {
    PROPVARIANT value;
    PropVariantInit(&value);
    QString out;
    if (SUCCEEDED(store->GetValue(key, &value))) {
        PWSTR text = nullptr;
        if (SUCCEEDED(PropVariantToStringAlloc(value, &text)) && text != nullptr) {
            out = QString::fromWCharArray(text);
            CoTaskMemFree(text);
        }
    }
    PropVariantClear(&value);
    return out;
}

QString device_id(IMMDevice* device) {
    LPWSTR id = nullptr;
    if (FAILED(device->GetId(&id)) || id == nullptr) return {};
    const QString out = QString::fromWCharArray(id);
    CoTaskMemFree(id);
    return out;
}

QList<AudioEndpointInfo> list_endpoints(EDataFlow flow, const QString& default_id) {
    QList<AudioEndpointInfo> out;
    if (!ensure_com()) return out;
    IMMDeviceEnumerator* enumerator = nullptr;
    if (FAILED(CoCreateInstance(kClsidMMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                IID_PPV_ARGS(&enumerator))) ||
        enumerator == nullptr) {
        return out;
    }
    IMMDeviceCollection* collection = nullptr;
    if (SUCCEEDED(enumerator->EnumAudioEndpoints(flow, DEVICE_STATE_ACTIVE, &collection)) &&
        collection != nullptr) {
        UINT count = 0;
        collection->GetCount(&count);
        for (UINT i = 0; i < count; ++i) {
            IMMDevice* device = nullptr;
            if (FAILED(collection->Item(i, &device)) || device == nullptr) continue;
            AudioEndpointInfo info;
            info.id = device_id(device);
            IPropertyStore* store = nullptr;
            if (info.id.isEmpty() || FAILED(device->OpenPropertyStore(STGM_READ, &store)) ||
                store == nullptr) {
                device->Release();
                if (store != nullptr) store->Release();
                continue;
            }
            info.friendly_name = read_string_property(store, kPkeyDeviceFriendlyName);
            info.interface_name = read_string_property(store, kPkeyDeviceInterfaceFriendlyName);
            info.is_default = !default_id.isEmpty() && info.id.compare(default_id, Qt::CaseInsensitive) == 0;
            info.suspected_virtual = isVirtualAudioName(info.friendly_name, info.interface_name);
            store->Release();
            device->Release();
            out.append(info);
        }
        collection->Release();
    }
    enumerator->Release();
    return out;
}

QString default_endpoint_id(EDataFlow flow) {
    if (!ensure_com()) return {};
    IMMDeviceEnumerator* enumerator = nullptr;
    if (FAILED(CoCreateInstance(kClsidMMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                IID_PPV_ARGS(&enumerator))) ||
        enumerator == nullptr) {
        return {};
    }
    IMMDevice* device = nullptr;
    QString out;
    if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(flow, eConsole, &device)) &&
        device != nullptr) {
        out = device_id(device);
        device->Release();
    }
    enumerator->Release();
    return out;
}

}  // namespace

QString AudioEndpointInfo::displayName() const {
    if (interface_name.isEmpty() ||
        friendly_name.contains(interface_name, Qt::CaseInsensitive)) {
        return friendly_name;
    }
    return friendly_name + QStringLiteral(" (") + interface_name + QStringLiteral(")");
}

QList<AudioEndpointInfo> listRenderEndpoints() {
    return list_endpoints(eRender, defaultRenderEndpointId());
}

QList<AudioEndpointInfo> listCaptureEndpoints() {
    return list_endpoints(eCapture, defaultCaptureEndpointId());
}

QString defaultRenderEndpointId() { return default_endpoint_id(eRender); }
QString defaultCaptureEndpointId() { return default_endpoint_id(eCapture); }

bool isVirtualAudioName(const QString& friendly_name, const QString& interface_name) {
    const QString combined = (friendly_name + QLatin1Char(' ') + interface_name).toLower();
    static const QStringList kKeywords = {
        QStringLiteral("cable input"), QStringLiteral("cable in "),
        QStringLiteral("cable output"), QStringLiteral("cable out "),
        QStringLiteral("vb-audio"), QStringLiteral("voicemeeter"),
        QStringLiteral("virtual audio cable"), QStringLiteral("vac "),
    };
    for (const auto& keyword : kKeywords) {
        if (combined.contains(keyword)) return true;
    }
    return false;
}

QString swapInputOutput(QString name) {
    if (name.isEmpty()) return name;
    const QChar input_marker(0x01);
    const QChar in_marker(0x02);
    name.replace(QStringLiteral("input"), QString(input_marker), Qt::CaseInsensitive);
    name.replace(QStringLiteral("output"), QStringLiteral("input"), Qt::CaseInsensitive);
    name.replace(QString(input_marker), QStringLiteral("output"), Qt::CaseInsensitive);
    name.replace(QStringLiteral(" in "), QString(in_marker), Qt::CaseInsensitive);
    name.replace(QStringLiteral(" out "), QStringLiteral(" in "), Qt::CaseInsensitive);
    name.replace(QString(in_marker), QStringLiteral(" out "), Qt::CaseInsensitive);
    return name;
}

namespace {

bool name_equals(const QString& a, const QString& b) {
    return !a.trimmed().isEmpty() && !b.trimmed().isEmpty() &&
           a.trimmed().compare(b.trimmed(), Qt::CaseInsensitive) == 0;
}

bool preferred_matches(const AudioEndpointInfo& endpoint, const QString& preferred) {
    if (preferred.isEmpty()) return false;
    if (endpoint.id.compare(preferred, Qt::CaseInsensitive) == 0) return true;
    return endpoint.friendly_name.contains(preferred, Qt::CaseInsensitive) ||
           endpoint.interface_name.contains(preferred, Qt::CaseInsensitive);
}

QSet<QString> virtual_keyword_hits(const AudioEndpointInfo& endpoint) {
    static const QStringList kKeywords = {
        QStringLiteral("cable input"), QStringLiteral("cable in"),
        QStringLiteral("cable output"), QStringLiteral("cable out"),
        QStringLiteral("vb-audio"), QStringLiteral("voicemeeter"),
        QStringLiteral("virtual audio cable"), QStringLiteral("vac"),
    };
    const QString haystack =
        (endpoint.friendly_name + QLatin1Char('\0') + endpoint.interface_name).toLower();
    QSet<QString> hits;
    for (const auto& keyword : kKeywords) {
        if (haystack.contains(keyword)) hits.insert(keyword);
    }
    return hits;
}

}  // namespace

AudioEndpointInfo selectVirtualRenderEndpoint(const QList<AudioEndpointInfo>& endpoints,
                                              const QString& preferred) {
    if (!preferred.isEmpty()) {
        for (const auto& endpoint : endpoints) {
            if (preferred_matches(endpoint, preferred)) return endpoint;
        }
    }
    for (const auto& endpoint : endpoints) {
        if (endpoint.suspected_virtual) return endpoint;
    }
    return {};
}

AudioEndpointInfo selectMicCaptureEndpoint(const AudioEndpointInfo& render,
                                           const QList<AudioEndpointInfo>& captures,
                                           const QString& preferred) {
    if (!preferred.isEmpty()) {
        for (const auto& endpoint : captures) {
            if (preferred_matches(endpoint, preferred)) return endpoint;
        }
    }
    for (const auto& capture : captures) {
        if (name_equals(render.friendly_name, capture.friendly_name) ||
            name_equals(render.friendly_name, capture.interface_name) ||
            name_equals(render.interface_name, capture.friendly_name) ||
            name_equals(render.interface_name, capture.interface_name)) {
            return capture;
        }
    }
    const QString swapped_friendly = swapInputOutput(render.friendly_name);
    const QString swapped_interface = swapInputOutput(render.interface_name);
    for (const auto& capture : captures) {
        if (name_equals(swapped_friendly, capture.friendly_name) ||
            name_equals(swapped_friendly, capture.interface_name) ||
            name_equals(swapped_interface, capture.friendly_name) ||
            name_equals(swapped_interface, capture.interface_name) ||
            name_equals(render.friendly_name, swapInputOutput(capture.friendly_name)) ||
            name_equals(render.friendly_name, swapInputOutput(capture.interface_name))) {
            return capture;
        }
    }
    const auto render_hits = virtual_keyword_hits(render);
    if (!render_hits.isEmpty()) {
        for (const auto& capture : captures) {
            if (!capture.suspected_virtual) continue;
            const auto hits = virtual_keyword_hits(capture);
            for (const auto& keyword : hits) {
                if (render_hits.contains(keyword)) return capture;
            }
        }
    }
    return {};
}

bool setDefaultRenderEndpoint(const QString& endpoint_id, QString* error) {
    if (!ensure_com()) {
        if (error != nullptr) *error = QStringLiteral("CoInitializeEx failed");
        return false;
    }
    IPolicyConfig* policy = nullptr;
    const HRESULT create_hr = CoCreateInstance(
        kClsidPolicyConfigClient, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&policy));
    if (FAILED(create_hr) || policy == nullptr) {
        if (error != nullptr) {
            *error = QStringLiteral("PolicyConfigClient unavailable hr=0x%1")
                         .arg(static_cast<unsigned long>(create_hr), 8, 16, QLatin1Char('0'));
        }
        return false;
    }
    const auto wid = reinterpret_cast<LPCWSTR>(endpoint_id.utf16());
    bool ok = true;
    QString failure;
    for (const DWORD role : {0u, 1u, 2u}) {  // eConsole / eMultimedia / eCommunications
        const HRESULT hr = policy->SetDefaultEndpoint(wid, role);
        if (FAILED(hr)) {
            ok = false;
            failure = QStringLiteral("SetDefaultEndpoint(role=%1) hr=0x%2")
                          .arg(role)
                          .arg(static_cast<unsigned long>(hr), 8, 16, QLatin1Char('0'));
            break;
        }
    }
    policy->Release();
    if (!ok && error != nullptr) *error = failure;
    return ok;
}

bool setDefaultCaptureEndpoint(const QString& endpoint_id, QString* error) {
    if (!ensure_com()) {
        if (error != nullptr) *error = QStringLiteral("CoInitializeEx failed");
        return false;
    }
    IPolicyConfig* policy = nullptr;
    const HRESULT create_hr = CoCreateInstance(
        kClsidPolicyConfigClient, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&policy));
    if (FAILED(create_hr) || policy == nullptr) {
        if (error != nullptr) {
            *error = QStringLiteral("PolicyConfigClient unavailable hr=0x%1")
                         .arg(static_cast<unsigned long>(create_hr), 8, 16, QLatin1Char('0'));
        }
        return false;
    }
    const auto wid = reinterpret_cast<LPCWSTR>(endpoint_id.utf16());
    bool ok = true;
    QString failure;
    for (const DWORD role : {0u, 1u, 2u}) {
        const HRESULT hr = policy->SetDefaultEndpoint(wid, role);
        if (FAILED(hr)) {
            ok = false;
            failure = QStringLiteral("SetDefaultEndpoint(role=%1) hr=0x%2")
                          .arg(role)
                          .arg(static_cast<unsigned long>(hr), 8, 16, QLatin1Char('0'));
            break;
        }
    }
    policy->Release();
    if (!ok && error != nullptr) *error = failure;
    return ok;
}

bool defaultRenderVolume(float* scalar, bool* muted, QString* error) {
    if (scalar == nullptr || muted == nullptr) {
        if (error) *error = QStringLiteral("null output");
        return false;
    }
    if (!ensure_com()) {
        if (error) *error = QStringLiteral("CoInitializeEx failed");
        return false;
    }
    IMMDeviceEnumerator* enumerator = nullptr;
    HRESULT hr = CoCreateInstance(kClsidMMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                  IID_PPV_ARGS(&enumerator));
    if (FAILED(hr) || enumerator == nullptr) {
        if (error) *error = QStringLiteral("MMDeviceEnumerator unavailable 0x%1")
                                .arg(static_cast<unsigned long>(hr), 8, 16, QLatin1Char('0'));
        return false;
    }
    IMMDevice* device = nullptr;
    hr = enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device);
    enumerator->Release();
    if (FAILED(hr) || device == nullptr) {
        if (error) *error = QStringLiteral("no default render endpoint 0x%1")
                                .arg(static_cast<unsigned long>(hr), 8, 16, QLatin1Char('0'));
        return false;
    }
    IAudioEndpointVolume* volume = nullptr;
    hr = device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr,
                          reinterpret_cast<void**>(&volume));
    device->Release();
    if (FAILED(hr) || volume == nullptr) {
        if (error) *error = QStringLiteral("IAudioEndpointVolume unavailable 0x%1")
                                .arg(static_cast<unsigned long>(hr), 8, 16, QLatin1Char('0'));
        return false;
    }
    float level = 0.0f;
    BOOL is_muted = FALSE;
    const HRESULT level_hr = volume->GetMasterVolumeLevelScalar(&level);
    const HRESULT mute_hr = volume->GetMute(&is_muted);
    volume->Release();
    if (FAILED(level_hr) || FAILED(mute_hr)) {
        if (error) *error = QStringLiteral("volume query failed");
        return false;
    }
    *scalar = level;
    *muted = is_muted != FALSE;
    return true;
}

}  // namespace fennec::platform
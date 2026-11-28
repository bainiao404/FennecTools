#include "st/domain/config/agent_settings.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSaveFile>
#include <QCryptographicHash>

#include <algorithm>

namespace st::domain {
namespace {

QString normalized_folder_path(const QString& path) {
    QString normalized = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    normalized.replace(QLatin1Char('\\'), QLatin1Char('/'));
    return normalized.toLower();
}

QString folder_root_id(const QString& path) {
    const QByteArray hash = QCryptographicHash::hash(
        normalized_folder_path(path).toUtf8(), QCryptographicHash::Md5);
    return QString::fromLatin1(hash.left(16).toHex());
}

QString truncate_utf8(const QString& text, int max_bytes) {
    const QByteArray utf8 = text.toUtf8();
    if (utf8.size() <= max_bytes) return text;
    int length = max_bytes;
    while (length > 0 && (static_cast<unsigned char>(utf8[length]) & 0xC0) == 0x80) {
        --length;
    }
    return QString::fromUtf8(utf8.constData(), length);
}

bool bool_or(const QJsonObject& object, const QString& key, bool fallback);

QVector<AgentSharedFolder> sanitize_folders(const QVector<AgentSharedFolder>& input) {
    QVector<AgentSharedFolder> out;
    QStringList seen_ids;
    for (const auto& folder : input) {
        QString path = folder.path.trimmed();
        if (path.isEmpty() || !QDir::isAbsolutePath(path)) continue;
        path = QDir::cleanPath(path);
        if (path.toUtf8().size() > 400) continue;
        const QString id = folder_root_id(path);
        if (seen_ids.contains(id)) continue;
        seen_ids.push_back(id);
        AgentSharedFolder clean;
        clean.id = id;
        clean.path = path;
        clean.name = folder.name.trimmed();
        if (clean.name.isEmpty()) clean.name = QFileInfo(path).fileName();
        if (clean.name.isEmpty()) clean.name = QStringLiteral("文件夹");
        clean.name = truncate_utf8(clean.name, 64);
        clean.sync_writable = folder.sync_writable;
        out.push_back(clean);
        if (out.size() >= 8) break;
    }
    return out;
}

QJsonArray folders_json(const QVector<AgentSharedFolder>& folders) {
    QJsonArray array;
    for (const auto& folder : folders) {
        QJsonObject object;
        object.insert(QStringLiteral("id"), folder.id);
        object.insert(QStringLiteral("name"), folder.name);
        object.insert(QStringLiteral("path"), folder.path);
        object.insert(QStringLiteral("syncWritable"), folder.sync_writable);
        array.append(object);
    }
    return array;
}

QVector<AgentSharedFolder> parse_folders(const QJsonValue& value) {
    QVector<AgentSharedFolder> raw;
    if (!value.isArray()) return raw;
    for (const auto& item : value.toArray()) {
        if (!item.isObject()) continue;
        const auto object = item.toObject();
        AgentSharedFolder folder;
        folder.id = object.value(QStringLiteral("id")).toString();
        folder.name = object.value(QStringLiteral("name")).toString();
        folder.path = object.value(QStringLiteral("path")).toString();
        folder.sync_writable =
            bool_or(object, QStringLiteral("syncWritable"), false);
        raw.push_back(folder);
    }
    return sanitize_folders(raw);
}

bool bool_or(const QJsonObject& object, const QString& key, bool fallback) {
    const auto value = object.value(key);
    return value.isBool() ? value.toBool() : fallback;
}

bool valid_hex32(const QString& text) {
    if (text.size() != 32) return false;
    for (const QChar c : text) {
        const bool digit = c >= QLatin1Char('0') && c <= QLatin1Char('9');
        const bool lower = c >= QLatin1Char('a') && c <= QLatin1Char('f');
        if (!digit && !lower) return false;
    }
    return true;
}

QJsonObject default_object() {
    QJsonObject object;
    object.insert(QStringLiteral("moveScale"), 1.0);
    object.insert(QStringLiteral("deviceName"), QString());
    object.insert(QStringLiteral("clipboardTextEnabled"), true);
    object.insert(QStringLiteral("clipboardPushOnConnect"), true);
    object.insert(QStringLiteral("clipboardImageEnabled"), true);
    object.insert(QStringLiteral("clipboardImageMaxKb"), 2048);
    object.insert(QStringLiteral("fileSaveDirectory"), QString());
    object.insert(QStringLiteral("connectionMode"), QStringLiteral("auto"));
    object.insert(QStringLiteral("lanServerEnabled"), true);
    object.insert(QStringLiteral("lanDiscoveryEnabled"), true);
    object.insert(QStringLiteral("lanPort"), 47821);
    object.insert(QStringLiteral("lanPairCode"), QString());
    object.insert(QStringLiteral("lanPcId"), QString());
    object.insert(QStringLiteral("lanPairedDevices"), QJsonArray());
    object.insert(QStringLiteral("sharedFolders"), QJsonArray());
    object.insert(QStringLiteral("folderAllowOpenExecutable"), false);
    object.insert(QStringLiteral("folderAllowSyncExecutable"), false);
    object.insert(QStringLiteral("audioBitrateKbps"), 128);
    object.insert(QStringLiteral("audioOutputMode"), QStringLiteral("mirror"));
    object.insert(QStringLiteral("audioVirtualDevice"), QString());
    object.insert(QStringLiteral("micAutoTakeover"), false);
    object.insert(QStringLiteral("micPreferredRender"), QString());
    object.insert(QStringLiteral("micPreferredCapture"), QString());
    return object;
}

QVector<AgentPairedLanDevice> parse_paired_devices(const QJsonValue& value) {
    QVector<AgentPairedLanDevice> devices;
    if (!value.isArray()) return devices;
    for (const auto& item : value.toArray()) {
        if (!item.isObject()) continue;
        const auto object = item.toObject();
        AgentPairedLanDevice device;
        device.device_id = object.value(QStringLiteral("deviceId")).toString();
        if (!valid_hex32(device.device_id)) continue;
        device.name = object.value(QStringLiteral("name")).toString();
        device.token = QByteArray::fromBase64(
            object.value(QStringLiteral("token")).toString().toLatin1());
        if (device.token.size() != 32) continue;
        device.paired_at =
            static_cast<std::int64_t>(object.value(QStringLiteral("pairedAt")).toDouble());
        device.last_seen_at =
            static_cast<std::int64_t>(object.value(QStringLiteral("lastSeenAt")).toDouble());

        auto existing = std::find_if(
            devices.begin(), devices.end(), [&](const AgentPairedLanDevice& candidate) {
                return candidate.device_id == device.device_id;
            });
        if (existing != devices.end()) {
            *existing = device;
        } else {
            devices.push_back(device);
        }
    }
    std::sort(devices.begin(), devices.end(),
              [](const AgentPairedLanDevice& a, const AgentPairedLanDevice& b) {
                  return a.last_seen_at > b.last_seen_at;
              });
    if (devices.size() > 8) devices.resize(8);
    return devices;
}

QJsonArray paired_devices_json(const QVector<AgentPairedLanDevice>& devices) {
    QJsonArray array;
    for (const auto& device : devices) {
        QJsonObject object;
        object.insert(QStringLiteral("deviceId"), device.device_id);
        object.insert(QStringLiteral("name"), device.name);
        object.insert(QStringLiteral("token"), QString::fromLatin1(device.token.toBase64()));
        object.insert(QStringLiteral("pairedAt"), static_cast<double>(device.paired_at));
        object.insert(QStringLiteral("lastSeenAt"), static_cast<double>(device.last_seen_at));
        array.append(object);
    }
    return array;
}

}  // namespace

AgentSettings AgentSettings::loadOrCreate(const QString& path, QString* error) {
    AgentSettings settings;
    QFile file(path);
    if (!file.exists()) {
        settings.raw_ = default_object();
        QDir().mkpath(QFileInfo(path).absolutePath());
        if (!settings.save(path, error)) {
            // Caller still gets usable defaults.
        }
        return settings;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = QStringLiteral("cannot read %1: %2").arg(path, file.errorString());
        settings.raw_ = default_object();
        return settings;
    }
    QJsonParseError parse_error{};
    const auto doc = QJsonDocument::fromJson(file.readAll(), &parse_error);
    if (parse_error.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) {
            *error = QStringLiteral("settings JSON parse error: %1")
                         .arg(parse_error.errorString());
        }
        settings.raw_ = default_object();
        return settings;
    }

    settings.raw_ = doc.object();
    const auto& object = settings.raw_;
    settings.move_scale =
        std::clamp(object.value(QStringLiteral("moveScale")).toDouble(1.0), 0.1, 3.0);
    settings.device_name = object.value(QStringLiteral("deviceName")).toString();
    settings.address = object.value(QStringLiteral("btAddress")).toString();
    settings.reconnect_retries =
        std::clamp(object.value(QStringLiteral("reconnectRetries")).toInt(0), 0, 1000);
    settings.clipboard_text_enabled =
        bool_or(object, QStringLiteral("clipboardTextEnabled"), true);
    settings.clipboard_push_on_connect =
        bool_or(object, QStringLiteral("clipboardPushOnConnect"), true);
    settings.clipboard_image_enabled =
        bool_or(object, QStringLiteral("clipboardImageEnabled"), true);
    settings.clipboard_image_max_kb =
        std::clamp(object.value(QStringLiteral("clipboardImageMaxKb")).toInt(2048), 512,
                   4096);
    settings.file_save_directory =
        object.value(QStringLiteral("fileSaveDirectory")).toString();

    settings.connection_mode = object.value(QStringLiteral("connectionMode"))
                                   .toString(QStringLiteral("auto"));
    if (settings.connection_mode != QStringLiteral("auto") &&
        settings.connection_mode != QStringLiteral("bt") &&
        settings.connection_mode != QStringLiteral("lan")) {
        settings.connection_mode = QStringLiteral("auto");
    }
    settings.lan_server_enabled = bool_or(object, QStringLiteral("lanServerEnabled"), true);
    settings.lan_discovery_enabled =
        bool_or(object, QStringLiteral("lanDiscoveryEnabled"), true);
    settings.lan_port =
        std::clamp(object.value(QStringLiteral("lanPort")).toInt(47821), 1, 65535);
    settings.lan_pair_code = object.value(QStringLiteral("lanPairCode")).toString();
    settings.lan_pc_id = object.value(QStringLiteral("lanPcId")).toString();
    if (!valid_hex32(settings.lan_pc_id)) settings.lan_pc_id.clear();
    settings.lan_paired_devices =
        parse_paired_devices(object.value(QStringLiteral("lanPairedDevices")));
    settings.shared_folders =
        parse_folders(object.value(QStringLiteral("sharedFolders")));
    settings.folder_allow_open_executable =
        bool_or(object, QStringLiteral("folderAllowOpenExecutable"), false);
    settings.folder_allow_sync_executable =
        bool_or(object, QStringLiteral("folderAllowSyncExecutable"), false);
    settings.audio_bitrate_kbps =
        std::clamp(object.value(QStringLiteral("audioBitrateKbps")).toInt(128), 96, 256);
    settings.audio_output_mode = object.value(QStringLiteral("audioOutputMode"))
                                     .toString(QStringLiteral("mirror"));
    if (settings.audio_output_mode != QStringLiteral("mirror") &&
        settings.audio_output_mode != QStringLiteral("driver")) {
        settings.audio_output_mode = QStringLiteral("mirror");
    }
    settings.audio_virtual_device =
        object.value(QStringLiteral("audioVirtualDevice")).toString();
    settings.mic_auto_takeover =
        bool_or(object, QStringLiteral("micAutoTakeover"), false);
    settings.mic_preferred_render =
        object.value(QStringLiteral("micPreferredRender")).toString();
    settings.mic_preferred_capture =
        object.value(QStringLiteral("micPreferredCapture")).toString();
    return settings;
}

bool AgentSettings::save(const QString& path, QString* error) const {
    QJsonObject object = raw_;
    object.insert(QStringLiteral("moveScale"), move_scale);
    object.insert(QStringLiteral("deviceName"), device_name);
    object.insert(QStringLiteral("btAddress"), address);
    object.insert(QStringLiteral("reconnectRetries"), reconnect_retries);
    object.insert(QStringLiteral("clipboardTextEnabled"), clipboard_text_enabled);
    object.insert(QStringLiteral("clipboardPushOnConnect"), clipboard_push_on_connect);
    object.insert(QStringLiteral("clipboardImageEnabled"), clipboard_image_enabled);
    object.insert(QStringLiteral("clipboardImageMaxKb"), clipboard_image_max_kb);
    object.insert(QStringLiteral("fileSaveDirectory"), file_save_directory);
    object.insert(QStringLiteral("connectionMode"), connection_mode);
    object.insert(QStringLiteral("lanServerEnabled"), lan_server_enabled);
    object.insert(QStringLiteral("lanDiscoveryEnabled"), lan_discovery_enabled);
    object.insert(QStringLiteral("lanPort"), lan_port);
    object.insert(QStringLiteral("lanPairCode"), lan_pair_code);
    object.insert(QStringLiteral("lanPcId"), lan_pc_id);
    object.insert(QStringLiteral("lanPairedDevices"), paired_devices_json(lan_paired_devices));
    object.insert(QStringLiteral("sharedFolders"), folders_json(shared_folders));
    object.insert(QStringLiteral("folderAllowOpenExecutable"),
                  folder_allow_open_executable);
    object.insert(QStringLiteral("folderAllowSyncExecutable"),
                  folder_allow_sync_executable);
    object.insert(QStringLiteral("audioBitrateKbps"), audio_bitrate_kbps);
    object.insert(QStringLiteral("audioOutputMode"), audio_output_mode);
    object.insert(QStringLiteral("audioVirtualDevice"), audio_virtual_device);
    object.insert(QStringLiteral("micAutoTakeover"), mic_auto_takeover);
    object.insert(QStringLiteral("micPreferredRender"), mic_preferred_render);
    object.insert(QStringLiteral("micPreferredCapture"), mic_preferred_capture);

    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly)) {
        if (error) *error = QStringLiteral("cannot write %1: %2").arg(path, out.errorString());
        return false;
    }
    out.write(QJsonDocument(object).toJson(QJsonDocument::Indented));
    if (!out.commit()) {
        if (error) *error = QStringLiteral("cannot commit %1: %2").arg(path, out.errorString());
        return false;
    }
    return true;
}

}  // namespace st::domain
#include "fennec/domain/config/hotkey_map.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QSaveFile>

#include <algorithm>
#include <array>
#include <optional>
#include <utility>

namespace fennec::domain {
namespace {

struct DefaultPreset {
    std::uint16_t id;
    const char* name;
    int vk;
    int mods;
};

constexpr std::array<DefaultPreset, 11> kDefaultPresets{{
    {hotkey_preset::VolumeUp, "音量+", 0xAF, 0},
    {hotkey_preset::VolumeDown, "音量−", 0xB0, 0},
    {hotkey_preset::VolumeMute, "静音", 0xAD, 0},
    {hotkey_preset::PlayPause, "播放/暂停", 0xB3, 0},
    {hotkey_preset::MediaPrev, "上一曲", 0xB1, 0},
    {hotkey_preset::MediaNext, "下一曲", 0xB2, 0},
    {hotkey_preset::PageUp, "PgUp", 0x21, 0},
    {hotkey_preset::PageDown, "PgDn", 0x22, 0},
    {hotkey_preset::F5, "F5", 0x74, 0},
    {hotkey_preset::Esc, "Esc", 0x1B, 0},
    {hotkey_preset::WinD, "Win+D", 0x44, 0x08},
}};

HotkeyMap build_default() {
    // Round-trip through JSON so defaults and file parsing share one code path.
    return HotkeyMap::loadOrCreate(QStringLiteral(""));
}

std::optional<std::uint16_t> parse_id(const QString& key) {
    bool ok = false;
    const auto id = key.toUShort(&ok, 16);
    if (!ok) return std::nullopt;
    return id;
}

}  // namespace

QString HotkeyMap::defaultJson() {
    QJsonObject presets;
    for (const auto& preset : kDefaultPresets) {
        QJsonObject entry;
        entry.insert(QStringLiteral("name"), QString::fromUtf8(preset.name));
        entry.insert(QStringLiteral("vk"), preset.vk);
        entry.insert(QStringLiteral("mods"), preset.mods);
        entry.insert(QStringLiteral("holdMs"), 30);
        const auto key = QStringLiteral("%1").arg(preset.id, 4, 16, QLatin1Char('0'))
                             .toUpper();
        presets.insert(key, entry);
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("presets"), presets);
    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented));
}

HotkeyMap HotkeyMap::loadOrCreate(const QString& path, QString* error) {
    auto fail = [error](const QString& message) {
        if (error) *error = message;
    };

    if (path.isEmpty()) {
        // Defaults without touching the filesystem (tests/tools).
        const auto doc = QJsonDocument::fromJson(defaultJson().toUtf8());
        const auto presets = doc.object().value(QStringLiteral("presets")).toObject();
        HotkeyMap map;
        for (auto it = presets.constBegin(); it != presets.constEnd(); ++it) {
            const auto id = parse_id(it.key());
            if (!id.has_value()) continue;
            const auto entry = it.value().toObject();
            map.presets_[*id] = HotkeyPreset{
                entry.value(QStringLiteral("name")).toString().toStdString(),
                static_cast<std::uint16_t>(entry.value(QStringLiteral("vk")).toInt()),
                static_cast<std::uint8_t>(entry.value(QStringLiteral("mods")).toInt()),
                entry.value(QStringLiteral("holdMs")).toInt(30)};
        }
        return map;
    }

    QFile file(path);
    if (!file.exists()) {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QSaveFile out(path);
        if (!out.open(QIODevice::WriteOnly)) {
            fail(QStringLiteral("cannot create %1: %2").arg(path, out.errorString()));
            return build_default();
        }
        out.write(defaultJson().toUtf8());
        if (!out.commit()) {
            fail(QStringLiteral("cannot write %1: %2").arg(path, out.errorString()));
            return build_default();
        }
        qInfo().noquote() << "[hotkeys] created default:" << path;
    }

    if (!file.open(QIODevice::ReadOnly)) {
        fail(QStringLiteral("cannot read %1: %2").arg(path, file.errorString()));
        return build_default();
    }

    QJsonParseError parse_error{};
    const auto doc = QJsonDocument::fromJson(file.readAll(), &parse_error);
    if (parse_error.error != QJsonParseError::NoError || !doc.isObject()) {
        fail(QStringLiteral("hotkeys JSON parse error: %1").arg(parse_error.errorString()));
        return build_default();
    }

    const auto presets_value = doc.object().value(QStringLiteral("presets"));
    if (!presets_value.isObject()) {
        fail(QStringLiteral("hotkeys JSON has no 'presets' object"));
        return build_default();
    }

    HotkeyMap map;
    int invalid = 0;
    const auto presets = presets_value.toObject();
    for (auto it = presets.constBegin(); it != presets.constEnd(); ++it) {
        const auto id = parse_id(it.key());
        if (!id.has_value() || !it.value().isObject()) {
            ++invalid;
            continue;
        }
        const auto entry = it.value().toObject();
        const int vk = entry.value(QStringLiteral("vk")).toInt(-1);
        if (vk < 0 || vk > 0xFFFF) {
            ++invalid;
            continue;
        }
        const int mods = entry.value(QStringLiteral("mods")).toInt(0);
        const int hold = entry.value(QStringLiteral("holdMs")).toInt(30);
        map.presets_[*id] = HotkeyPreset{
            entry.value(QStringLiteral("name")).toString().toStdString(),
            static_cast<std::uint16_t>(vk), static_cast<std::uint8_t>(mods & 0xFF),
            std::clamp(hold, 10, 200)};
    }
    if (invalid > 0) {
        qWarning() << "[hotkeys] skipped" << invalid << "invalid preset(s) in" << path;
    }
    if (map.presets_.empty()) {
        fail(QStringLiteral("hotkeys JSON contains no valid presets: %1").arg(path));
        return build_default();
    }
    return map;
}

const HotkeyPreset* HotkeyMap::find(std::uint16_t preset_id) const {
    const auto it = presets_.find(preset_id);
    return it == presets_.end() ? nullptr : &it->second;
}

}  // namespace fennec::domain
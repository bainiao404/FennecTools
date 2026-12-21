#include "negone_settings.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>

#include <algorithm>
#include <utility>

#include "negone_layout.h"

namespace fennec::negone {

NegoneSettingsStore::NegoneSettingsStore(QString path) : path_(std::move(path)) {}

bool NegoneSettingsStore::load(QString* error) {
    data_ = NegoneSettings{};
    raw_ = QJsonObject{};
    QFile file(path_);
    if (!file.exists()) return true;
    if (!file.open(QIODevice::ReadOnly)) {
        if (error != nullptr) *error = file.errorString();
        return false;
    }
    QJsonParseError parse_error{};
    const auto doc = QJsonDocument::fromJson(file.readAll(), &parse_error);
    if (parse_error.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error != nullptr) *error = QStringLiteral("settings.json 解析失败");
        return false;
    }
    raw_ = doc.object();
    const int version = raw_.value(QStringLiteral("version")).toInt(1);
    if (version > 1) {
        const QString backup = path_ + QStringLiteral(".bak");
        QFile::remove(backup);
        QFile::copy(path_, backup);
        if (error != nullptr) {
            *error = QStringLiteral("设置来自更新版本，已备份并使用默认值");
        }
        return true;
    }

    auto& s = data_;
    s.edge_enabled = raw_.value(QStringLiteral("edgeEnabled")).toBool(s.edge_enabled);
    s.edge = raw_.value(QStringLiteral("edge")).toString(s.edge);
    if (s.edge != QStringLiteral("left") && s.edge != QStringLiteral("right")) {
        s.edge = QStringLiteral("left");
    }
    s.dwell_ms = std::clamp(raw_.value(QStringLiteral("dwellMs")).toInt(s.dwell_ms), 200,
                            1000);
    s.suppress_fullscreen =
        raw_.value(QStringLiteral("suppressFullscreen")).toBool(s.suppress_fullscreen);
    s.edge_while_dragging =
        raw_.value(QStringLiteral("edgeWhileDragging")).toBool(s.edge_while_dragging);
    s.hotkey_enabled =
        raw_.value(QStringLiteral("hotkeyEnabled")).toBool(s.hotkey_enabled);
    s.hotkey = raw_.value(QStringLiteral("hotkey")).toString(s.hotkey);
    s.preview_without_focus =
        raw_.value(QStringLiteral("previewWithoutFocus")).toBool(s.preview_without_focus);
    s.hide_on_leave = raw_.value(QStringLiteral("hideOnLeave")).toBool(s.hide_on_leave);
    s.hide_on_focus_loss =
        raw_.value(QStringLiteral("hideOnFocusLoss")).toBool(s.hide_on_focus_loss);
    s.animations = raw_.value(QStringLiteral("animations")).toBool(s.animations);
    s.width = std::clamp(raw_.value(QStringLiteral("width")).toInt(s.width),
                         NegoneLayout::kMinPanelWidth, NegoneLayout::kMaxPanelWidth);
    s.theme = raw_.value(QStringLiteral("theme")).toString(s.theme);
    if (s.theme != QStringLiteral("system") && s.theme != QStringLiteral("light") &&
        s.theme != QStringLiteral("dark")) {
        s.theme = QStringLiteral("system");
    }
    s.background = raw_.value(QStringLiteral("background")).toString();
    s.background_fit =
        raw_.value(QStringLiteral("backgroundFit")).toString(s.background_fit);
    if (s.background_fit != QStringLiteral("cover") &&
        s.background_fit != QStringLiteral("contain") &&
        s.background_fit != QStringLiteral("stretch")) {
        s.background_fit = QStringLiteral("cover");
    }
    s.background_dim =
        std::clamp(raw_.value(QStringLiteral("backgroundDim")).toInt(s.background_dim),
                   0, 80);
    s.background_blur =
        std::clamp(raw_.value(QStringLiteral("backgroundBlur")).toInt(s.background_blur),
                   0, 30);
    s.background_edge_fade = std::clamp(
        raw_.value(QStringLiteral("backgroundEdgeFade")).toInt(s.background_edge_fade),
        0, 100);
    s.tile_glass = raw_.value(QStringLiteral("tileGlass")).toBool(s.tile_glass);
    s.tile_glass_opacity = std::clamp(
        raw_.value(QStringLiteral("tileGlassOpacity")).toInt(s.tile_glass_opacity),
        20, 100);
    s.site_icons = raw_.value(QStringLiteral("siteIcons")).toBool(s.site_icons);
    return true;
}

bool NegoneSettingsStore::save(QString* error) const {
    QJsonObject object = raw_;
    const auto& s = data_;
    object[QStringLiteral("version")] = 1;
    object[QStringLiteral("edgeEnabled")] = s.edge_enabled;
    object[QStringLiteral("edge")] = s.edge;
    object[QStringLiteral("dwellMs")] = s.dwell_ms;
    object[QStringLiteral("suppressFullscreen")] = s.suppress_fullscreen;
    object[QStringLiteral("edgeWhileDragging")] = s.edge_while_dragging;
    object[QStringLiteral("hotkeyEnabled")] = s.hotkey_enabled;
    object[QStringLiteral("hotkey")] = s.hotkey;
    object[QStringLiteral("previewWithoutFocus")] = s.preview_without_focus;
    object[QStringLiteral("hideOnLeave")] = s.hide_on_leave;
    object[QStringLiteral("hideOnFocusLoss")] = s.hide_on_focus_loss;
    object[QStringLiteral("animations")] = s.animations;
    object[QStringLiteral("width")] = s.width;
    object[QStringLiteral("theme")] = s.theme;
    object[QStringLiteral("background")] = s.background;
    object[QStringLiteral("backgroundFit")] = s.background_fit;
    object[QStringLiteral("backgroundDim")] = s.background_dim;
    object[QStringLiteral("backgroundBlur")] = s.background_blur;
    object[QStringLiteral("backgroundEdgeFade")] = s.background_edge_fade;
    object[QStringLiteral("tileGlass")] = s.tile_glass;
    object[QStringLiteral("tileGlassOpacity")] = s.tile_glass_opacity;
    object[QStringLiteral("siteIcons")] = s.site_icons;

    QDir().mkpath(QFileInfo(path_).absolutePath());
    QSaveFile file(path_);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error != nullptr) *error = file.errorString();
        return false;
    }
    file.write(QJsonDocument(object).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (error != nullptr) *error = file.errorString();
        return false;
    }
    return true;
}

}  // namespace fennec::negone
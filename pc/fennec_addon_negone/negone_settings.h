// Per-add-on settings (independent of the host settings.json). Unknown JSON keys are
// preserved so a newer component build can add fields without a host change.
#pragma once

#include <QJsonObject>
#include <QString>

namespace fennec::negone {

struct NegoneSettings {
    bool edge_enabled = true;
    QString edge = QStringLiteral("left");  // left | right
    int dwell_ms = 350;                     // 200..1000
    bool suppress_fullscreen = true;
    bool edge_while_dragging = true;        // allow edge reveal while dragging files

    bool hotkey_enabled = true;
    QString hotkey = QStringLiteral("Ctrl+Alt+N");

    bool preview_without_focus = true;
    bool hide_on_leave = true;
    bool hide_on_focus_loss = true;
    bool animations = true;

    int width = 440;  // 360..1200 dp; min may rise with grid columns
    QString theme = QStringLiteral("system");  // system | light | dark

    QString background;  // local image path; empty = theme background
    QString background_fit = QStringLiteral("cover");  // cover | contain | stretch
    int background_dim = 35;  // 0..80 theme-colored scrim strength
    int background_blur = 0;  // 0..30 px blur applied to the background image
    int background_edge_fade = 92;  // 0..100 top/bottom scrim opacity

    bool tile_glass = false;  // frosted-glass tile backgrounds
    int tile_glass_opacity = 60;  // 20..100 glass tint strength

    bool site_icons = true;  // fetch website favicons in website widgets
};

class NegoneSettingsStore {
public:
    explicit NegoneSettingsStore(QString path);

    bool load(QString* error = nullptr);
    bool save(QString* error = nullptr) const;

    [[nodiscard]] NegoneSettings& data() { return data_; }
    [[nodiscard]] const NegoneSettings& data() const { return data_; }
    [[nodiscard]] const QString& path() const { return path_; }

private:
    QString path_;
    NegoneSettings data_;
    QJsonObject raw_;
};

}  // namespace fennec::negone
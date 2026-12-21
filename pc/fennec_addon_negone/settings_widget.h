// Settings surface shared by the host's "附加组件 → 配置" dialog and the panel's own
// settings button. Edits are applied immediately; the add-on validates the hotkey.
#pragma once

#include <QWidget>

#include <functional>

#include "negone_settings.h"

class QCheckBox;
class QComboBox;
class QPushButton;
class QKeySequenceEdit;
class QLabel;
class QSlider;
class QSpinBox;

namespace fennec::addon {
class IFaviconService;
}

namespace fennec::negone {

class NegoneSettingsWidget final : public QWidget {
public:
    using ApplyFn = std::function<QString()>;
    using ManageFn = std::function<void()>;

    NegoneSettingsWidget(NegoneSettingsStore* store, int min_width, ApplyFn apply,
                         fennec::addon::IFaviconService* favicons,
                         QWidget* parent = nullptr, ManageFn manage = {});

    // Used when activation already failed to register the configured hotkey.
    void showExternalError(const QString& error);

private:
    void syncFromSettings();
    void commit();
    void refreshFaviconCacheStats();

    NegoneSettingsStore* store_ = nullptr;
    int min_width_ = 360;
    ApplyFn apply_;
    ManageFn manage_;
    fennec::addon::IFaviconService* favicons_ = nullptr;
    QCheckBox* edge_enabled_ = nullptr;
    QComboBox* edge_ = nullptr;
    QSpinBox* dwell_ = nullptr;
    QCheckBox* suppress_fullscreen_ = nullptr;
    QCheckBox* edge_while_dragging_ = nullptr;
    QCheckBox* hotkey_enabled_ = nullptr;
    QKeySequenceEdit* hotkey_ = nullptr;
    QCheckBox* preview_without_focus_ = nullptr;
    QCheckBox* hide_on_leave_ = nullptr;
    QCheckBox* hide_on_focus_loss_ = nullptr;
    QCheckBox* animations_ = nullptr;
    QSlider* width_ = nullptr;
    QLabel* width_value_ = nullptr;
    QComboBox* theme_ = nullptr;
    QString background_path_;
    QLabel* background_name_ = nullptr;
    QComboBox* background_fit_ = nullptr;
    QSlider* background_dim_ = nullptr;
    QLabel* background_dim_value_ = nullptr;
    QSlider* background_blur_ = nullptr;
    QLabel* background_blur_value_ = nullptr;
    QSlider* background_edge_fade_ = nullptr;
    QLabel* background_edge_fade_value_ = nullptr;
    QCheckBox* tile_glass_ = nullptr;
    QSlider* tile_glass_opacity_ = nullptr;
    QLabel* tile_glass_opacity_value_ = nullptr;
    QCheckBox* site_icons_ = nullptr;
    QLabel* favicon_cache_stats_ = nullptr;
    QPushButton* favicon_cache_clear_ = nullptr;
    QLabel* status_ = nullptr;
};

}  // namespace fennec::negone
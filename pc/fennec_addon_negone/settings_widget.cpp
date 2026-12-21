#include "settings_widget.h"

#include <QCheckBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QComboBox>
#include <QFont>
#include <QImageReader>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QKeySequenceEdit>
#include <QPushButton>
#include <QLabel>
#include <QSignalBlocker>
#include <QSlider>
#include <QSizePolicy>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

#include "negone_layout.h"
#include "fennec/addon/addon_api.h"

namespace fennec::negone {
namespace {

QLabel* section_label(const QString& text, QWidget* parent) {
    auto* label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("negoneSettingsSection"));
    QFont font = label->font();
    font.setBold(true);
    label->setFont(font);
    return label;
}

QCheckBox* make_check(const QString& text, const QString& name, const QString& accessible,
                      QWidget* parent) {
    auto* check = new QCheckBox(text, parent);
    check->setObjectName(name);
    check->setAccessibleName(accessible);
    return check;
}

}  // namespace

NegoneSettingsWidget::NegoneSettingsWidget(NegoneSettingsStore* store, int min_width,
                                           ApplyFn apply,
                                           fennec::addon::IFaviconService* favicons,
                                           QWidget* parent, ManageFn manage)
    : QWidget(parent),
      store_(store),
      min_width_(min_width),
      apply_(std::move(apply)),
      manage_(std::move(manage)),
      favicons_(favicons) {
    setObjectName(QStringLiteral("negoneSettingsWidget"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    layout->setSpacing(10);

    auto* intro = new QLabel(
        QStringLiteral("负一屏由独立组件加载。关闭后主程序不再注册快捷键、"
                       "不会轮询鼠标，也不会创建面板窗口。"),
        this);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    layout->addWidget(section_label(QStringLiteral("触发"), this));
    edge_enabled_ = make_check(QStringLiteral("鼠标移到屏幕边缘时打开"),
                               QStringLiteral("negoneEdgeEnabled"),
                               QStringLiteral("鼠标移到屏幕边缘时打开"), this);
    layout->addWidget(edge_enabled_);
    auto* edge_row = new QHBoxLayout();
    edge_row->setContentsMargins(24, 0, 0, 0);
    edge_row->addWidget(new QLabel(QStringLiteral("停靠边缘"), this));
    edge_ = new QComboBox(this);
    edge_->setObjectName(QStringLiteral("negoneEdgeCombo"));
    edge_->setAccessibleName(QStringLiteral("停靠边缘"));
    edge_->addItem(QStringLiteral("屏幕左缘"), QStringLiteral("left"));
    edge_->addItem(QStringLiteral("屏幕右缘"), QStringLiteral("right"));
    edge_row->addWidget(edge_);
    edge_row->addSpacing(12);
    edge_row->addWidget(new QLabel(QStringLiteral("停留"), this));
    dwell_ = new QSpinBox(this);
    dwell_->setObjectName(QStringLiteral("negoneDwellSpin"));
    dwell_->setAccessibleName(QStringLiteral("边缘停留时间"));
    dwell_->setRange(200, 1000);
    dwell_->setSingleStep(50);
    dwell_->setSuffix(QStringLiteral(" ms"));
    edge_row->addWidget(dwell_);
    edge_row->addStretch(1);
    layout->addLayout(edge_row);
    suppress_fullscreen_ = make_check(
        QStringLiteral("全屏应用/游戏时不触发悬停"), QStringLiteral("negoneFullscreenCheck"),
        QStringLiteral("全屏应用或游戏时不触发悬停"), this);
    layout->addWidget(suppress_fullscreen_);
    edge_while_dragging_ = make_check(
        QStringLiteral("拖动文件时也可从边缘展开"), QStringLiteral("negoneEdgeDragCheck"),
        QStringLiteral("拖动文件时也可从边缘展开"), this);
    edge_while_dragging_->setToolTip(
        QStringLiteral("按住鼠标拖拽文件到屏幕边缘时，多停留约 0.35 秒再展开；"
                       "拖拽窗口经过边缘时可能误触，可关闭。"));
    layout->addWidget(edge_while_dragging_);

    layout->addWidget(section_label(QStringLiteral("全局快捷键"), this));
    hotkey_enabled_ = make_check(QStringLiteral("启用全局快捷键"),
                                 QStringLiteral("negoneHotkeyEnabled"),
                                 QStringLiteral("启用全局快捷键"), this);
    layout->addWidget(hotkey_enabled_);
    auto* hotkey_row = new QHBoxLayout();
    hotkey_row->setContentsMargins(24, 0, 0, 0);
    hotkey_ = new QKeySequenceEdit(this);
    hotkey_->setObjectName(QStringLiteral("negoneHotkeyEdit"));
    hotkey_->setAccessibleName(QStringLiteral("负一屏快捷键"));
    hotkey_->setMaximumSequenceLength(1);
    hotkey_row->addWidget(hotkey_, 1);
    layout->addLayout(hotkey_row);

    layout->addWidget(section_label(QStringLiteral("行为与外观"), this));
    preview_without_focus_ = make_check(
        QStringLiteral("悬停预览不抢焦点"), QStringLiteral("negonePreviewCheck"),
        QStringLiteral("悬停预览不抢焦点"), this);
    hide_on_leave_ = make_check(QStringLiteral("鼠标离开后自动收起"),
                                QStringLiteral("negoneHideLeaveCheck"),
                                QStringLiteral("鼠标离开后自动收起"), this);
    hide_on_focus_loss_ = make_check(QStringLiteral("失去焦点后自动收起"),
                                     QStringLiteral("negoneHideFocusCheck"),
                                     QStringLiteral("失去焦点后自动收起"), this);
    animations_ = make_check(QStringLiteral("启用滑入/滑出动画"),
                             QStringLiteral("negoneAnimationsCheck"),
                             QStringLiteral("启用滑入滑出动画"), this);
    layout->addWidget(preview_without_focus_);
    layout->addWidget(hide_on_leave_);
    layout->addWidget(hide_on_focus_loss_);
    layout->addWidget(animations_);

    auto* width_row = new QHBoxLayout();
    width_row->addWidget(new QLabel(QStringLiteral("面板宽度"), this));
    width_ = new QSlider(Qt::Horizontal, this);
    width_->setObjectName(QStringLiteral("negoneWidthSlider"));
    width_->setAccessibleName(QStringLiteral("面板宽度"));
    width_->setRange(min_width_, NegoneLayout::kMaxPanelWidth);
    width_->setSingleStep(10);
    width_value_ = new QLabel(this);
    width_value_->setObjectName(QStringLiteral("negoneWidthValue"));
    width_row->addWidget(width_, 1);
    width_row->addWidget(width_value_);
    layout->addLayout(width_row);

    auto* theme_row = new QHBoxLayout();
    theme_row->addWidget(new QLabel(QStringLiteral("主题"), this));
    theme_ = new QComboBox(this);
    theme_->setObjectName(QStringLiteral("negoneThemeCombo"));
    theme_->setAccessibleName(QStringLiteral("负一屏主题"));
    theme_->addItem(QStringLiteral("跟随主程序"), QStringLiteral("system"));
    theme_->addItem(QStringLiteral("浅色"), QStringLiteral("light"));
    theme_->addItem(QStringLiteral("深色"), QStringLiteral("dark"));
    theme_row->addWidget(theme_);
    theme_row->addStretch(1);
    layout->addLayout(theme_row);

    layout->addWidget(section_label(QStringLiteral("背景图片"), this));
    auto* background_row = new QHBoxLayout();
    background_row->setSpacing(6);
    background_row->addWidget(new QLabel(QStringLiteral("图片"), this));
    background_name_ = new QLabel(QStringLiteral("未设置"), this);
    background_name_->setObjectName(QStringLiteral("negoneBackgroundName"));
    background_name_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    background_row->addWidget(background_name_, 1);
    auto* choose = new QPushButton(QStringLiteral("选择…"), this);
    choose->setObjectName(QStringLiteral("negoneBackgroundChoose"));
    choose->setAccessibleName(QStringLiteral("选择背景图片"));
    choose->setCursor(Qt::PointingHandCursor);
    auto* clear = new QPushButton(QStringLiteral("清除"), this);
    clear->setObjectName(QStringLiteral("negoneBackgroundClear"));
    clear->setAccessibleName(QStringLiteral("清除背景图片"));
    clear->setCursor(Qt::PointingHandCursor);
    background_row->addWidget(choose);
    background_row->addWidget(clear);
    layout->addLayout(background_row);

    auto* fit_row = new QHBoxLayout();
    fit_row->addWidget(new QLabel(QStringLiteral("填充方式"), this));
    background_fit_ = new QComboBox(this);
    background_fit_->setObjectName(QStringLiteral("negoneBackgroundFit"));
    background_fit_->setAccessibleName(QStringLiteral("背景填充方式"));
    background_fit_->addItem(QStringLiteral("填充（裁剪）"), QStringLiteral("cover"));
    background_fit_->addItem(QStringLiteral("适应（留白）"), QStringLiteral("contain"));
    background_fit_->addItem(QStringLiteral("拉伸"), QStringLiteral("stretch"));
    fit_row->addWidget(background_fit_);
    fit_row->addStretch(1);
    layout->addLayout(fit_row);

    auto* dim_row = new QHBoxLayout();
    dim_row->addWidget(new QLabel(QStringLiteral("背景遮罩"), this));
    background_dim_ = new QSlider(Qt::Horizontal, this);
    background_dim_->setObjectName(QStringLiteral("negoneBackgroundDim"));
    background_dim_->setAccessibleName(QStringLiteral("背景遮罩"));
    background_dim_->setRange(0, 80);
    background_dim_->setSingleStep(5);
    background_dim_value_ = new QLabel(this);
    background_dim_value_->setObjectName(QStringLiteral("negoneBackgroundDimValue"));
    dim_row->addWidget(background_dim_, 1);
    dim_row->addWidget(background_dim_value_);
    layout->addLayout(dim_row);

    auto* blur_row = new QHBoxLayout();
    blur_row->addWidget(new QLabel(QStringLiteral("背景虚化"), this));
    background_blur_ = new QSlider(Qt::Horizontal, this);
    background_blur_->setObjectName(QStringLiteral("negoneBackgroundBlur"));
    background_blur_->setAccessibleName(QStringLiteral("背景虚化"));
    background_blur_->setRange(0, 30);
    background_blur_->setSingleStep(1);
    background_blur_value_ = new QLabel(this);
    background_blur_value_->setObjectName(QStringLiteral("negoneBackgroundBlurValue"));
    blur_row->addWidget(background_blur_, 1);
    blur_row->addWidget(background_blur_value_);
    layout->addLayout(blur_row);

    auto* edge_fade_row = new QHBoxLayout();
    edge_fade_row->addWidget(new QLabel(QStringLiteral("上下渐变透明度"), this));
    background_edge_fade_ = new QSlider(Qt::Horizontal, this);
    background_edge_fade_->setObjectName(
        QStringLiteral("negoneBackgroundEdgeFade"));
    background_edge_fade_->setAccessibleName(QStringLiteral("上下渐变透明度"));
    background_edge_fade_->setRange(0, 100);
    background_edge_fade_->setSingleStep(5);
    background_edge_fade_value_ = new QLabel(this);
    background_edge_fade_value_->setObjectName(
        QStringLiteral("negoneBackgroundEdgeFadeValue"));
    edge_fade_row->addWidget(background_edge_fade_, 1);
    edge_fade_row->addWidget(background_edge_fade_value_);
    layout->addLayout(edge_fade_row);

    layout->addWidget(section_label(QStringLiteral("磁贴效果"), this));
    tile_glass_ = make_check(QStringLiteral("磁贴毛玻璃背景"),
                             QStringLiteral("negoneTileGlassCheck"),
                             QStringLiteral("磁贴毛玻璃背景"), this);
    layout->addWidget(tile_glass_);
    auto* glass_row = new QHBoxLayout();
    glass_row->addWidget(new QLabel(QStringLiteral("玻璃不透明度"), this));
    tile_glass_opacity_ = new QSlider(Qt::Horizontal, this);
    tile_glass_opacity_->setObjectName(QStringLiteral("negoneTileGlassOpacity"));
    tile_glass_opacity_->setAccessibleName(QStringLiteral("玻璃不透明度"));
    tile_glass_opacity_->setRange(20, 100);
    tile_glass_opacity_->setSingleStep(5);
    tile_glass_opacity_value_ = new QLabel(this);
    tile_glass_opacity_value_->setObjectName(
        QStringLiteral("negoneTileGlassOpacityValue"));
    glass_row->addWidget(tile_glass_opacity_, 1);
    glass_row->addWidget(tile_glass_opacity_value_);
    layout->addLayout(glass_row);

    layout->addWidget(section_label(QStringLiteral("网站图标"), this));
    site_icons_ = make_check(QStringLiteral("自动获取网站图标"),
                             QStringLiteral("negoneSiteIconsCheck"),
                             QStringLiteral("自动获取网站图标"), this);
    site_icons_->setToolTip(
        QStringLiteral("只按域名请求 favicon.ico 并读取站点首页的图标声明；"
                       "不发送完整书签路径、Cookie 或 Referer。"));
    layout->addWidget(site_icons_);
    auto* favicon_row = new QHBoxLayout();
    favicon_row->setSpacing(6);
    favicon_cache_stats_ = new QLabel(this);
    favicon_cache_stats_->setObjectName(QStringLiteral("negoneFaviconCacheStats"));
    favicon_cache_stats_->setAccessibleName(QStringLiteral("网站图标缓存统计"));
    favicon_cache_stats_->setSizePolicy(QSizePolicy::Ignored,
                                        QSizePolicy::Preferred);
    favicon_row->addWidget(favicon_cache_stats_, 1);
    favicon_cache_clear_ = new QPushButton(QStringLiteral("清除缓存"), this);
    favicon_cache_clear_->setObjectName(QStringLiteral("negoneFaviconCacheClear"));
    favicon_cache_clear_->setAccessibleName(QStringLiteral("清除网站图标缓存"));
    favicon_cache_clear_->setCursor(Qt::PointingHandCursor);
    favicon_cache_clear_->setEnabled(favicons_ != nullptr);
    favicon_row->addWidget(favicon_cache_clear_);
    layout->addLayout(favicon_row);
    auto* favicon_hint = new QLabel(
        QStringLiteral("缓存由所有附加组件共享；关闭开关后负一屏不再请求或显示站点图标。"),
        this);
    favicon_hint->setWordWrap(true);
    layout->addWidget(favicon_hint);

    status_ = new QLabel(this);
    status_->setObjectName(QStringLiteral("negoneSettingsStatus"));
    status_->setWordWrap(true);
    layout->addWidget(section_label(QStringLiteral("自定义组件"), this));
    auto* manage_hint = new QLabel(
        QStringLiteral("从文件夹或 ZIP 导入声明式组件包；导入后需确认权限才能启用。"),
        this);
    manage_hint->setWordWrap(true);
    layout->addWidget(manage_hint);
    auto* manage_button = new QPushButton(QStringLiteral("管理组件包…"), this);
    manage_button->setObjectName(QStringLiteral("negoneManagePackages"));
    manage_button->setAccessibleName(QStringLiteral("管理组件包"));
    manage_button->setCursor(Qt::PointingHandCursor);
    manage_button->setEnabled(static_cast<bool>(manage_));
    connect(manage_button, &QPushButton::clicked, this, [this]() {
        if (manage_) manage_();
    });
    layout->addWidget(manage_button);

    layout->addWidget(status_);
    layout->addStretch(1);

    syncFromSettings();

    connect(edge_enabled_, &QCheckBox::toggled, this, [this](bool on) {
        edge_->setEnabled(on);
        dwell_->setEnabled(on);
        suppress_fullscreen_->setEnabled(on);
        edge_while_dragging_->setEnabled(on);
        commit();
    });
    connect(edge_, &QComboBox::currentIndexChanged, this, [this](int) { commit(); });
    connect(dwell_, &QSpinBox::valueChanged, this, [this](int) { commit(); });
    connect(suppress_fullscreen_, &QCheckBox::toggled, this, [this](bool) { commit(); });
    connect(edge_while_dragging_, &QCheckBox::toggled, this, [this](bool) { commit(); });
    connect(hotkey_enabled_, &QCheckBox::toggled, this, [this](bool on) {
        hotkey_->setEnabled(on);
        commit();
    });
    connect(hotkey_, &QKeySequenceEdit::editingFinished, this, [this]() { commit(); });
    connect(preview_without_focus_, &QCheckBox::toggled, this, [this](bool) { commit(); });
    connect(hide_on_leave_, &QCheckBox::toggled, this, [this](bool) { commit(); });
    connect(hide_on_focus_loss_, &QCheckBox::toggled, this, [this](bool) { commit(); });
    connect(animations_, &QCheckBox::toggled, this, [this](bool) { commit(); });
    connect(width_, &QSlider::valueChanged, this, [this](int value) {
        width_value_->setText(QStringLiteral("%1 dp").arg(value));
        commit();
    });
    connect(theme_, &QComboBox::currentIndexChanged, this, [this](int) { commit(); });
    connect(choose, &QPushButton::clicked, this, [this]() {
        const QString start = background_path_.isEmpty()
                                  ? QString()
                                  : QFileInfo(background_path_).absolutePath();
        const QString path = QFileDialog::getOpenFileName(
            this, QStringLiteral("选择背景图片"), start,
            QStringLiteral("图片 (*.png *.jpg *.jpeg *.bmp *.webp *.gif);;"
                           "所有文件 (*.*)"));
        if (path.isEmpty()) return;
        QImageReader reader(path);
        if (!reader.canRead()) {
            status_->setText(QStringLiteral("背景图片无法读取"));
            return;
        }
        background_path_ = path;
        commit();
    });
    connect(clear, &QPushButton::clicked, this, [this]() {
        background_path_.clear();
        commit();
    });
    connect(background_fit_, &QComboBox::currentIndexChanged, this,
            [this](int) { commit(); });
    connect(background_dim_, &QSlider::valueChanged, this, [this](int value) {
        background_dim_value_->setText(QStringLiteral("%1%").arg(value));
        commit();
    });
    connect(background_blur_, &QSlider::valueChanged, this, [this](int value) {
        background_blur_value_->setText(QStringLiteral("%1 px").arg(value));
        commit();
    });
    connect(background_edge_fade_, &QSlider::valueChanged, this, [this](int value) {
        background_edge_fade_value_->setText(QStringLiteral("%1%").arg(value));
        commit();
    });
    connect(tile_glass_, &QCheckBox::toggled, this, [this](bool on) {
        tile_glass_opacity_->setEnabled(on);
        commit();
    });
    connect(tile_glass_opacity_, &QSlider::valueChanged, this, [this](int value) {
        tile_glass_opacity_value_->setText(QStringLiteral("%1%").arg(value));
        commit();
    });
    connect(site_icons_, &QCheckBox::toggled, this, [this](bool) { commit(); });
    connect(favicon_cache_clear_, &QPushButton::clicked, this, [this]() {
        if (favicons_ == nullptr) return;
        favicons_->clear_cache();
        refreshFaviconCacheStats();
        status_->setText(QStringLiteral("已清除网站图标缓存"));
    });
}

void NegoneSettingsWidget::showExternalError(const QString& error) {
    if (status_ != nullptr && !error.isEmpty()) {
        status_->setText(error);
    }
}

void NegoneSettingsWidget::syncFromSettings() {
    if (store_ == nullptr) return;
    const auto& s = store_->data();
    {
        const QSignalBlocker block(edge_enabled_);
        edge_enabled_->setChecked(s.edge_enabled);
    }
    edge_->setCurrentIndex(s.edge == QStringLiteral("right") ? 1 : 0);
    edge_->setEnabled(s.edge_enabled);
    dwell_->setValue(s.dwell_ms);
    dwell_->setEnabled(s.edge_enabled);
    {
        const QSignalBlocker block(suppress_fullscreen_);
        suppress_fullscreen_->setChecked(s.suppress_fullscreen);
        suppress_fullscreen_->setEnabled(s.edge_enabled);
    }
    {
        const QSignalBlocker block(edge_while_dragging_);
        edge_while_dragging_->setChecked(s.edge_while_dragging);
        edge_while_dragging_->setEnabled(s.edge_enabled);
    }
    {
        const QSignalBlocker block(hotkey_enabled_);
        hotkey_enabled_->setChecked(s.hotkey_enabled);
    }
    hotkey_->setKeySequence(QKeySequence(s.hotkey));
    hotkey_->setEnabled(s.hotkey_enabled);
    {
        const QSignalBlocker block(preview_without_focus_);
        preview_without_focus_->setChecked(s.preview_without_focus);
    }
    {
        const QSignalBlocker block(hide_on_leave_);
        hide_on_leave_->setChecked(s.hide_on_leave);
    }
    {
        const QSignalBlocker block(hide_on_focus_loss_);
        hide_on_focus_loss_->setChecked(s.hide_on_focus_loss);
    }
    {
        const QSignalBlocker block(animations_);
        animations_->setChecked(s.animations);
    }
    const int display_width = std::clamp(s.width, min_width_, NegoneLayout::kMaxPanelWidth);
    width_->setValue(display_width);
    width_value_->setText(QStringLiteral("%1 dp").arg(display_width));
    theme_->setCurrentIndex(s.theme == QStringLiteral("light") ? 1
                                                              : s.theme == QStringLiteral("dark") ? 2 : 0);
    background_path_ = s.background;
    background_name_->setText(background_path_.isEmpty()
                                  ? QStringLiteral("未设置")
                                  : QFileInfo(background_path_).fileName());
    background_name_->setToolTip(background_path_);
    background_fit_->setCurrentIndex(
        s.background_fit == QStringLiteral("contain")
            ? 1
            : s.background_fit == QStringLiteral("stretch") ? 2 : 0);
    background_dim_->setValue(s.background_dim);
    background_dim_value_->setText(QStringLiteral("%1%").arg(s.background_dim));
    background_blur_->setValue(s.background_blur);
    background_blur_value_->setText(QStringLiteral("%1 px").arg(s.background_blur));
    background_edge_fade_->setValue(s.background_edge_fade);
    background_edge_fade_value_->setText(
        QStringLiteral("%1%").arg(s.background_edge_fade));
    tile_glass_->setChecked(s.tile_glass);
    tile_glass_opacity_->setValue(s.tile_glass_opacity);
    tile_glass_opacity_value_->setText(QStringLiteral("%1%").arg(s.tile_glass_opacity));
    tile_glass_opacity_->setEnabled(s.tile_glass);
    {
        const QSignalBlocker block(site_icons_);
        site_icons_->setChecked(s.site_icons);
    }
    refreshFaviconCacheStats();
    status_->clear();
}

void NegoneSettingsWidget::refreshFaviconCacheStats() {
    if (favicon_cache_stats_ == nullptr) return;
    if (favicons_ == nullptr) {
        favicon_cache_stats_->setText(QStringLiteral("缓存：宿主不支持"));
        if (favicon_cache_clear_ != nullptr) favicon_cache_clear_->setEnabled(false);
        return;
    }
    const fennec::addon::FaviconStats stats = favicons_->stats();
    QString bytes;
    if (stats.bytes < 1024) {
        bytes = QStringLiteral("%1 B").arg(stats.bytes);
    } else if (stats.bytes < 1024 * 1024) {
        bytes = QStringLiteral("%1 KB").arg(stats.bytes / 1024);
    } else {
        bytes = QStringLiteral("%1 MB").arg(
            static_cast<double>(stats.bytes) / (1024.0 * 1024.0), 0, 'f', 1);
    }
    favicon_cache_stats_->setText(
        QStringLiteral("缓存：%1 项 · %2").arg(stats.entries).arg(bytes));
    if (favicon_cache_clear_ != nullptr) {
        favicon_cache_clear_->setEnabled(stats.entries > 0);
    }
}

void NegoneSettingsWidget::commit() {
    if (store_ == nullptr) return;
    auto& s = store_->data();
    s.edge_enabled = edge_enabled_->isChecked();
    s.edge = edge_->currentData().toString();
    s.dwell_ms = dwell_->value();
    s.suppress_fullscreen = suppress_fullscreen_->isChecked();
    s.edge_while_dragging = edge_while_dragging_->isChecked();
    s.hotkey_enabled = hotkey_enabled_->isChecked();
    const QKeySequence sequence = hotkey_->keySequence();
    s.hotkey = sequence.toString(QKeySequence::PortableText);
    s.preview_without_focus = preview_without_focus_->isChecked();
    s.hide_on_leave = hide_on_leave_->isChecked();
    s.hide_on_focus_loss = hide_on_focus_loss_->isChecked();
    s.animations = animations_->isChecked();
    s.width = std::clamp(width_->value(), min_width_, NegoneLayout::kMaxPanelWidth);
    s.theme = theme_->currentData().toString();
    s.background = background_path_;
    s.background_fit = background_fit_->currentData().toString();
    s.background_dim = background_dim_->value();
    s.background_blur = background_blur_->value();
    s.background_edge_fade = background_edge_fade_->value();
    s.tile_glass = tile_glass_->isChecked();
    s.tile_glass_opacity = tile_glass_opacity_->value();
    s.site_icons = site_icons_->isChecked();

    QString error;
    if (!store_->save(&error)) {
        status_->setText(QStringLiteral("保存失败：%1").arg(error));
        return;
    }
    if (apply_) {
        error = apply_();
    }
    status_->setText(error.isEmpty() ? QStringLiteral("已保存并立即生效")
                                     : QStringLiteral("已保存，但：%1").arg(error));
}

}  // namespace fennec::negone
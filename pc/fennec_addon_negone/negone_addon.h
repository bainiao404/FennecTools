// Self-contained negative-one-screen add-on. This file is compiled only into the
// add-on DLL; the main program never includes it.
#pragma once

#include <QObject>
#include <QString>

#include <memory>

#include "fennec/addon/addon_api.h"

class QScreen;
class QTimer;
class QWidget;

namespace fennec::negone {

class GlobalHotkey;
class NegoneLayoutStore;
class NegoneSettingsStore;
class PanelWindow;
class WidgetPackageManager;
class WidgetRegistry;

class NegoneAddon final : public QObject, public fennec::addon::IAddon {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "com.simpletouch.st.Addon/1.0" FILE "negone.json")
    Q_INTERFACES(fennec::addon::IAddon)

public:
    NegoneAddon();
    ~NegoneAddon() override;

    bool initialize(fennec::addon::IHostServices* services, QString* error) override;
    bool activate(QString* error) override;
    void deactivate() override;
    void shutdown() override;

    QWidget* createSettingsWidget(QWidget* parent) override;
    [[nodiscard]] bool hasSurface() const override { return true; }
    void showSurface() override;

private:
    void createPanel();
    void destroyPanel();
    void applySettings();
    [[nodiscard]] QString applySettingsWithError();
    [[nodiscard]] bool resolveDarkTheme() const;
    void startEdgeTimer();
    void stopEdgeTimer();
    void onEdgeTick();
    void ensureHotkey();
    void registerHotkey();
    void showSettingsDialog(QWidget* parent);
    void showPackageManagerDialog(QWidget* parent);
    [[nodiscard]] QScreen* cursorScreen() const;

    fennec::addon::IHostServices* services_ = nullptr;
    std::unique_ptr<NegoneSettingsStore> settings_;
    std::unique_ptr<NegoneLayoutStore> layout_;
    std::unique_ptr<WidgetRegistry> widgets_;
    std::unique_ptr<WidgetPackageManager> packages_;
    PanelWindow* panel_ = nullptr;
    GlobalHotkey* hotkey_ = nullptr;
    QTimer* edge_timer_ = nullptr;
    fennec::addon::SubscriptionId theme_subscription_ = 0;

    bool active_ = false;
    bool host_dark_ = false;
    bool edge_armed_ = true;
    bool drag_button_down_ = false;
    qint64 hover_since_ms_ = -1;
    qint64 cooldown_until_ms_ = 0;
    QString hotkey_error_;
    QString hotkey_registered_;
};

}  // namespace fennec::negone
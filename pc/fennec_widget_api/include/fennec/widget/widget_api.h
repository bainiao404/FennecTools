// Stable native widget SDK (v1). Providers are Qt plugins loaded by the negative
// one screen add-on. The DLL is trusted code: it runs in the host process with the
// same privileges as the main application. Never load untrusted native packages.
#pragma once

#include <QJsonObject>
#include <QString>
#include <QtGlobal>
#include <QtPlugin>

class QWidget;

namespace fennec::addon {
class IHostServices;
}

namespace fennec::widget {

inline constexpr int kApiVersion = 1;
inline constexpr const char* kProviderIid = "com.simpletouch.st.WidgetProvider/1.0";

// Per-widget host context. Valid from createWidget() until the returned widget is
// destroyed. updateConfig() asks the host to persist new config for this tile.
class IWidgetHost {
public:
    virtual ~IWidgetHost() = default;

    [[nodiscard]] virtual fennec::addon::IHostServices* services() const = 0;
    [[nodiscard]] virtual QString packageDir() const = 0;
    [[nodiscard]] virtual QString dataDir() const = 0;
    [[nodiscard]] virtual bool dark() const = 0;
    virtual void updateConfig(const QJsonObject& config) = 0;
    virtual void toast(const QString& text) = 0;
};

class IWidgetProvider {
public:
    virtual ~IWidgetProvider() = default;

    [[nodiscard]] virtual int apiVersion() const = 0;
    virtual QWidget* createWidget(const QString& type, const QJsonObject& config,
                                  IWidgetHost* host, QWidget* parent) = 0;
};

}  // namespace fennec::widget

Q_DECLARE_INTERFACE(fennec::widget::IWidgetProvider, "com.simpletouch.st.WidgetProvider/1.0")
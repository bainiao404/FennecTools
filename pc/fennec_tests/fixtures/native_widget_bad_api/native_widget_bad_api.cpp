#include <QJsonObject>
#include <QLabel>
#include <QWidget>

#include "fennec/widget/widget_api.h"

class NativeBadApiProvider final : public QObject, public fennec::widget::IWidgetProvider {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "com.simpletouch.st.WidgetProvider/1.0" FILE "provider.json")
    Q_INTERFACES(fennec::widget::IWidgetProvider)

public:
    [[nodiscard]] int apiVersion() const override { return 999; }

    QWidget* createWidget(const QString& type, const QJsonObject& config,
                          fennec::widget::IWidgetHost* host, QWidget* parent) override {
        Q_UNUSED(type);
        Q_UNUSED(config);
        Q_UNUSED(host);
        return new QLabel(QStringLiteral("不应被加载"), parent);
    }
};

#include "native_widget_bad_api.moc"
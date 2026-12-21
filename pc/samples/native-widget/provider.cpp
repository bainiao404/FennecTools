#include <QJsonObject>
#include <QLabel>
#include <QVBoxLayout>
#include <QWidget>

#include "fennec/widget/widget_api.h"

class HelloProvider final : public QObject, public fennec::widget::IWidgetProvider {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "com.simpletouch.st.WidgetProvider/1.0" FILE "provider.json")
    Q_INTERFACES(fennec::widget::IWidgetProvider)

public:
    [[nodiscard]] int apiVersion() const override { return fennec::widget::kApiVersion; }

    QWidget* createWidget(const QString& type, const QJsonObject& config,
                          fennec::widget::IWidgetHost* host, QWidget* parent) override {
        Q_UNUSED(config);
        auto* widget = new QWidget(parent);
        auto* layout = new QVBoxLayout(widget);
        layout->setContentsMargins(0, 0, 0, 0);
        auto* title = new QLabel(QStringLiteral("原生 Hello"), widget);
        title->setObjectName(QStringLiteral("nativeHelloTitle"));
        layout->addWidget(title);
        auto* detail = new QLabel(type, widget);
        detail->setObjectName(QStringLiteral("negoneHostSecondary"));
        layout->addWidget(detail);
        if (host != nullptr) {
            auto* data = new QLabel(QStringLiteral("data: ") + host->dataDir(), widget);
            data->setObjectName(QStringLiteral("negoneHostSecondary"));
            layout->addWidget(data);
        }
        layout->addStretch(1);
        return widget;
    }
};

#include "provider.moc"
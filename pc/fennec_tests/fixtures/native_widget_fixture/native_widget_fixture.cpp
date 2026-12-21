#include <QJsonObject>
#include <QLabel>
#include <QVBoxLayout>
#include <QWidget>

#include "fennec/widget/widget_api.h"

class NativeDemoProvider final : public QObject, public fennec::widget::IWidgetProvider {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "com.simpletouch.st.WidgetProvider/1.0" FILE "provider.json")
    Q_INTERFACES(fennec::widget::IWidgetProvider)

public:
    [[nodiscard]] int apiVersion() const override { return fennec::widget::kApiVersion; }

    QWidget* createWidget(const QString& type, const QJsonObject& config,
                          fennec::widget::IWidgetHost* host, QWidget* parent) override {
        auto* widget = new QWidget(parent);
        auto* layout = new QVBoxLayout(widget);
        layout->setContentsMargins(0, 0, 0, 0);
        auto* label = new QLabel(QStringLiteral("原生组件已加载"), widget);
        label->setObjectName(QStringLiteral("negoneNativeDemoLabel"));
        label->setAccessibleName(QStringLiteral("原生组件已加载"));
        label->setWordWrap(true);
        layout->addWidget(label);
        auto* type_label = new QLabel(type, widget);
        type_label->setObjectName(QStringLiteral("negoneHostSecondary"));
        type_label->setWordWrap(true);
        layout->addWidget(type_label);
        layout->addStretch(1);
        if (host != nullptr) {
            widget->setToolTip(QStringLiteral("data: %1").arg(host->dataDir()));
        }
        Q_UNUSED(config);
        return widget;
    }
};

#include "native_widget_fixture.moc"
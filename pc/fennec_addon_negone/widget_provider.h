// UI-side provider contract: a family of widget types and the function that
// creates their content widget. Built-ins and user packages share this seam.
#pragma once

#include <QJsonObject>
#include <QString>
#include <QVector>

#include "widget_context.h"

class QWidget;

namespace fennec::negone {

class WidgetProvider {
public:
    virtual ~WidgetProvider() = default;

    [[nodiscard]] virtual QVector<QString> types() const = 0;
    virtual QWidget* create(const QString& type, const QJsonObject& config,
                            const WidgetEnvironment& environment,
                            WidgetConfigUpdate update, QWidget* parent) = 0;
};

}  // namespace fennec::negone
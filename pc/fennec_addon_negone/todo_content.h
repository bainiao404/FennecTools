#pragma once

#include <QJsonObject>
#include <QWidget>

#include "widget_context.h"

namespace fennec::negone {

QWidget* create_todo_content(const WidgetEnvironment& environment, QJsonObject config,
                             WidgetConfigUpdate update, QWidget* parent);

}  // namespace fennec::negone
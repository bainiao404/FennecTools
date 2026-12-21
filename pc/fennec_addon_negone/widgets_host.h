// Host-bridge cards. All data comes through IHostServices JSON queries/events; the
// add-on never includes fennec_host controllers.
#pragma once

#include <QJsonObject>
#include <QString>
#include <QWidget>

#include "widget_context.h"

namespace fennec::negone {

[[nodiscard]] bool is_host_widget_type(const QString& type);
[[nodiscard]] QWidget* create_host_widget_content(const QString& type,
                                                  const QJsonObject& config,
                                                  const WidgetEnvironment& environment,
                                                  WidgetConfigUpdate update,
                                                  QWidget* parent);

}  // namespace fennec::negone
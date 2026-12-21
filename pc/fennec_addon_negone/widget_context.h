// Shared per-card environment. Cards receive copies of config and report changes;
// they never retain pointers into the layout vector.
#pragma once

#include <QJsonObject>
#include <QPoint>
#include <QString>
#include <QWidget>

#include <functional>

namespace fennec::addon {
class IHostServices;
class IFaviconService;
}

namespace fennec::negone {

class WidgetRegistry;

struct WidgetEnvironment {
    fennec::addon::IHostServices* services = nullptr;
    fennec::addon::IFaviconService* favicons = nullptr;
    WidgetRegistry* widgets = nullptr;
    bool dark = false;
    bool site_icons_enabled = true;
    QString widget_id;
    std::function<void(const QString&)> toast;
};

using WidgetConfigUpdate = std::function<void(const QJsonObject&)>;

// Shared footer drag-to-delete affordance. `root` is the panel window.
void set_negone_delete_zone(QWidget* root, bool visible);
bool negone_delete_zone_at(const QPoint& global_pos);

}  // namespace fennec::negone
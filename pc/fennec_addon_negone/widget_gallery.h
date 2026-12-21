// Bottom-sheet style widget gallery. Adding a shortcut asks for a target file first;
// all other types are added with an empty config.
#pragma once

#include <QDialog>
#include <QJsonObject>
#include <QString>
#include <QVector>

#include <functional>

#include "widget_descriptor.h"

class QWidget;

namespace fennec::negone {

class WidgetGalleryDialog final : public QDialog {
public:
    using AddFn =
        std::function<void(const WidgetDescriptor& info, const QJsonObject& config)>;
    using ManageFn = std::function<void()>;

    WidgetGalleryDialog(QVector<WidgetDescriptor> descriptors, AddFn add,
                        const QString& style_sheet, QWidget* parent = nullptr,
                        ManageFn manage = {});

private:
    void add_widget(const WidgetDescriptor& info);

    AddFn add_;
    ManageFn manage_;
};

}  // namespace fennec::negone
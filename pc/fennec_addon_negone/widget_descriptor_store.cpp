#include "widget_descriptor_store.h"

#include <QSet>

#include <algorithm>
#include <utility>

namespace fennec::negone {
namespace {

bool fail(QString* error, const QString& message) {
    if (error != nullptr) *error = message;
    return false;
}

}  // namespace

bool WidgetDescriptorStore::add_all(const QVector<WidgetDescriptor>& descriptors,
                                    QString* error) {
    if (error != nullptr) error->clear();
    QSet<QString> incoming;
    for (const auto& descriptor : descriptors) {
        if (descriptor.type.trimmed().isEmpty()) {
            return fail(error, QStringLiteral("组件缺少 type"));
        }
        if (incoming.contains(descriptor.type)) {
            return fail(error, QStringLiteral("包内组件 type 重复：%1").arg(descriptor.type));
        }
        if (find(descriptor.type) != nullptr) {
            return fail(error, QStringLiteral("组件 type 已存在：%1").arg(descriptor.type));
        }
        incoming.insert(descriptor.type);
    }
    descriptors_.append(descriptors);
    return true;
}

bool WidgetDescriptorStore::add(WidgetDescriptor descriptor, QString* error) {
    return add_all({std::move(descriptor)}, error);
}

void WidgetDescriptorStore::clear_external() {
    descriptors_.erase(
        std::remove_if(descriptors_.begin(), descriptors_.end(),
                       [](const WidgetDescriptor& descriptor) {
                           return descriptor.source != WidgetSource::Builtin;
                       }),
        descriptors_.end());
}

void WidgetDescriptorStore::remove_package(const QString& package_id) {
    if (package_id.isEmpty()) return;
    descriptors_.erase(
        std::remove_if(descriptors_.begin(), descriptors_.end(),
                       [&package_id](const WidgetDescriptor& descriptor) {
                           return descriptor.package_id == package_id;
                       }),
        descriptors_.end());
}

QVector<WidgetDescriptor> WidgetDescriptorStore::all() const { return descriptors_; }

const WidgetDescriptor* WidgetDescriptorStore::find(const QString& type) const {
    for (const auto& descriptor : descriptors_) {
        if (descriptor.type == type) return &descriptor;
    }
    return nullptr;
}

WidgetDescriptor WidgetDescriptorStore::descriptor_for(const QString& type) const {
    if (const auto* descriptor = find(type); descriptor != nullptr) {
        return *descriptor;
    }
    WidgetDescriptor fallback;
    fallback.type = type;
    fallback.title = QStringLiteral("未知组件");
    fallback.description = QStringLiteral("组件暂不可用");
    fallback.category = QStringLiteral("未知");
    fallback.default_size = QSize(1, 1);
    fallback.allowed_sizes = fallback_sizes();
    fallback.show_header = true;
    return fallback;
}

QString WidgetDescriptorStore::title_for(const QString& type) const {
    const auto* descriptor = find(type);
    return descriptor != nullptr ? descriptor->title : QStringLiteral("未知组件");
}

QVector<QSize> WidgetDescriptorStore::sizes_for(const QString& type) const {
    const auto* descriptor = find(type);
    if (descriptor != nullptr) return descriptor->allowed_sizes;
    return fallback_sizes();
}

bool WidgetDescriptorStore::supports_size(const QString& type, int w, int h) const {
    const auto sizes = sizes_for(type);
    return std::any_of(sizes.begin(), sizes.end(), [w, h](const QSize& size) {
        return size.width() == w && size.height() == h;
    });
}

QVector<QSize> WidgetDescriptorStore::fallback_sizes() {
    return {QSize(1, 1), QSize(2, 1), QSize(2, 2), QSize(4, 1), QSize(4, 2),
            QSize(4, 4)};
}

}  // namespace fennec::negone
#include "fennec/domain/taskbar/taskbar_model.h"

#include <QCryptographicHash>

#include <algorithm>
#include <cstring>

namespace fennec::domain::taskbar {

bool has_changed(const std::vector<TaskbarItem>& old_items,
                 const std::vector<TaskbarItem>& new_items) {
    if (old_items.size() != new_items.size()) return true;
    for (std::size_t i = 0; i < old_items.size(); ++i) {
        const auto& a = old_items[i];
        const auto& b = new_items[i];
        if (a.id != b.id || a.state != b.state || a.icon_id != b.icon_id ||
            a.title != b.title) {
            return true;
        }
    }
    return false;
}

QString truncate_title(const QString& title, int max_bytes) {
    if (title.isEmpty() || max_bytes <= 0) return {};
    const QByteArray utf8 = title.toUtf8();
    if (utf8.size() <= max_bytes) return title;
    int length = max_bytes;
    while (length > 0 && (static_cast<unsigned char>(utf8[length]) & 0xC0) == 0x80) {
        --length;
    }
    return QString::fromUtf8(utf8.constData(), length);
}

QString compute_icon_id(const QString& identity) {
    const QByteArray hash = QCryptographicHash::hash(
        identity.toLower().toUtf8(), QCryptographicHash::Md5);
    return QString::fromLatin1(hash.toHex());
}

std::int64_t stable_item_id(const QString& lnk_path) {
    const QByteArray hash = QCryptographicHash::hash(
        lnk_path.toLower().toUtf8(), QCryptographicHash::Md5);
    std::uint64_t value = 0;
    for (int i = 0; i < 8 && i < hash.size(); ++i) {
        value |= static_cast<std::uint64_t>(
                     static_cast<unsigned char>(hash[i]))
                 << (8 * i);
    }
    return static_cast<std::int64_t>(value);
}

}  // namespace fennec::domain::taskbar
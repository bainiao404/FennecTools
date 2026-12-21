#include "fennec/transport/lan/lan_addresses.h"

#include <QNetworkInterface>

#include <algorithm>
#include <set>

namespace fennec::transport {

QStringList order_lan_candidates(std::vector<LanAddressCandidate> candidates) {
    std::stable_sort(candidates.begin(), candidates.end(),
                     [](const LanAddressCandidate& a, const LanAddressCandidate& b) {
                         if (a.wireless != b.wireless) return a.wireless;
                         if (a.ethernet != b.ethernet) return a.ethernet;
                         return a.index < b.index;
                     });
    QStringList out;
    std::set<QString> seen;
    for (const auto& candidate : candidates) {
        const QString key = candidate.address.toLower();
        if (!seen.insert(key).second) continue;
        out.append(candidate.address);
        if (out.size() >= 4) break;
    }
    return out;
}

QStringList lan_ipv4_addresses() {
    std::vector<LanAddressCandidate> candidates;
    int index = 0;
    for (const auto& iface : QNetworkInterface::allInterfaces()) {
        const auto flags = iface.flags();
        if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::IsRunning)) {
            continue;
        }
        if (flags & QNetworkInterface::IsLoopBack) continue;
        const auto type = iface.type();
        if (type == QNetworkInterface::Loopback || type == QNetworkInterface::Virtual ||
            type == QNetworkInterface::Unknown) {
            continue;
        }
        for (const auto& entry : iface.addressEntries()) {
            const auto address = entry.ip();
            if (address.protocol() != QAbstractSocket::IPv4Protocol) continue;
            if (address.isLoopback()) continue;
            const QString text = address.toString();
            if (text.startsWith(QStringLiteral("169.254."))) continue;
            candidates.push_back(LanAddressCandidate{
                text, type == QNetworkInterface::Wifi, type == QNetworkInterface::Ethernet,
                index++});
        }
    }
    return order_lan_candidates(std::move(candidates));
}

}  // namespace fennec::transport
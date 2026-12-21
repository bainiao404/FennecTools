// LAN IPv4 candidate selection (wifi first, ethernet second, max 4, no loopback/link-local).
#pragma once

#include <QString>
#include <QStringList>

#include <vector>

namespace fennec::transport {

struct LanAddressCandidate {
    QString address;
    bool wireless = false;
    bool ethernet = false;
    int index = 0;
};

QStringList order_lan_candidates(std::vector<LanAddressCandidate> candidates);
QStringList lan_ipv4_addresses();

}  // namespace fennec::transport
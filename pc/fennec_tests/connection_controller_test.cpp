#include "doctest/doctest.h"

#include <QByteArray>
#include <QString>

#include "fennec/host/connection/connection_controller.h"

namespace {

fennec::host::ConnectionControllerDeps makeDeps(fennec::domain::AgentSettings& settings,
                                            int* saves = nullptr) {
    fennec::host::ConnectionControllerDeps deps{settings};
    deps.save_settings = [saves]() {
        if (saves != nullptr) ++*saves;
        return true;
    };
    return deps;
}

}  // namespace

TEST_CASE("connection controller: identity and target settings") {
    fennec::domain::AgentSettings settings;
    int saves = 0;
    fennec::host::ConnectionController controller(makeDeps(settings, &saves));

    CHECK(!settings.lan_pc_id.isEmpty());
    CHECK(settings.lan_pc_id.size() == 32);
    CHECK(!settings.lan_pair_code.isEmpty());
    CHECK(controller.lanPairCode() == settings.lan_pair_code);
    CHECK(controller.linkState() == fennec::host::LinkState::Idle);
    CHECK(controller.activeTransport().isEmpty());
    CHECK(saves >= 1);  // generated identity/pairing code persisted

    controller.saveConnectionTarget(QStringLiteral("Phone"), QStringLiteral("AA:BB:CC:DD:EE:FF"),
                                    5);
    CHECK(settings.device_name == QStringLiteral("Phone"));
    CHECK(settings.address == QStringLiteral("AA:BB:CC:DD:EE:FF"));
    CHECK(settings.reconnect_retries == 5);
    CHECK(controller.target().device_name == QStringLiteral("Phone"));
    CHECK(controller.target().reconnect_retries == 5);

    CHECK(controller.setConnectionMode(QStringLiteral("bt")));
    CHECK(settings.connection_mode == QStringLiteral("bt"));
    CHECK(!controller.setConnectionMode(QStringLiteral("bogus")));
    CHECK(settings.connection_mode == QStringLiteral("bt"));
}

TEST_CASE("connection controller: LAN settings validation and paired devices") {
    fennec::domain::AgentSettings settings;
    fennec::domain::AgentPairedLanDevice paired;
    paired.device_id = QStringLiteral("device-1");
    paired.name = QStringLiteral("Pixel");
    paired.token = QByteArray(32, 'k');
    paired.last_seen_at = 1234;
    settings.lan_paired_devices.push_back(paired);

    fennec::host::ConnectionController controller(makeDeps(settings));

    CHECK(controller.lanPairedDevices().size() == 1);
    CHECK(!controller.setLanPort(0));
    CHECK(!controller.setLanPort(65536));
    CHECK(controller.setLanPort(45678));
    CHECK(settings.lan_port == 45678);
    CHECK(controller.lanConfiguredPort() == 45678);

    QString error;
    CHECK(!controller.setLanPairCode(QStringLiteral("bad code"), &error));
    CHECK(!error.isEmpty());
    CHECK(controller.setLanPairCode(QStringLiteral("ABC123"), &error));
    CHECK(error.isEmpty());
    CHECK(settings.lan_pair_code == QStringLiteral("ABC123"));

    const QString regenerated = controller.regenerateLanPairCode();
    CHECK(regenerated.size() >= 6);
    CHECK(settings.lan_pair_code == regenerated);

    CHECK(controller.removeLanPairedDevice(QStringLiteral("device-1")));
    CHECK(controller.lanPairedDevices().isEmpty());
    CHECK(!controller.removeLanPairedDevice(QStringLiteral("device-1")));
}
#include "doctest/doctest.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QMetaObject>
#include <QNetworkDatagram>
#include <QTcpSocket>
#include <QThread>
#include <QUdpSocket>

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <variant>

#include "fennec/host/connection/lan_auth.h"
#include "fennec/host/connection/lan_discovery_responder.h"
#include "fennec/host/connection/lan_server.h"
#include "fennec/host/connection/lan_session_runner.h"
#include "fennec/protocol/codec.h"
#include "fennec/protocol/constants.h"
#include "fennec/protocol/frame_reader.h"
#include "fennec/transport/frame_writer.h"
#include "fennec/transport/lan/lan_auth_limiter.h"
#include "fennec/transport/lan/lan_device_book.h"
#include "fennec/transport/lan/lan_discovery_codec.h"
#include "fennec/transport/lan/tcp_transport.h"
#include "test_support.h"

using namespace fennec::host;
using fennec::transport::LanDeviceBook;

namespace {

bool wait_until(const std::function<bool()>& predicate, int timeout_ms) {
    QElapsedTimer timer;
    timer.start();
    while (!predicate() && timer.elapsed() < timeout_ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(1);
    }
    return predicate();
}

std::array<std::uint8_t, 16> bytes16(std::uint8_t seed) {
    std::array<std::uint8_t, 16> out{};
    for (std::size_t i = 0; i < out.size(); ++i) out[i] = static_cast<std::uint8_t>(seed + i);
    return out;
}

LanAuthClientOptions client_options(const std::array<std::uint8_t, 16>& device_id,
                                    const std::string& name,
                                    std::optional<std::array<std::uint8_t, 32>> token,
                                    const std::string& code) {
    LanAuthClientOptions options;
    options.device_id = device_id;
    options.device_name = name;
    options.token = token;
    options.pairing_code = code;
    return options;
}

}  // namespace

TEST_CASE("lan auth server: pairing, token reconnect, busy and rate limit") {
    const auto pc_id = bytes16(0x10);
    const auto device_id = bytes16(0x40);
    std::atomic<bool> busy{false};
    std::string pairing_code = "AB12CD34";
    LanDeviceBook book;
    fennec::transport::LanAuthLimiter limiter;

    LanServerConfig config;
    config.port = 0;
    config.pc_id = pc_id;
    config.pc_name = QStringLiteral("DESKTOP-LAN-TEST");
    config.pairing_code = [&]() { return pairing_code; };
    config.devices = &book;
    config.active_device_id = [&]() {
        return busy.load() ? std::string("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa")
                           : std::string();
    };

    LanServer server;
    server.configure(config);
    server.startServer();
    REQUIRE(wait_until([&]() { return server.isListening(); }, 3000));
    const auto port = server.port();
    REQUIRE(port != 0);

    auto connect_client = [&]() -> QTcpSocket* {
        auto* socket = new QTcpSocket();
        socket->connectToHost(QHostAddress::LocalHost, port);
        if (!socket->waitForConnected(3000)) {
            delete socket;
            return nullptr;
        }
        return socket;
    };

    // 1) First pairing: client receives a token, device book gets the entry.
    std::array<std::uint8_t, 32> token{};
    token.fill(0x77);
    {
        QTcpSocket* socket = connect_client();
        REQUIRE(socket != nullptr);
        auto result = lan_client_handshake(
            *socket, client_options(device_id, "Pad", std::nullopt, pairing_code));
        CHECK(result.success);
        CHECK(result.error == 0);
        CHECK(result.token_issued);
        CHECK(result.pc_id == to_hex_lower(pc_id.data(), pc_id.size()));
        token = result.issued_token;
        socket->disconnectFromHost();
        delete socket;
    }
    REQUIRE(book.count() == 1);
    CHECK(book.find(to_hex_lower(device_id.data(), device_id.size()))->token == token);

    // 2) Token reconnect (no pairing code needed).
    {
        QTcpSocket* socket = connect_client();
        REQUIRE(socket != nullptr);
        auto result = lan_client_handshake(
            *socket, client_options(device_id, "Pad", token, std::string()));
        CHECK(result.success);
        CHECK(!result.token_issued);
        socket->disconnectFromHost();
        delete socket;
    }

    // 3) Busy: another device is active.
    busy = true;
    {
        QTcpSocket* socket = connect_client();
        REQUIRE(socket != nullptr);
        auto result = lan_client_handshake(
            *socket, client_options(device_id, "Pad", token, std::string()));
        CHECK(!result.success);
        CHECK(result.error == fennec::protocol::lan::auth_error::Busy);
        socket->disconnectFromHost();
        delete socket;
    }
    busy = false;

    // 4) Wrong pairing code; five failures trip the limiter.
    for (int i = 0; i < fennec::transport::LanAuthLimiter::kMaxFailures; ++i) {
        QTcpSocket* socket = connect_client();
        REQUIRE(socket != nullptr);
        auto result = lan_client_handshake(
            *socket, client_options(device_id, "Pad", std::nullopt, "WRONG123"));
        CHECK(!result.success);
        CHECK(result.error == fennec::protocol::lan::auth_error::AuthFailed);
        socket->disconnectFromHost();
        delete socket;
    }
    {
        QTcpSocket* socket = connect_client();
        REQUIRE(socket != nullptr);
        auto result = lan_client_handshake(
            *socket, client_options(device_id, "Pad", std::nullopt, "WRONG123"));
        CHECK(!result.success);
        CHECK(result.error == fennec::protocol::lan::auth_error::RateLimited);
        socket->disconnectFromHost();
        delete socket;
    }

    server.stopServer();
    CHECK(!server.isListening());
}

TEST_CASE("lan auth server: slow client may use the whole 5s preamble deadline") {
    const auto pc_id = bytes16(0x20);
    const auto device_id = bytes16(0x90);
    LanDeviceBook book;

    LanServerConfig config;
    config.port = 0;
    config.pc_id = pc_id;
    config.pc_name = QStringLiteral("DESKTOP-SLOW-AUTH");
    config.pairing_code = []() { return std::string("SLOW1234"); };
    config.devices = &book;

    LanServer server;
    server.configure(config);
    server.startServer();
    REQUIRE(wait_until([&]() { return server.isListening(); }, 3000));

    QTcpSocket client;
    client.connectToHost(QHostAddress::LocalHost, server.port());
    REQUIRE(client.waitForConnected(3000));
    auto options = client_options(device_id, "SlowPad", std::nullopt, "SLOW1234");
    options.pre_auth_delay_ms = 900;  // longer than the old 500 ms wait slice
    auto result = lan_client_handshake(client, options);
    CHECK(result.success);
    CHECK(book.count() == 1);
    client.disconnectFromHost();
    server.stopServer();
}

TEST_CASE("lan tcp transport: authenticated frames flow both ways") {
    const auto pc_id = bytes16(0x10);
    const auto device_id = bytes16(0x60);
    LanDeviceBook book;

    LanServerConfig config;
    config.port = 0;
    config.pc_id = pc_id;
    config.pc_name = QStringLiteral("DESKTOP-LAN-FRAMES");
    config.pairing_code = []() { return std::string("FRAME123"); };
    config.devices = &book;

    LanServer server;
    server.configure(config);

    std::atomic<fennec::transport::TcpTransport*> authenticated{nullptr};
    QObject::connect(&server, &LanServer::authenticated,
                     [&](fennec::transport::TcpTransport* transport, QString, QString, bool,
                         QByteArray) { authenticated.store(transport); });

    server.startServer();
    REQUIRE(wait_until([&]() { return server.isListening(); }, 3000));

    QTcpSocket client;
    client.connectToHost(QHostAddress::LocalHost, server.port());
    REQUIRE(client.waitForConnected(3000));
    {
        auto result = lan_client_handshake(
            client, client_options(device_id, "Pad", std::nullopt, "FRAME123"));
        REQUIRE(result.success);
    }
    REQUIRE(wait_until([&]() { return authenticated.load() != nullptr; }, 3000));
    auto* transport = authenticated.load();

    std::atomic<int> server_pings{0};
    std::atomic<std::int64_t> server_ping_timestamp{0};
    QObject::connect(transport, &fennec::transport::TcpTransport::frameReceived,
                     [&](fennec::protocol::ParsedFrame frame) {
                         if (const auto* ping = std::get_if<fennec::protocol::Ping>(
                                 &frame.message)) {
                             server_ping_timestamp.store(ping->timestamp);
                             server_pings.fetch_add(1);
                         }
                     });

    bool started = QMetaObject::invokeMethod(
        transport, [transport]() { transport->start(); }, Qt::QueuedConnection);
    REQUIRE(started);
    REQUIRE(wait_until([&]() { return transport->isOpen(); }, 3000));

    // Phone -> PC: client writes an encoded PING frame.
    {
        auto encoded = fennec::protocol::encode(fennec::protocol::Message(fennec::protocol::Ping{4242}), 7);
        REQUIRE(encoded.ok());
        const auto& bytes = encoded.value();
        client.write(reinterpret_cast<const char*>(bytes.data()),
                     static_cast<qint64>(bytes.size()));
        REQUIRE(client.waitForBytesWritten(3000));
    }
    REQUIRE(wait_until([&]() { return server_pings.load() == 1; }, 3000));
    CHECK(server_ping_timestamp.load() == 4242);

    // PC -> phone: FrameWriter (its own thread) marshals through the transport.
    {
        fennec::transport::FrameWriter writer;
        writer.start(*transport);
        CHECK(writer.send(fennec::protocol::Ping{777}, fennec::transport::Lane::Control) ==
              fennec::transport::SendStatus::Queued);
        CHECK(writer.flush(std::chrono::milliseconds(3000)));
        writer.stop();
    }

    fennec::protocol::FrameReader reader;
    bool got_pong = false;
    QElapsedTimer timer;
    timer.start();
    while (!got_pong && timer.elapsed() < 3000) {
        if (!client.waitForReadyRead(100)) continue;
        const QByteArray data = client.readAll();
        reader.append(std::span<const std::uint8_t>(
            reinterpret_cast<const std::uint8_t*>(data.constData()),
            static_cast<std::size_t>(data.size())));
        for (;;) {
            auto next = reader.next();
            REQUIRE(next.ok());
            if (!next.value().has_value()) break;
            const auto* ping = std::get_if<fennec::protocol::Ping>(&next.value()->message);
            REQUIRE(ping != nullptr);
            CHECK(ping->timestamp == 777);
            got_pong = true;
        }
    }
    CHECK(got_pong);

    client.disconnectFromHost();
    QObject::disconnect(transport, nullptr, nullptr, nullptr);
    server.stopServer();
}

TEST_CASE("lan discovery responder: query reply, flags and malformed input") {
    const auto pc_id = bytes16(0xa0);
    const auto phone_id = bytes16(0xc0);
    const std::string phone_hex = to_hex_lower(phone_id.data(), phone_id.size());
    bool known = false;

    LanDiscoveryConfig config;
    config.bind_address = QHostAddress::LocalHost;
    config.bind_port = 0;
    config.pc_name = "DESKTOP-DISCOVERY";
    config.pc_id_hex = [&]() { return to_hex_lower(pc_id.data(), pc_id.size()); };
    config.tcp_port = []() { return static_cast<std::uint16_t>(47821); };
    config.listening = []() { return true; };
    config.pairing_enabled = []() { return true; };
    config.client_known = [&](const std::string& id) { return known && id == phone_hex; };

    fennec::host::LanDiscoveryResponder responder;
    QString error;
    REQUIRE(responder.start(config, &error));
    REQUIRE(responder.isRunning());
    REQUIRE(responder.port() != 0);

    QUdpSocket client;
    REQUIRE(client.bind(QHostAddress::LocalHost, 0));

    auto send_query = [&](const std::vector<std::uint8_t>& query) {
        client.writeDatagram(reinterpret_cast<const char*>(query.data()),
                             static_cast<qint64>(query.size()), QHostAddress::LocalHost,
                             responder.port());
    };
    auto wait_reply = [&](fennec::transport::LanDiscoveryReply* reply) {
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < 3000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
            while (client.hasPendingDatagrams()) {
                const QNetworkDatagram datagram = client.receiveDatagram(512);
                const QByteArray data = datagram.data();
                const auto bytes = std::span<const std::uint8_t>(
                    reinterpret_cast<const std::uint8_t*>(data.constData()),
                    static_cast<std::size_t>(data.size()));
                if (fennec::transport::decode_discovery_reply(bytes, reply)) return true;
            }
            QThread::msleep(2);
        }
        return false;
    };

    // Malformed datagrams are dropped without a reply.
    client.writeDatagram("FTD1\x01", 5, QHostAddress::LocalHost, responder.port());
    send_query(fennec::transport::encode_discovery_query(phone_hex, "Pad 5 Pro"));
    fennec::transport::LanDiscoveryReply reply;
    REQUIRE(wait_reply(&reply));
    CHECK(reply.pc_id == to_hex_lower(pc_id.data(), pc_id.size()));
    CHECK(reply.port == 47821);
    CHECK(reply.name == "DESKTOP-DISCOVERY");
    CHECK((reply.flags & fennec::protocol::lan::FlagListening) != 0);
    CHECK((reply.flags & fennec::protocol::lan::FlagPairingEnabled) != 0);
    CHECK((reply.flags & fennec::protocol::lan::FlagClientKnown) == 0);

    // A paired client is advertised as known.
    known = true;
    send_query(fennec::transport::encode_discovery_query(phone_hex, "Pad 5 Pro"));
    REQUIRE(wait_reply(&reply));
    CHECK((reply.flags & fennec::protocol::lan::FlagClientKnown) != 0);

    responder.stop();
    CHECK(!responder.isRunning());
}

TEST_CASE("lan session runner: auth-only connection that closes does not crash") {
    const auto pc_id = bytes16(0x30);
    const auto device_id = bytes16(0xa0);
    LanDeviceBook book;

    LanServerConfig config;
    config.port = 0;
    config.pc_id = pc_id;
    config.pc_name = QStringLiteral("DESKTOP-AUTH-ONLY");
    config.pairing_code = []() { return std::string("AUTH1234"); };
    config.devices = &book;

    LanServer server;
    server.configure(config);
    std::atomic<fennec::transport::TcpTransport*> authenticated{nullptr};
    QObject::connect(&server, &LanServer::authenticated,
                     [&](fennec::transport::TcpTransport* transport, QString, QString, bool,
                         QByteArray) { authenticated.store(transport); });
    server.startServer();
    REQUIRE(wait_until([&]() { return server.isListening(); }, 3000));

    QTcpSocket client;
    client.connectToHost(QHostAddress::LocalHost, server.port());
    REQUIRE(client.waitForConnected(3000));
    auto auth = lan_client_handshake(
        client, client_options(device_id, "PairOnly", std::nullopt, "AUTH1234"));
    REQUIRE(auth.success);
    REQUIRE(wait_until([&]() { return authenticated.load() != nullptr; }, 3000));
    client.disconnectFromHost();
    REQUIRE(wait_until(
        [&]() { return client.state() != QAbstractSocket::ConnectedState; }, 1000));

    fennec::test::RecordingInjector injector;
    fennec::test::FakeGamepad gamepad;
    fennec::test::FakeClipboardPort clipboard;
    fennec::domain::InjectWorker worker(injector, &gamepad);
    fennec::domain::CoreExecutor core;
    core.start();
    worker.start();
    fennec::domain::HotkeyMap hotkeys = fennec::domain::HotkeyMap::loadOrCreate(QString());
    {
        fennec::host::LanSessionRunner runner(core, worker, hotkeys, &clipboard, nullptr, &gamepad);
        std::atomic<int> closed{0};
        QObject::connect(&runner, &fennec::host::LanSessionRunner::closed,
                         [&](const QString&) { closed.fetch_add(1); });
        CHECK(!runner.start(authenticated.load(), QStringLiteral("pair-only"),
                            QStringLiteral("PairOnly"), 1.0));
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        CHECK(closed.load() == 0);
    }
    core.stop();
    worker.stop();
    server.stopServer();
}

TEST_CASE("lan session runner: handshake, input and close over TCP") {
    const auto pc_id = bytes16(0x10);
    const auto device_id = bytes16(0x70);
    LanDeviceBook book;

    LanServerConfig config;
    config.port = 0;
    config.pc_id = pc_id;
    config.pc_name = QStringLiteral("DESKTOP-LAN-SESSION");
    config.pairing_code = []() { return std::string("SESS1234"); };
    config.devices = &book;

    LanServer server;
    server.configure(config);
    std::atomic<fennec::transport::TcpTransport*> authenticated{nullptr};
    QObject::connect(&server, &LanServer::authenticated,
                     [&](fennec::transport::TcpTransport* transport, QString, QString, bool,
                         QByteArray) { authenticated.store(transport); });
    server.startServer();
    REQUIRE(wait_until([&]() { return server.isListening(); }, 3000));

    QTcpSocket client;
    client.connectToHost(QHostAddress::LocalHost, server.port());
    REQUIRE(client.waitForConnected(3000));
    auto auth = lan_client_handshake(
        client, client_options(device_id, "Pad", std::nullopt, "SESS1234"));
    REQUIRE(auth.success);
    REQUIRE(wait_until([&]() { return authenticated.load() != nullptr; }, 3000));

    fennec::test::RecordingInjector injector;
    fennec::test::FakeGamepad gamepad;
    fennec::test::FakeClipboardPort clipboard;
    fennec::domain::InjectWorker worker(injector, &gamepad);
    fennec::domain::CoreExecutor core;
    core.start();
    worker.start();
    fennec::domain::HotkeyMap hotkeys = fennec::domain::HotkeyMap::loadOrCreate(QString());
    {
        fennec::host::LanSessionRunner runner(core, worker, hotkeys, &clipboard, nullptr, &gamepad);
        std::atomic<int> handshakes{0};
        std::atomic<int> closed{0};
        QString close_reason;
        QObject::connect(&runner, &fennec::host::LanSessionRunner::connected,
                         [&](const QString&, std::uint16_t, std::uint32_t) {
                             handshakes.fetch_add(1);
                         });
        QObject::connect(&runner, &fennec::host::LanSessionRunner::closed,
                         [&](const QString& reason) {
                             close_reason = reason;
                             closed.fetch_add(1);
                         });

        REQUIRE(runner.start(authenticated.load(), QStringLiteral("pad-id"),
                             QStringLiteral("Pad"), 1.0));

        auto write_frame = [&](const fennec::protocol::Message& message, std::uint8_t seq) {
            auto encoded = fennec::protocol::encode(message, seq);
            REQUIRE(encoded.ok());
            client.write(reinterpret_cast<const char*>(encoded.value().data()),
                         static_cast<qint64>(encoded.value().size()));
            REQUIRE(client.waitForBytesWritten(3000));
        };
        write_frame(fennec::protocol::Hello{fennec::protocol::kProtocolVersion,
                                        fennec::protocol::caps::Lan | fennec::protocol::caps::TextInject,
                                        "Pad"},
                    1);
        REQUIRE(wait_until([&]() { return handshakes.load() == 1; }, 3000));

        write_frame(fennec::protocol::MouseMove{5, -7}, 2);
        REQUIRE(wait_until(
            [&]() {
                const auto events = injector.events();
                return !events.empty() &&
                       events.back().kind == fennec::test::RecordingInjector::Kind::MouseMove;
            },
            3000));
        const auto events = injector.events();
        CHECK(events.back().x == 5);
        CHECK(events.back().y == -7);

        // PC answered HELLO with HELLO/READY; drain the frames to make sure the link
        // carries protocol data (order is PC HELLO then READY).
        QByteArray received;
        QElapsedTimer timer;
        timer.start();
        while (received.size() < 4 && timer.elapsed() < 2000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
            received.append(client.readAll());
        }
        CHECK(!received.isEmpty());

        client.disconnectFromHost();
        REQUIRE(wait_until([&]() { return closed.load() == 1; }, 5000));
        CHECK(!close_reason.isEmpty());
    }
    core.stop();
    worker.stop();
    server.stopServer();
}
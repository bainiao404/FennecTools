// qt_rfcomm_poc.cpp — Qt6 QtBluetooth RFCOMM minimal POC (SimpleTouch)
//
// Validates the single highest-risk step of the Qt6 migration path:
//   paired device enumeration -> SDP discovery of the custom SimpleTouch UUID
//   -> RFCOMM client connect (phone = server) -> HELLO handshake -> PING/PONG echo.
//
// Protocol refs: docs/protocol.md (v1) — frame [len:u16][type:u8][seq:u8][payload],
// HELLO(0x01) payload = ver:u16 | caps:u32 | nameLen:u8 | name:UTF-8 (all little-endian).
//
// Exit codes:
//   0  success (peer HELLO received + PONG echoed)
//   10 device discovery failed / no paired device found
//   11 SimpleTouch SDP service not found on any candidate device
//   12 RFCOMM connect failed (service path + direct address/UUID fallback both failed)
//   13 peer HELLO timeout
//   14 PONG timeout
//   15 socket error or stream desync mid-exchange
//    1 unexpected internal error
//
// Output is ASCII-only on purpose (console code page is GBK on this machine).

#include <QBluetoothAddress>
#include <QBluetoothDeviceDiscoveryAgent>
#include <QBluetoothHostInfo>
#include <QBluetoothLocalDevice>
#include <QBluetoothServiceDiscoveryAgent>
#include <QBluetoothServiceInfo>
#include <QBluetoothSocket>
#include <QBluetoothUuid>
#include <QByteArray>
#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QUuid>
#include <QTimer>
#include <QVector>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <numeric>
#include <vector>

namespace {

const QUuid kServiceUuidRaw =
    QUuid::fromString(QStringLiteral("8b6d7c1a-2f4e-4c9b-9a3d-5e1f0a2b3c4d"));
const QBluetoothUuid kServiceUuid(kServiceUuidRaw);
const char kLocalName[] = "Qt6POC";
const quint32 kHelloCaps = 0x3F; // v1.2-era PC: TEXT|CLIPBOARD|MACROS|CONSUMER|CUSTOM_KEYS|FILE

constexpr int kDiscoveryDeadlineMs = 45000;
constexpr int kServiceDeadlineMs = 30000;
constexpr int kConnectDeadlineMs = 20000;
constexpr int kHelloDeadlineMs = 12000;
constexpr int kPongDeadlineMs = 12000;

// Bench parameters
constexpr int kLatencySamples = 30;         // PING/PONG round-trips
constexpr int kLatencyGapMs = 150;          // pause between PINGs
constexpr int kThroughputMs = 8000;         // pump duration
constexpr qint64 kBacklogLimit = 256 * 1024; // pause writing when socket backlog exceeds this
constexpr int kBenchPayloadBytes = 4090;    // frame = 4094 B total
constexpr qint64 kTickCap = 512 * 1024;     // max bytes written per pump tick (loop guard)

constexpr int kOk = 0;
constexpr int kErrDevice = 10;
constexpr int kErrService = 11;
constexpr int kErrConnect = 12;
constexpr int kErrHello = 13;
constexpr int kErrPong = 14;
constexpr int kErrStream = 15;
constexpr int kErrInternal = 1;

void log(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    std::vprintf(fmt, args);
    va_end(args);
    std::fflush(stdout);
}

void die(int code, const char *reason)
{
    log("[FAIL] %s\n", reason);
    QCoreApplication::exit(code);
}

struct Frame
{
    quint8 type = 0;
    quint8 seq = 0;
    QByteArray payload;
};

bool tryParseFrame(QByteArray &buf, Frame &out, bool &desync)
{
    desync = false;
    if (buf.size() < 4)
        return false;
    const quint16 len = quint8(buf[0]) | (quint16(quint8(buf[1])) << 8);
    if (len > 4096) {
        desync = true;
        return false;
    }
    if (buf.size() < 4 + int(len))
        return false;
    out.type = quint8(buf[2]);
    out.seq = quint8(buf[3]);
    out.payload = buf.mid(4, int(len));
    buf.remove(0, 4 + int(len));
    return true;
}

QByteArray makeFrame(quint8 type, quint8 &seq, const QByteArray &payload)
{
    QByteArray f;
    const quint16 len = quint16(payload.size());
    f.append(char(len & 0xFF));
    f.append(char((len >> 8) & 0xFF));
    f.append(char(type));
    f.append(char(seq));
    seq = quint8(seq + 1);
    f.append(payload);
    return f;
}

QByteArray makeHelloPayload()
{
    QByteArray p;
    const quint16 ver = 1;
    p.append(char(ver & 0xFF));
    p.append(char((ver >> 8) & 0xFF));
    for (int i = 0; i < 4; ++i)
        p.append(char((kHelloCaps >> (8 * i)) & 0xFF));
    const QByteArray name(kLocalName);
    p.append(char(name.size()));
    p.append(name);
    return p;
}

QByteArray pingPayloadOf(quint64 ts)
{
    QByteArray p;
    for (int i = 0; i < 8; ++i)
        p.append(char((ts >> (8 * i)) & 0xFF));
    return p;
}

quint64 pingPayloadToTs(const QByteArray &p)
{
    quint64 ts = 0;
    for (int i = 0; i < qMin(8, p.size()); ++i)
        ts |= quint64(quint8(p[i])) << (8 * i);
    return ts;
}

// Kept out of the Q_OBJECT class: moc's fragile parser dislikes
// template/lambda constructs inside slot bodies.
void reportLatencyStats(const QVector<qint64> &rtts)
{
    if (rtts.isEmpty())
        return;
    std::vector<qint64> s;
    s.reserve(rtts.size());
    for (qint64 v : rtts)
        s.push_back(v);
    std::sort(s.begin(), s.end());
    const int n = int(s.size());
    const qint64 p50 = s[size_t(0.50 * double(n - 1) + 0.5)];
    const qint64 p95 = s[size_t(0.95 * double(n - 1) + 0.5)];
    double sum = 0;
    for (qint64 v : s)
        sum += double(v);
    log("[bench] latency n=%d: min=%lldms avg=%.1fms p50=%lldms p95=%lldms max=%lldms\n",
        n, s.front(), sum / double(s.size()), p50, p95, s.back());
}

class PocController : public QObject
{
    Q_OBJECT
public:
    explicit PocController(QObject *parent = nullptr) : QObject(parent)
    {
        m_socket = new QBluetoothSocket(QBluetoothServiceInfo::RfcommProtocol, this);
        connect(m_socket, &QBluetoothSocket::connected, this, &PocController::onConnected);
        connect(m_socket, &QBluetoothSocket::readyRead, this, &PocController::onReadyRead);
        connect(m_socket, &QBluetoothSocket::disconnected, this, []() {
            log("[net] socket disconnected\n");
        });
        connect(m_socket,
                QOverload<QBluetoothSocket::SocketError>::of(&QBluetoothSocket::errorOccurred),
                this, [this](QBluetoothSocket::SocketError err) {
                    log("[net] socket error %d: %s\n", int(err),
                        qUtf8Printable(m_socket->errorString()));
                    onSocketError(err);
                });

        m_deadline = new QTimer(this);
        m_deadline->setSingleShot(true);
        connect(m_deadline, &QTimer::timeout, this, &PocController::onDeadline);

        m_pumpTimer = new QTimer(this);
        m_pumpTimer->setInterval(0);
        connect(m_pumpTimer, &QTimer::timeout, this, &PocController::pump);
    }

    void start()
    {
        const QList<QBluetoothHostInfo> adapters = QBluetoothLocalDevice::allDevices();
        if (adapters.isEmpty()) {
            die(kErrDevice, "no Bluetooth radio found on this machine");
            return;
        }
        for (const QBluetoothHostInfo &a : adapters)
            log("[radio] adapter '%s' address=%s hostMode=%d\n",
                qUtf8Printable(a.name()), qUtf8Printable(a.address().toString()),
                int(m_local.hostMode()));
        if (m_local.hostMode() == QBluetoothLocalDevice::HostPoweredOff) {
            die(kErrDevice, "Bluetooth radio is powered off");
            return;
        }

        log("[stage1] classic device discovery (Windows finds paired devices here)...\n");
        m_stage = Stage::Devices;
        m_deadline->start(kDiscoveryDeadlineMs);
        m_deviceAgent = new QBluetoothDeviceDiscoveryAgent(m_local.address(), this);
        connect(m_deviceAgent, &QBluetoothDeviceDiscoveryAgent::deviceDiscovered, this,
                [this](const QBluetoothDeviceInfo &info) {
                    log("[stage1] device: '%s' [%s] rssi=%d\n", qUtf8Printable(info.name()),
                        qUtf8Printable(info.address().toString()), info.rssi());
                    if (!m_candidates.contains(info))
                        m_candidates.append(info);
                    const QString n = info.name();
                    if ((n.contains(QLatin1String("M2105K81AC"))
                         || n.contains(QLatin1String("Xiaomi")))
                        && !m_preferredDevice.isValid())
                        m_preferredDevice = info;
                });
        connect(m_deviceAgent, &QBluetoothDeviceDiscoveryAgent::finished, this,
                &PocController::onDevicesFinished);
        connect(m_deviceAgent,
                QOverload<QBluetoothDeviceDiscoveryAgent::Error>::of(
                    &QBluetoothDeviceDiscoveryAgent::errorOccurred),
                this, [this](QBluetoothDeviceDiscoveryAgent::Error err) {
                    log("[stage1] discovery error %d: %s\n", int(err),
                        qUtf8Printable(m_deviceAgent->errorString()));
                });
        m_deviceAgent->start(QBluetoothDeviceDiscoveryAgent::ClassicMethod);
    }

    void setBench(bool b) { m_bench = b; }

private slots:

private slots:
    void onDeadline()
    {
        switch (m_stage) {
        case Stage::Devices:
            log("[stage1] discovery deadline hit, %d device(s) found so far\n",
                m_candidates.size());
            onDevicesFinished();
            break;
        case Stage::Services:
            if (m_serviceAgent)
                m_serviceAgent->stop();
            nextCandidate();
            break;
        case Stage::Connect:
            die(kErrConnect, "RFCOMM connect timed out (both service and fallback paths)");
            break;
        case Stage::Hello:
            die(kErrHello, "peer HELLO not received in time");
            break;
        case Stage::PingPong:
            die(kErrPong, "PONG not received in time");
            break;
        case Stage::Bench:
            if (m_pumping)
                die(kErrStream, "socket stalled during throughput pump");
            else
                finishThroughput(); // drain timed out — report with actual delivered bytes
            break;
        }
    }

    void sendNextPing()
    {
        m_lastPingTs = quint64(QDateTime::currentMSecsSinceEpoch());
        sendFrame(0x40, pingPayloadOf(m_lastPingTs));
        m_deadline->start(kPongDeadlineMs);
    }

    void reportLatency() { reportLatencyStats(m_rtts); }

    void startThroughput()
    {
        log("[bench] throughput phase: pumping 4094B frames (type 0x7F, phone drops them per "
            "protocol §6) for %d ms...\n", kThroughputMs);
        m_stage = Stage::Bench;
        m_deadline->stop();
        m_phaseClock.start();
        m_pumping = true;
        m_pumpTimer->start();
    }

    void pump()
    {
        if (m_pumping) {
            // Hard guards: phase clock inside the loop (bytesToWrite may stay 0 on the
            // Win32 backend if writes go straight to the OS) and a per-tick cap so the
            // event loop is never starved.
            while (m_phaseClock.elapsed() < kThroughputMs
                   && m_socket->bytesToWrite() < kBacklogLimit
                   && m_tickBytes < kTickCap) {
                sendFrame(0x7F, QByteArray(kBenchPayloadBytes, 'x'));
                const qint64 n = kBenchPayloadBytes + 4;
                m_bytesAccepted += n;
                m_tickBytes += n;
            }
            m_tickBytes = 0;
            if (m_phaseClock.elapsed() >= kThroughputMs) {
                m_pumping = false;
                m_deadline->start(3000); // drain timeout
                m_pumpTimer->setInterval(10);
            }
            return;
        }
        if (m_socket->bytesToWrite() == 0)
            finishThroughput();
    }

    void finishThroughput()
    {
        m_pumpTimer->stop();
        m_deadline->stop();
        const qint64 backlog = m_socket->bytesToWrite();
        const qint64 delivered = m_bytesAccepted - backlog;
        const double secs = m_phaseClock.elapsed() / 1000.0;
        const double kibps = secs > 0 ? double(delivered) / secs / 1024.0 : 0.0;
        const double fps = secs > 0 ? double(delivered / (kBenchPayloadBytes + 4)) / secs : 0.0;
        log("[bench] throughput: %.1fs delivered=%lld B (%.1f MiB) = %.1f KiB/s (%.0f frames/s), "
            "backlog=%lld B%s\n", secs, delivered, double(delivered) / 1048576.0, kibps, fps,
            backlog, backlog > 0 ? " [DRAIN TIMEOUT]" : " [fully drained]");
        log("\n=== POC SUCCESS + BENCH DONE ===\n");
        QCoreApplication::exit(kOk);
    }

    void onDevicesFinished()
    {
        if (m_stage != Stage::Devices)
            return;
        m_stage = Stage::Services;
        m_deadline->stop();
        if (m_candidates.isEmpty()) {
            die(kErrDevice, "no classic devices discovered (is the tablet paired with this PC?)");
            return;
        }
        log("[stage1] discovery finished, %d candidate(s)\n", m_candidates.size());
        for (int i = 0; i < m_candidates.size(); ++i) {
            const QString n = m_candidates[i].name();
            if (n.contains(QLatin1String("M2105K81AC")) || n.contains(QLatin1String("Xiaomi"))) {
                m_candidates.move(i, 0);
                break;
            }
        }
        startServiceDiscovery(0);
    }

    void startServiceDiscovery(int index)
    {
        m_candidateIndex = index;
        m_currentDevice = m_candidates.at(index);
        m_foundService = QBluetoothServiceInfo();
        if (m_serviceAgent) {
            m_serviceAgent->deleteLater();
            m_serviceAgent = nullptr;
        }
        log("[stage2] SDP query on '%s' [%s] for SimpleTouch UUID...\n",
            qUtf8Printable(m_currentDevice.name()),
            qUtf8Printable(m_currentDevice.address().toString()));
        m_serviceAgent = new QBluetoothServiceDiscoveryAgent(m_currentDevice.address(), this);
        m_serviceAgent->setUuidFilter(QList<QBluetoothUuid>() << kServiceUuid);
        connect(m_serviceAgent, &QBluetoothServiceDiscoveryAgent::serviceDiscovered, this,
                &PocController::onServiceFound);
        connect(m_serviceAgent, &QBluetoothServiceDiscoveryAgent::finished, this,
                &PocController::onServiceFinished);
        connect(m_serviceAgent,
                QOverload<QBluetoothServiceDiscoveryAgent::Error>::of(
                    &QBluetoothServiceDiscoveryAgent::errorOccurred),
                this, [this](QBluetoothServiceDiscoveryAgent::Error err) {
                    log("[stage2] sdp error %d: %s\n", int(err),
                        qUtf8Printable(m_serviceAgent->errorString()));
                });
        m_stage = Stage::Services;
        m_deadline->start(kServiceDeadlineMs);
        m_serviceAgent->start(QBluetoothServiceDiscoveryAgent::FullDiscovery);
    }

    void onServiceFound(const QBluetoothServiceInfo &service)
    {
        log("[stage2] service found: uuid=%s name='%s' rfcommChannel=%d protocol=%d\n",
            qUtf8Printable(service.serviceUuid().toString()),
            qUtf8Printable(service.serviceName()), service.serverChannel(),
            int(service.socketProtocol()));
        if (service.serviceUuid() == kServiceUuid) {
            m_foundService = service;
            if (m_serviceAgent)
                m_serviceAgent->stop();
            beginConnect(false);
        }
    }

    void onServiceFinished()
    {
        if (m_stage != Stage::Services)
            return;
        if (m_foundService.isValid()) {
            beginConnect(false);
            return;
        }
        log("[stage2] SDP finished — SimpleTouch service NOT found on '%s'\n",
            qUtf8Printable(m_currentDevice.name()));
        nextCandidate();
    }

    void nextCandidate()
    {
        m_deadline->stop();
        const int next = m_candidateIndex + 1;
        if (next >= m_candidates.size()) {
            if (m_preferredDevice.isValid() && !m_directTried) {
                // SDP discovery found nothing anywhere — last resort: connect directly
                // by address + service UUID (product code would use this path too).
                log("[stage2] SDP exhausted — trying DIRECT connect by address+UUID on '%s'\n",
                    qUtf8Printable(m_preferredDevice.name()));
                m_currentDevice = m_preferredDevice;
                m_directTried = true;
                m_fallbackTried = true; // no further fallback after direct attempt
                beginConnect(true);
                return;
            }
            die(kErrService,
                "SimpleTouch SDP service not found on any discovered device "
                "(is the phone app in 'listening' state? is the tablet paired?)");
            return;
        }
        startServiceDiscovery(next);
    }

    void beginConnect(bool fallback)
    {
        if (m_stage == Stage::Connect || m_stage == Stage::Hello || m_stage == Stage::PingPong)
            return;
        m_stage = Stage::Connect;
        m_deadline->stop();
        m_deadline->start(kConnectDeadlineMs);
        if (fallback) {
            log("[stage3] fallback: connectToService(address, serviceUuid) directly...\n");
            m_socket->connectToService(m_currentDevice.address(), kServiceUuid);
        } else {
            log("[stage3] connecting RFCOMM via discovered service (channel=%d)...\n",
                m_foundService.serverChannel());
            m_socket->connectToService(m_foundService);
        }
    }

    void onConnected()
    {
        if (m_stage != Stage::Connect)
            return;
        m_stage = Stage::Hello;
        m_deadline->stop();
        m_deadline->start(kHelloDeadlineMs);
        log("[stage3] RFCOMM CONNECTED to %s\n", qUtf8Printable(m_socket->peerAddress().toString()));
        sendFrame(0x01, makeHelloPayload());
        log("[stage4] HELLO sent (caps=0x%08X), waiting for peer HELLO...\n", kHelloCaps);
    }

    void onReadyRead()
    {
        m_rx += m_socket->readAll();
        for (;;) {
            Frame f;
            bool desync = false;
            if (!tryParseFrame(m_rx, f, desync))
                break;
            if (desync)
                die(kErrStream, "frame length > 4096 — stream desync");
            handleFrame(f);
        }
    }

private:
    void onSocketError(QBluetoothSocket::SocketError err)
    {
        if (m_stage == Stage::Connect) {
            if (!m_fallbackTried && !m_currentDevice.address().isNull()) {
                m_fallbackTried = true;
                beginConnect(true);
                return;
            }
            die(kErrConnect, "RFCOMM connect failed");
        } else if (m_stage == Stage::Hello || m_stage == Stage::PingPong) {
            die(kErrStream, "socket error during HELLO/PING exchange");
        }
    }

    void sendFrame(quint8 type, const QByteArray &payload)
    {
        const QByteArray f = makeFrame(type, m_txSeq, payload);
        const qint64 n = m_socket->write(f);
        if (n != f.size())
            log("[net] WARNING short write (%lld/%d)\n", n, int(f.size()));
    }

    void handleFrame(const Frame &f)
    {
        switch (f.type) {
        case 0x01: { // peer HELLO
            if (f.payload.size() < 7) {
                die(kErrStream, "peer HELLO payload too short");
                return;
            }
            const quint16 ver = quint8(f.payload[0]) | (quint16(quint8(f.payload[1])) << 8);
            quint32 caps = 0;
            for (int i = 0; i < 4; ++i)
                caps |= quint32(quint8(f.payload[2 + i])) << (8 * i);
            const quint8 nameLen = quint8(f.payload[6]);
            const QString name = QString::fromUtf8(f.payload.mid(7, nameLen));
            log("[stage4] PEER HELLO: ver=%u caps=0x%08X name='%s'\n", ver, caps,
                name.toUtf8().constData());
            if (m_stage == Stage::Hello) {
                sendFrame(0x02, QByteArray()); // READY
                log("[stage4] READY sent, sending PING...\n");
                m_lastPingTs = quint64(QDateTime::currentMSecsSinceEpoch());
                sendFrame(0x40, pingPayloadOf(m_lastPingTs));
                m_stage = Stage::PingPong;
                m_deadline->stop();
                m_deadline->start(kPongDeadlineMs);
            }
            break;
        }
        case 0x40: // peer PING -> echo PONG (protocol requires byte-identical echo)
            log("[net] peer PING received, echoing PONG\n");
            sendFrame(0x41, f.payload);
            break;
        case 0x41: { // PONG
            if (f.payload == pingPayloadOf(m_lastPingTs)) {
                if (!m_bench) {
                    log("[stage4] PONG echo matches (ts=%llu) — bidirectional data path OK\n",
                        (unsigned long long)m_lastPingTs);
                    log("\n=== POC SUCCESS: QtBluetooth RFCOMM + SimpleTouch handshake OK ===\n");
                    QCoreApplication::exit(kOk);
                } else {
                    const qint64 rtt =
                        QDateTime::currentMSecsSinceEpoch() - qint64(m_lastPingTs);
                    m_rtts.append(rtt);
                    if (m_rtts.size() < kLatencySamples) {
                        QTimer::singleShot(kLatencyGapMs, this, &PocController::sendNextPing);
                    } else {
                        reportLatency();
                        startThroughput();
                    }
                }
            } else if (m_stage == Stage::PingPong) {
                die(kErrPong, "PONG payload mismatch");
            }
            break;
        }
        default:
            log("[net] frame type=0x%02X len=%d (ignored)\n", f.type, f.payload.size());
            break;
        }
    }

    enum class Stage { Devices, Services, Connect, Hello, PingPong, Bench };

    QBluetoothLocalDevice m_local;
    QBluetoothDeviceDiscoveryAgent *m_deviceAgent = nullptr;
    QBluetoothServiceDiscoveryAgent *m_serviceAgent = nullptr;
    QBluetoothSocket *m_socket = nullptr;
    QTimer *m_deadline = nullptr;
    Stage m_stage = Stage::Devices;
    QVector<QBluetoothDeviceInfo> m_candidates;
    int m_candidateIndex = 0;
    QBluetoothDeviceInfo m_currentDevice;
    QBluetoothDeviceInfo m_preferredDevice;
    QBluetoothServiceInfo m_foundService;
    QByteArray m_rx;
    quint8 m_txSeq = 0;
    quint64 m_lastPingTs = 0;
    bool m_fallbackTried = false;
    bool m_directTried = false;
    bool m_bench = false;
    bool m_pumping = false;
    QVector<qint64> m_rtts;
    QTimer *m_pumpTimer = nullptr;
    QElapsedTimer m_phaseClock;
    qint64 m_bytesAccepted = 0;
    qint64 m_tickBytes = 0;
};

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    PocController poc;
    poc.setBench(app.arguments().contains(QLatin1String("bench")));
    QTimer::singleShot(0, &poc, &PocController::start);
    return app.exec();
}

#include "main.moc"

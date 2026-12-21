#include "doctest/doctest.h"

#include <QBuffer>
#include <QEventLoop>
#include <QFile>
#include <QHostAddress>
#include <QImage>
#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>

#include <functional>

#include "fennec/favicon/favicon_service.h"

using fennec::favicon::FaviconService;

namespace {

struct HttpRoute {
    int status = 404;
    QByteArray content_type = "text/plain";
    QByteArray body;
};

QByteArray png_bytes(const QImage& image) {
    QByteArray bytes;
    QBuffer buffer(&bytes);
    REQUIRE(buffer.open(QIODevice::WriteOnly));
    REQUIRE(image.save(&buffer, "PNG"));
    return bytes;
}

class TestHttpServer {
public:
    TestHttpServer() {
        const bool listening =
            server_.listen(QHostAddress::LocalHost, 0);
        REQUIRE(listening);
        QObject::connect(&server_, &QTcpServer::newConnection, &server_, [this]() {
            while (QTcpSocket* socket = server_.nextPendingConnection()) {
                QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket]() {
                    handle(socket);
                });
                QObject::connect(socket, &QTcpSocket::disconnected, socket,
                                 &QObject::deleteLater);
            }
        });
    }

    [[nodiscard]] quint16 port() const { return server_.serverPort(); }
    [[nodiscard]] int requests(const QString& path) const {
        return request_counts_.value(path, 0);
    }
    [[nodiscard]] int total_requests() const {
        int total = 0;
        for (int count : request_counts_) total += count;
        return total;
    }

    QHash<QString, HttpRoute> routes;

private:
    void handle(QTcpSocket* socket) {
        QByteArray request = socket->property("request").toByteArray();
        request += socket->readAll();
        socket->setProperty("request", request);
        if (!request.contains("\r\n\r\n")) return;
        if (socket->property("responded").toBool()) return;
        socket->setProperty("responded", true);

        const int line_end = request.indexOf("\r\n");
        const QString line =
            QString::fromLatin1(request.left(line_end));
        const QStringList parts = line.split(QLatin1Char(' '));
        const QString path = parts.size() > 1 ? parts.at(1) : QStringLiteral("/");
        ++request_counts_[path];

        const HttpRoute route = routes.value(path, HttpRoute{});
        QByteArray response =
            QStringLiteral("HTTP/1.1 %1 %2\r\n")
                .arg(route.status)
                .arg(route.status == 200 ? QStringLiteral("OK")
                                        : QStringLiteral("Not Found"))
                .toUtf8();
        response += "Content-Type: " + route.content_type + "\r\n";
        response += "Content-Length: " + QByteArray::number(route.body.size()) +
                    "\r\nConnection: close\r\n\r\n";
        response += route.body;
        socket->write(response);
        socket->disconnectFromHost();
    }

    QTcpServer server_;
    QHash<QString, int> request_counts_;
};

struct RequestResult {
    bool called = false;
    QByteArray png;
};

QUrl page_url(const TestHttpServer& server, const QString& path = QStringLiteral("/page")) {
    return QUrl(QStringLiteral("http://127.0.0.1:%1%2")
                    .arg(server.port())
                    .arg(path));
}

RequestResult request_and_wait(FaviconService* service, const QUrl& url,
                               int timeout_ms = 5000) {
    RequestResult result;
    QEventLoop loop;
    QTimer::singleShot(timeout_ms, &loop, &QEventLoop::quit);
    service->request(url, &loop, [&result, &loop](const QByteArray& png) {
        result.called = true;
        result.png = png;
        loop.quit();
    });
    loop.exec();
    return result;
}

}  // namespace

TEST_CASE("favicon service: fetches, normalizes and caches a direct icon") {
    QTemporaryDir cache_dir;
    REQUIRE(cache_dir.isValid());
    TestHttpServer server;
    const QByteArray png = png_bytes([] {
        QImage image(32, 32, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::blue);
        return image;
    }());

    server.routes.insert(
        QStringLiteral("/favicon.ico"),
        HttpRoute{200, "image/png", png});

    FaviconService service(cache_dir.filePath(QStringLiteral("icons")));
    const QUrl url = page_url(server);
    const RequestResult first = request_and_wait(&service, url);
    CHECK(first.called);
    CHECK_FALSE(first.png.isEmpty());
    CHECK(server.requests(QStringLiteral("/favicon.ico")) == 1);

    QImage decoded;
    REQUIRE(decoded.loadFromData(first.png, "PNG"));
    CHECK(decoded.size() == QSize(64, 64));
    CHECK(service.cached_png(url) == first.png);
    CHECK(service.stats().entries == 1);
    CHECK(service.stats().bytes > 0);

    // A cache hit must not hit the network again.
    const RequestResult second = request_and_wait(&service, url);
    CHECK(second.called);
    CHECK(second.png == first.png);
    CHECK(server.requests(QStringLiteral("/favicon.ico")) == 1);
}

TEST_CASE("favicon service: deduplicates concurrent requests for one host") {
    QTemporaryDir cache_dir;
    REQUIRE(cache_dir.isValid());
    TestHttpServer server;
    server.routes.insert(
        QStringLiteral("/favicon.ico"),
        HttpRoute{200, "image/png", png_bytes([] {
                      QImage image(16, 16, QImage::Format_ARGB32_Premultiplied);
                      image.fill(Qt::darkGreen);
                      return image;
                  }())});

    FaviconService service(cache_dir.filePath(QStringLiteral("icons")));
    const QUrl url = page_url(server);
    QEventLoop loop;
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    int callbacks = 0;
    const auto done = [&]() {
        ++callbacks;
        if (callbacks == 2) loop.quit();
    };
    QObject context;
    service.request(url, &context, [&](const QByteArray&) { done(); });
    service.request(url, &context, [&](const QByteArray&) { done(); });
    loop.exec();

    CHECK(callbacks == 2);
    CHECK(server.requests(QStringLiteral("/favicon.ico")) == 1);
}

TEST_CASE("favicon service: falls back to homepage link discovery") {
    QTemporaryDir cache_dir;
    REQUIRE(cache_dir.isValid());
    TestHttpServer server;
    const QByteArray icon = png_bytes([] {
        QImage image(24, 24, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::darkYellow);
        return image;
    }());
    server.routes.insert(QStringLiteral("/favicon.ico"), HttpRoute{404});
    server.routes.insert(
        QStringLiteral("/"),
        HttpRoute{200, "text/html",
                  "<html><head><link rel=\"icon\" href=\"/assets/icon.png\">"
                  "</head><body>x</body></html>"});
    server.routes.insert(QStringLiteral("/assets/icon.png"),
                         HttpRoute{200, "image/png", icon});

    FaviconService service(cache_dir.filePath(QStringLiteral("icons")));
    const RequestResult result = request_and_wait(&service, page_url(server));
    CHECK(result.called);
    CHECK_FALSE(result.png.isEmpty());
    CHECK(server.requests(QStringLiteral("/favicon.ico")) == 1);
    CHECK(server.requests(QStringLiteral("/")) == 1);
    CHECK(server.requests(QStringLiteral("/assets/icon.png")) == 1);
    CHECK(service.stats().entries == 1);
}

TEST_CASE("favicon service: failures are negative-cached") {
    QTemporaryDir cache_dir;
    REQUIRE(cache_dir.isValid());
    TestHttpServer server;
    FaviconService service(cache_dir.filePath(QStringLiteral("icons")));
    const QUrl url = page_url(server);

    const RequestResult first = request_and_wait(&service, url);
    CHECK(first.called);
    CHECK(first.png.isEmpty());
    const int after_first = server.total_requests();
    CHECK(after_first >= 1);

    const RequestResult second = request_and_wait(&service, url);
    CHECK(second.called);
    CHECK(second.png.isEmpty());
    CHECK(server.total_requests() == after_first);
}

TEST_CASE("favicon service: destroyed context suppresses callback") {
    QTemporaryDir cache_dir;
    REQUIRE(cache_dir.isValid());
    TestHttpServer server;
    server.routes.insert(
        QStringLiteral("/favicon.ico"),
        HttpRoute{200, "image/png", png_bytes([] {
                      QImage image(8, 8, QImage::Format_ARGB32_Premultiplied);
                      image.fill(Qt::magenta);
                      return image;
                  }())});

    FaviconService service(cache_dir.filePath(QStringLiteral("icons")));
    bool called = false;
    auto* context = new QObject;
    service.request(page_url(server), context,
                    [&called](const QByteArray&) { called = true; });
    CHECK_FALSE(called);
    delete context;

    QEventLoop loop;
    QTimer::singleShot(250, &loop, &QEventLoop::quit);
    loop.exec();
    CHECK_FALSE(called);
}
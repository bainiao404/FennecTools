#include "fennec/platform/tile_icons.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <objbase.h>

#include <QColor>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QMetaObject>
#include <QPainter>
#include <QPainterPath>
#include <QThread>

#include <cmath>

#include "fennec/platform/clipboard_image.h"
#include "fennec/platform/taskbar_probe.h"

namespace fennec::platform {
namespace {

QByteArray builtin_png(const QString& source) {
    const auto parts = source.split(QLatin1Char(':'));
    const QString name = parts.size() > 1 ? parts[1] : QStringLiteral("tile");
    QColor color = QColor(QStringLiteral("#4A4A55"));
    if (parts.size() > 2) {
        const QColor parsed(parts[2]);
        if (parsed.isValid()) color = parsed;
    }
    QImage image(128, 128, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    if (name.startsWith(QLatin1String("link"))) {
        // URL tiles: a neutral globe instead of a letter badge. Drawn transparent so
        // it sits directly on the tile color on both PC and phone.
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(color, 9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.drawEllipse(QRectF(19, 19, 90, 90));
        painter.drawEllipse(QRectF(40, 19, 48, 90));
        painter.drawLine(QPointF(19, 64), QPointF(109, 64));
        painter.end();
        return encodePng(image);
    }
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawRoundedRect(QRectF(8, 8, 112, 112), 24, 24);
    const int luminance =
        (color.red() * 299 + color.green() * 587 + color.blue() * 114) / 1000;
    const QColor glyph = luminance > 160 ? QColor(QStringLiteral("#1A1A1A")) : QColor(Qt::white);
    // Neutral geometric glyphs only: never draw the tile/source name's first letter.
    const QPen pen(glyph, 9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    if (name.startsWith(QLatin1String("clock"))) {
        painter.drawEllipse(QRectF(27, 27, 74, 74));
        painter.drawLine(QPointF(64, 62), QPointF(64, 38));
        painter.drawLine(QPointF(64, 62), QPointF(84, 74));
    } else if (name.startsWith(QLatin1String("gauge"))) {
        painter.drawArc(QRectF(28, 34, 72, 72), 210 * 16, -240 * 16);
        painter.drawLine(QPointF(64, 70), QPointF(86, 46));
    } else if (name.startsWith(QLatin1String("play"))) {
        QPainterPath triangle;
        triangle.moveTo(45, 33);
        triangle.lineTo(97, 64);
        triangle.lineTo(45, 95);
        triangle.closeSubpath();
        painter.setPen(Qt::NoPen);
        painter.setBrush(glyph);
        painter.drawPath(triangle);
    } else if (name.startsWith(QLatin1String("sun"))) {
        painter.drawEllipse(QRectF(42, 42, 44, 44));
        for (int i = 0; i < 8; ++i) {
            const qreal angle = i * 3.14159265358979323846 / 4.0;
            painter.drawLine(QPointF(64 + std::cos(angle) * 40, 64 + std::sin(angle) * 40),
                             QPointF(64 + std::cos(angle) * 54, 64 + std::sin(angle) * 54));
        }
    } else {
        // grid / generic fallback: four rounded cells.
        painter.setPen(Qt::NoPen);
        painter.setBrush(glyph);
        painter.drawRoundedRect(QRectF(30, 30, 28, 28), 6, 6);
        painter.drawRoundedRect(QRectF(70, 30, 28, 28), 6, 6);
        painter.drawRoundedRect(QRectF(30, 70, 28, 28), 6, 6);
        painter.drawRoundedRect(QRectF(70, 70, 28, 28), 6, 6);
    }
    painter.end();
    return encodePng(image);
}

QByteArray asset_png(const QString& source, const QString& assets_dir) {
    const auto value = source.mid(QStringLiteral("asset:").size()).trimmed();
    if (value.isEmpty()) return {};
    const QFileInfo info(value);
    const QString path = info.isAbsolute() ? info.absoluteFilePath()
                                           : QDir(assets_dir).filePath(value);
    QImage image(path);
    if (image.isNull()) return {};
    if (image.width() > 128 || image.height() > 128) {
        image = image.scaled(128, 128, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    return encodePng(image);
}

QByteArray resolve_icon(const QString& source, const QString& assets_dir) {
    if (source.isEmpty()) return {};
    if (source.startsWith(QStringLiteral("builtin:"))) return builtin_png(source);
    if (source.startsWith(QStringLiteral("asset:"))) return asset_png(source, assets_dir);
    if (source.startsWith(QStringLiteral("app:"))) {
        return shellIconPng(source.mid(QStringLiteral("app:").size()), 128);
    }
    if (source.startsWith(QStringLiteral("path:"))) {
        return shellIconPng(source.mid(QStringLiteral("path:").size()), 128);
    }
    if (source.startsWith(QStringLiteral("url:"))) {
        return builtin_png(QStringLiteral("builtin:link:#FFFFFF"));
    }
    return {};
}

}  // namespace

class TileIconWorker final : public QObject {
    Q_OBJECT

public:
    TileIconWorker(QString cache_dir, QString assets_dir)
        : cache_dir_(std::move(cache_dir)), assets_dir_(std::move(assets_dir)) {}

public slots:
    void initialize() {
        QDir().mkpath(cache_dir_);
        const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        com_initialized_ = SUCCEEDED(hr);
        if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) {
            qWarning() << "[tile] icon COM init failed hr=" << Qt::hex << hr;
        }
        qInfo() << "[tile] icon worker ready; cache:" << cache_dir_;
    }

    void shutdown() {
        if (com_initialized_) {
            CoUninitialize();
            com_initialized_ = false;
        }
    }

    void request(QString icon_id, QString source) {
        if (!cache_.contains(icon_id)) {
            const QString path = QDir(cache_dir_).filePath(icon_id + QStringLiteral(".png"));
            QFile file(path);
            if (file.exists() && file.open(QIODevice::ReadOnly)) {
                cache_.insert(icon_id, file.readAll());
            }
        }
        if (!cache_.contains(icon_id)) {
            const auto png = resolve_icon(source, assets_dir_);
            if (png.isEmpty()) {
                emit iconFailed(icon_id, QStringLiteral("icon extraction failed"));
                return;
            }
            QDir().mkpath(cache_dir_);
            QFile file(QDir(cache_dir_).filePath(icon_id + QStringLiteral(".png")));
            if (file.open(QIODevice::WriteOnly)) file.write(png);
            cache_.insert(icon_id, png);
        }
        emit iconReady(icon_id, cache_.value(icon_id));
    }

signals:
    void iconReady(QString icon_id, QByteArray png);
    void iconFailed(QString icon_id, QString error);

private:
    QString cache_dir_;
    QString assets_dir_;
    QHash<QString, QByteArray> cache_;
    bool com_initialized_ = false;
};

TileIconService::TileIconService(QString cache_dir, QString assets_dir, QObject* parent)
    : QObject(parent),
      cache_dir_(std::move(cache_dir)),
      assets_dir_(std::move(assets_dir)) {}

TileIconService::~TileIconService() {
    stop();
}

void TileIconService::start() {
    if (started_) return;
    started_ = true;
    worker_ = new TileIconWorker(cache_dir_, assets_dir_);
    worker_->moveToThread(&thread_);
    connect(this, &TileIconService::requestIcon, worker_, &TileIconWorker::request);
    connect(worker_, &TileIconWorker::iconReady, this, &TileIconService::on_ready);
    connect(worker_, &TileIconWorker::iconFailed, this, &TileIconService::on_failed);
    connect(&thread_, &QThread::started, worker_, &TileIconWorker::initialize);
    connect(&thread_, &QThread::finished, worker_, &TileIconWorker::shutdown);
    thread_.start();
}

void TileIconService::stop() {
    if (!started_) return;
    started_ = false;
    thread_.quit();
    thread_.wait(3000);
    delete worker_;
    worker_ = nullptr;
    pending_.clear();
}

void TileIconService::request(const QString& icon_id, const QString& source, Callback callback) {
    if (dynamic_.contains(icon_id)) {
        const auto png = dynamic_.value(icon_id);
        callback(std::string(png.constData(), static_cast<std::size_t>(png.size())), false);
        return;
    }
    if (pending_.contains(icon_id)) {
        // Latest caller replaces the previous one for the same content id.
        pending_.insert(icon_id, std::move(callback));
        return;
    }
    pending_.insert(icon_id, std::move(callback));
    emit requestIcon(icon_id, source);
}

void TileIconService::put_png(const QString& icon_id, const QByteArray& png) {
    if (icon_id.isEmpty() || png.isEmpty()) return;
    dynamic_.insert(icon_id, png);
    if (dynamic_.size() > 32) {
        // Keep the most recent dynamic images bounded; static icons live on disk.
        const auto first = dynamic_.begin();
        dynamic_.erase(first);
    }
}

void TileIconService::on_ready(QString icon_id, QByteArray png) {
    const auto callback = pending_.take(icon_id);
    if (!callback) return;
    callback(std::string(png.constData(), static_cast<std::size_t>(png.size())), false);
}

void TileIconService::on_failed(QString icon_id, QString error) {
    qWarning().noquote() << "[tile] icon failed:" << icon_id.left(8) << error;
    const auto callback = pending_.take(icon_id);
    if (!callback) return;
    callback(std::nullopt, true);
}

}  // namespace fennec::platform

#include "tile_icons.moc"
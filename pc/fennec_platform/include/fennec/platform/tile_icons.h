// Tile icon/image provider (protocol v2.2 TILE_ICON): resolves PC-owned icon sources to
// PNG bytes on a dedicated worker thread (Shell icon extraction needs COM STA).
//
// Sources:
//   app:<identity>          identity = exe path or "aumid:<AUMID>"
//   path:<absolute path>    file/folder Shell icon
//   asset:<file name>       PNG/JPG under <config>/tile-assets/ (URL favicon/custom)
//   builtin:<name>:<#RRGGBB>neutral glyph rendered locally (no text placeholder)
//   url:<url>               builtin link fallback unless an asset override exists
#pragma once

#include <QByteArray>
#include <QHash>
#include <QObject>
#include <QString>
#include <QThread>

#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace fennec::platform {

class TileIconWorker;

class TileIconService final : public QObject {
    Q_OBJECT

public:
    using Callback = std::function<void(std::optional<std::string> png, bool error)>;

    TileIconService(QString cache_dir, QString assets_dir, QObject* parent = nullptr);
    ~TileIconService() override;

    TileIconService(const TileIconService&) = delete;
    TileIconService& operator=(const TileIconService&) = delete;

    void start();
    void stop();

    // Callback is invoked on the service (main) thread. One in-flight request per iconId.
    void request(const QString& icon_id, const QString& source, Callback callback);

    // Runtime dynamic images (album art/weather condition) can be registered by content id.
    void put_png(const QString& icon_id, const QByteArray& png);

signals:
    void requestIcon(QString icon_id, QString source);

private:
    void on_ready(QString icon_id, QByteArray png);
    void on_failed(QString icon_id, QString error);

    QThread thread_;
    TileIconWorker* worker_ = nullptr;
    QString cache_dir_;
    QString assets_dir_;
    QHash<QString, Callback> pending_;
    QHash<QString, QByteArray> dynamic_;
    bool started_ = false;
};

}  // namespace fennec::platform
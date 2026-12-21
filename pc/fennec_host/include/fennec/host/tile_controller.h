// Tile board facade (S2B): owns tiles.json store, icon cache/service, document
// snapshot and tile actions. AppController only injects TileHost into sessions.
#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QVector>

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

#include "fennec/domain/tiles/tile_layout.h"
#include "fennec/domain/tiles/tile_session.h"

namespace fennec::platform {
class TileIconService;
}

namespace fennec::host {

struct TileAppChoice {
    QString name;
    QString identity;
    QString args;
};

class TileController : public QObject {
    Q_OBJECT

public:
    using NotifyHandler = std::function<void()>;

    explicit TileController(QString config_dir, QObject* parent = nullptr);
    ~TileController() override;

    TileController(const TileController&) = delete;
    TileController& operator=(const TileController&) = delete;

    // Called after a successful save so AppController can notify live sessions.
    void setNotifyHandler(NotifyHandler handler);

    [[nodiscard]] QString configDir() const { return config_dir_; }
    [[nodiscard]] fennec::domain::TileLayout tileLayout() const;
    [[nodiscard]] QString tilesPath() const;
    [[nodiscard]] std::uint32_t tileRevision() const;
    bool saveTileLayout(fennec::domain::TileLayout layout, QString* error = nullptr);
    // 0.47.0：草稿自动保存（只落盘，不 bump revision、不通知会话）。
    bool saveTileDraft(fennec::domain::TileLayout layout, QString* error = nullptr);
    // 编辑器「在 PC 上试运行」：只执行 PC 当前草稿里的动作，不经过手机链路。
    [[nodiscard]] std::uint8_t testTileAction(const fennec::domain::TileAction& action) const;

    [[nodiscard]] bool tileIconPreviewAvailable() const;
    void requestTileIconPreview(const QString& icon_id, const QString& source,
                                fennec::domain::TileIconCallback callback);
    [[nodiscard]] QVector<TileAppChoice> tileApps() const;

    [[nodiscard]] fennec::domain::TileHost makeHost();

signals:
    void changed();

private:
    [[nodiscard]] fennec::domain::TileDocumentSnapshot snapshot() const;
    void requestIcon(std::string icon_id, fennec::domain::TileIconCallback callback);
    std::uint8_t performAction(std::string board_id, std::uint16_t tile_id);
    void rebuildCachesLocked();

    QString config_dir_;
    std::unique_ptr<fennec::domain::TileLayoutStore> layout_;
    std::unique_ptr<fennec::platform::TileIconService> icons_;
    mutable std::mutex mutex_;
    std::vector<std::uint8_t> document_payload_;
    std::uint32_t document_revision_ = 0;
    QHash<QString, QString> icon_sources_;
    NotifyHandler notify_;
};

}  // namespace fennec::host
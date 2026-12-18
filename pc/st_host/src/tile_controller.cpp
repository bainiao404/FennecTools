#include "st/host/tile_controller.h"

#include <QDebug>
#include <QDir>
#include <QMetaObject>

#include <utility>

#include "st/platform/tile_actions.h"
#include "st/platform/tile_apps.h"
#include "st/platform/tile_icons.h"
#include "st/protocol/constants.h"
#include "st/protocol/tile_document.h"

namespace st::host {

TileController::TileController(QString config_dir, QObject* parent)
    : QObject(parent), config_dir_(std::move(config_dir)) {
    QString error;
    layout_ = std::make_unique<st::domain::TileLayoutStore>(
        st::domain::TileLayoutStore::loadOrCreate(
            QDir(config_dir_).filePath(QStringLiteral("tiles.json")), &error));
    if (!error.isEmpty()) qWarning().noquote() << "[tile]" << error;
    icons_ = std::make_unique<st::platform::TileIconService>(
        QDir(config_dir_).filePath(QStringLiteral("tile-icons")),
        QDir(config_dir_).filePath(QStringLiteral("tile-assets")));
    icons_->start();
    std::lock_guard lock(mutex_);
    rebuildCachesLocked();
}

TileController::~TileController() {
    if (icons_ != nullptr) icons_->stop();
}

void TileController::setNotifyHandler(NotifyHandler handler) {
    notify_ = std::move(handler);
}

st::domain::TileLayout TileController::tileLayout() const {
    std::lock_guard lock(mutex_);
    return layout_ != nullptr ? layout_->layout() : st::domain::TileLayout{};
}

QString TileController::tilesPath() const {
    return layout_ != nullptr ? layout_->path() : QString();
}

std::uint32_t TileController::tileRevision() const {
    std::lock_guard lock(mutex_);
    return layout_ != nullptr ? layout_->revision() : 0;
}

bool TileController::saveTileLayout(st::domain::TileLayout layout, QString* error) {
    if (layout_ == nullptr) {
        if (error != nullptr) *error = QStringLiteral("tiles.json 未加载");
        return false;
    }
    {
        std::lock_guard lock(mutex_);
        layout_->set_layout(std::move(layout));
        if (!layout_->save(error)) return false;
        rebuildCachesLocked();
    }
    emit changed();
    if (notify_) notify_();
    qInfo() << "[tile] layout saved revision=" << tileRevision();
    return true;
}

bool TileController::saveTileDraft(st::domain::TileLayout layout, QString* error) {
    if (layout_ == nullptr) {
        if (error != nullptr) *error = QStringLiteral("tiles.json 未加载");
        return false;
    }
    std::lock_guard lock(mutex_);
    layout_->set_layout(std::move(layout));
    if (!layout_->save_draft(error)) return false;
    // 不 rebuildCachesLocked / 不 emit changed：草稿不进入 TILE_SYNC 快照，
    // 手机端仍看到上一次已发布的 revision。
    qInfo() << "[tile] draft autosaved";
    return true;
}

std::uint8_t TileController::testTileAction(const st::domain::TileAction& action) const {
    return st::platform::perform_tile_action(action);
}

bool TileController::tileIconPreviewAvailable() const { return icons_ != nullptr; }

void TileController::requestTileIconPreview(const QString& icon_id, const QString& source,
                                            st::domain::TileIconCallback callback) {
    if (icons_ == nullptr) {
        callback(std::nullopt, true);
        return;
    }
    icons_->request(icon_id, source, std::move(callback));
}

QVector<TileAppChoice> TileController::tileApps() const {
    QVector<TileAppChoice> out;
    const auto apps = st::platform::scan_tile_apps();
    out.reserve(apps.size());
    for (const auto& app : apps) {
        out.push_back(TileAppChoice{app.name, app.identity, app.args});
    }
    return out;
}

st::domain::TileHost TileController::makeHost() {
    st::domain::TileHost host;
    host.document = [this]() { return snapshot(); };
    host.request_icon = [this](std::string icon_id, st::domain::TileIconCallback callback) {
        requestIcon(std::move(icon_id), std::move(callback));
    };
    host.perform_action = [this](std::string board_id, std::uint16_t tile_id) {
        return performAction(std::move(board_id), tile_id);
    };
    return host;
}

st::domain::TileDocumentSnapshot TileController::snapshot() const {
    std::lock_guard lock(mutex_);
    return st::domain::TileDocumentSnapshot{document_revision_, document_payload_};
}

void TileController::requestIcon(std::string icon_id,
                                 st::domain::TileIconCallback callback) {
    QMetaObject::invokeMethod(
        this,
        [this, icon_id = std::move(icon_id), callback = std::move(callback)]() {
            QString source;
            {
                std::lock_guard lock(mutex_);
                source = icon_sources_.value(QString::fromStdString(icon_id));
            }
            if (source.isEmpty() || icons_ == nullptr) {
                callback(std::nullopt, true);
                return;
            }
            icons_->request(QString::fromStdString(icon_id), source, callback);
        },
        Qt::QueuedConnection);
}

std::uint8_t TileController::performAction(std::string board_id, std::uint16_t tile_id) {
    st::domain::TileAction action;
    bool found = false;
    {
        std::lock_guard lock(mutex_);
        if (layout_ != nullptr) {
            const auto wanted_board = QString::fromStdString(board_id);
            for (const auto& board : layout_->layout().boards) {
                if (board.id != wanted_board) continue;
                for (const auto& tile : board.tiles) {
                    if (tile.id != tile_id) continue;
                    action = tile.action;
                    found = true;
                    break;
                }
                break;
            }
        }
    }
    if (!found) return st::protocol::tile::result::NotFound;
    return st::platform::perform_tile_action(action);
}

void TileController::rebuildCachesLocked() {
    document_payload_.clear();
    document_revision_ = 0;
    icon_sources_.clear();
    if (layout_ == nullptr) return;
    const auto encoded = st::protocol::encode_tile_document(layout_->document());
    if (!encoded.ok()) {
        qWarning().noquote() << "[tile] document encode failed:" << encoded.error();
        return;
    }
    document_payload_ = encoded.value();
    document_revision_ = layout_->revision();
    for (const auto& board : layout_->layout().boards) {
        for (const auto& tile : board.tiles) {
            icon_sources_.insert(st::domain::tile_icon_id(tile),
                                 st::domain::tile_icon_source(tile));
        }
    }
}

}  // namespace st::host
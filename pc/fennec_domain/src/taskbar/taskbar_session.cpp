#include "fennec/domain/taskbar/taskbar_session.h"

#include <QDebug>
#include <QPointer>

#include <algorithm>
#include <utility>

#include "fennec/protocol/constants.h"

namespace fennec::domain {

TaskbarSession::TaskbarSession(CoreExecutor& core, IMessageSender& sender,
                               ITaskbarPort* taskbar, ControlSend send_control,
                               QObject* parent)
    : QObject(parent),
      core_(core),
      sender_(sender),
      taskbar_(taskbar),
      send_control_(std::move(send_control)) {
    if (taskbar_ == nullptr) return;
    auto* core_ptr = &core_;
    const QPointer<TaskbarSession> guard(this);
    taskbar_->setSnapshotCallback([guard, core_ptr](std::vector<TaskbarItem> items) {
        if (!guard) return;
        if (core_ptr->isCoreThread()) {
            guard->handleSnapshot(std::move(items));
        } else {
            core_ptr->post([guard, items = std::move(items)]() mutable {
                if (!guard) return;
                guard->handleSnapshot(std::move(items));
            });
        }
    });
    taskbar_->setIconCallback([guard, core_ptr](std::string icon_id,
                                                std::optional<std::string> png) {
        if (!guard) return;
        if (core_ptr->isCoreThread()) {
            guard->handleIcon(std::move(icon_id), std::move(png));
        } else {
            core_ptr->post([guard, icon_id = std::move(icon_id),
                            png = std::move(png)]() mutable {
                if (!guard) return;
                guard->handleIcon(std::move(icon_id), std::move(png));
            });
        }
    });
}

TaskbarSession::~TaskbarSession() {
    if (taskbar_ == nullptr) return;
    taskbar_->setSessionActive(false);
    taskbar_->setSnapshotCallback({});
    taskbar_->setIconCallback({});
}

void TaskbarSession::reset() {
    active_ = true;
    handshake_done_ = false;
    setSessionActive(false);
}

void TaskbarSession::close() {
    setSessionActive(false);
    active_ = false;
    handshake_done_ = false;
}

void TaskbarSession::setSessionActive(bool active) {
    if (taskbar_ != nullptr) taskbar_->setSessionActive(active);
}

void TaskbarSession::handleAction(const fennec::protocol::TaskbarAction& action) {
    if (taskbar_ == nullptr) return;
    if (!fennec::protocol::taskbar::action::is_valid(action.action)) {
        qWarning() << "[session] TASKBAR_ACTION invalid action=" << action.action;
        return;
    }
    qInfo() << "[session] TASKBAR_ACTION id=0x" << Qt::hex << action.id << "action="
            << Qt::dec << action.action;
    taskbar_->performAction(action.id, action.action);
}

void TaskbarSession::handleIconRequest(const fennec::protocol::TaskbarIconRequest& request) {
    if (taskbar_ != nullptr) taskbar_->requestIcon(request.icon_id);
}

void TaskbarSession::handleSnapshot(std::vector<TaskbarItem> items) {
    if (!active_ || !handshake_done_ || taskbar_ == nullptr) return;
    fennec::protocol::TaskbarSync sync;
    sync.items.reserve(items.size());
    for (const auto& item : items) {
        fennec::protocol::TaskbarItemInfo info;
        info.id = item.id;
        info.state = item.state;
        info.icon_id = item.icon_id;
        info.title = item.title;
        sync.items.push_back(std::move(info));
    }
    qInfo() << "[session] TASKBAR_SYNC items=" << sync.items.size();
    if (send_control_) send_control_(sync);
}

void TaskbarSession::handleIcon(std::string icon_id, std::optional<std::string> png) {
    if (!active_ || !handshake_done_ || taskbar_ == nullptr) return;
    if (!png.has_value() || png->empty()) return;
    const std::string& data = *png;
    std::size_t offset = 0;
    int frames = 0;
    while (offset < data.size()) {
        const std::size_t chunk =
            std::min(data.size() - offset, fennec::protocol::taskbar::MaxChunkDataBytes);
        const bool fin = offset + chunk >= data.size();
        fennec::protocol::TaskbarIcon icon;
        icon.icon_id = icon_id;
        icon.fin = fin;
        icon.data.assign(reinterpret_cast<const std::uint8_t*>(data.data() + offset),
                         reinterpret_cast<const std::uint8_t*>(data.data() + offset + chunk));
        const auto status = sender_.send(icon, SendLane::Interactive);
        if (status != SendStatus::Queued) {
            qWarning() << "[session] TASKBAR_ICON enqueue failed:"
                       << static_cast<int>(status);
            return;
        }
        offset += chunk;
        ++frames;
    }
    qInfo() << "[session] TASKBAR_ICON id="
            << QString::fromStdString(icon_id.substr(0, 8)) << "bytes=" << data.size()
            << "frames=" << frames;
}

}  // namespace fennec::domain
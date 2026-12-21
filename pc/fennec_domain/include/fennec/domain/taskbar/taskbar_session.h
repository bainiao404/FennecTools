// Taskbar collaboration for Session: snapshot/icon publication toward the
// phone and TASKBAR_ACTION/ICON_REQ handling. CoreExecutor-thread only; port
// callbacks are posted there.
#pragma once

#include <QObject>

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "fennec/domain/core_executor.h"
#include "fennec/domain/ports/i_message_sender.h"
#include "fennec/domain/ports/i_taskbar_port.h"
#include "fennec/protocol/messages.h"

namespace fennec::domain {

class TaskbarSession : public QObject {
public:
    using ControlSend = std::function<void(const fennec::protocol::Message&)>;

    TaskbarSession(CoreExecutor& core, IMessageSender& sender, ITaskbarPort* taskbar,
                   ControlSend send_control, QObject* parent = nullptr);
    ~TaskbarSession() override;

    TaskbarSession(const TaskbarSession&) = delete;
    TaskbarSession& operator=(const TaskbarSession&) = delete;

    // Session start/close and handshake completion.
    void reset();
    void close();
    void setHandshakeDone(bool done) { handshake_done_ = done; }
    void setSessionActive(bool active);

    void handleAction(const fennec::protocol::TaskbarAction& action);
    void handleIconRequest(const fennec::protocol::TaskbarIconRequest& request);

private:
    void handleSnapshot(std::vector<TaskbarItem> items);
    void handleIcon(std::string icon_id, std::optional<std::string> png);

    CoreExecutor& core_;
    IMessageSender& sender_;
    ITaskbarPort* taskbar_ = nullptr;
    ControlSend send_control_;
    bool active_ = false;
    bool handshake_done_ = false;
};

}  // namespace fennec::domain
// Windows taskbar mirror service (protocol v1.6). A dedicated STA thread polls windows
// + pinned items, computes the dock snapshot, extracts Shell icons and executes actions.
#pragma once

#include <QByteArray>
#include <QMetaType>
#include <QObject>
#include <QString>
#include <QThread>
#include <QVector>

#include <memory>

#include "fennec/domain/ports/i_taskbar_port.h"

Q_DECLARE_METATYPE(fennec::domain::TaskbarItem)
Q_DECLARE_METATYPE(QVector<fennec::domain::TaskbarItem>)

namespace fennec::platform {

class TaskbarWorker;

class WindowsTaskbarService final : public QObject, public fennec::domain::ITaskbarPort {
    Q_OBJECT

public:
    explicit WindowsTaskbarService(QObject* parent = nullptr);
    ~WindowsTaskbarService() override;

    void setSnapshotCallback(SnapshotCallback callback) override;
    void setIconCallback(IconCallback callback) override;
    void start() override;
    void stop() override;
    void setSessionActive(bool active) override;
    void requestIcon(std::string icon_id) override;
    void performAction(std::int64_t id, std::uint8_t action) override;

private:
    QThread thread_;
    TaskbarWorker* worker_ = nullptr;
    SnapshotCallback snapshot_callback_;
    IconCallback icon_callback_;
    bool started_ = false;
};

std::unique_ptr<fennec::domain::ITaskbarPort> create_windows_taskbar_service();

}  // namespace fennec::platform
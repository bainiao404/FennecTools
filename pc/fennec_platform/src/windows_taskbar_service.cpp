#include "fennec/platform/windows_taskbar_service.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <objbase.h>
#include <shellapi.h>

#include <QDebug>
#include <QElapsedTimer>
#include <QHash>
#include <QMetaObject>
#include <QTimer>

#include <algorithm>
#include <utility>

#include "fennec/domain/taskbar/taskbar_model.h"
#include "fennec/platform/taskbar_probe.h"
#include "fennec/protocol/constants.h"

namespace fennec::platform {
namespace {

struct Target {
    HWND window = nullptr;
    QString launch_path;
};

struct WindowMeta {
    HWND window = nullptr;
    QString title;
    QString identity;
};

QString identity_for_window(const TaskbarWindowInfo& info) { return info.identity; }

std::uint8_t window_state(HWND hwnd) {
    if (IsIconic(hwnd)) return fennec::protocol::taskbar::item_state::Minimized;
    if (GetForegroundWindow() == hwnd) {
        return fennec::protocol::taskbar::item_state::Foreground;
    }
    return fennec::protocol::taskbar::item_state::Normal;
}

void activate_window(HWND hwnd) {
    if (GetForegroundWindow() == hwnd) {
        ShowWindow(hwnd, SW_MINIMIZE);
        return;
    }
    if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);

    const HWND foreground = GetForegroundWindow();
    DWORD foreground_thread = 0;
    if (foreground != nullptr) {
        foreground_thread = GetWindowThreadProcessId(foreground, nullptr);
    }
    const DWORD this_thread = GetCurrentThreadId();
    const bool attached =
        foreground_thread != 0 && foreground_thread != this_thread &&
        AttachThreadInput(this_thread, foreground_thread, TRUE);
    ShowWindow(hwnd, SW_SHOW);
    BringWindowToTop(hwnd);
    if (!SetForegroundWindow(hwnd)) {
        qWarning() << "[taskbar] SetForegroundWindow failed; window raised only";
    }
    if (attached) AttachThreadInput(this_thread, foreground_thread, FALSE);
}

}  // namespace

class TaskbarWorker final : public QObject {
    Q_OBJECT

public slots:
    void initialize() {
        const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        com_initialized_ = SUCCEEDED(hr);
        if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) {
            qWarning() << "[taskbar] COM init failed hr=" << Qt::hex << hr;
        }
        poll_ = new QTimer(this);
        poll_->setInterval(1000);
        poll_->setTimerType(Qt::CoarseTimer);
        connect(poll_, &QTimer::timeout, this, &TaskbarWorker::poll);
        poll_->start();
        pins_elapsed_.start();
        refresh_pins();
        qInfo() << "[taskbar] worker ready; pinned items:" << pins_.size()
                << "com:" << com_initialized_;
        poll();
    }

    void shutdown() {
        if (poll_ != nullptr) poll_->stop();
        if (com_initialized_) {
            CoUninitialize();
            com_initialized_ = false;
        }
    }

    void setSessionActive(bool active) {
        session_active_ = active;
        last_valid_ = false;
        if (active) QTimer::singleShot(0, this, &TaskbarWorker::poll);
    }

    void requestIcon(const QString& icon_id) {
        const QString id = icon_id.trimmed().toLower();
        QByteArray png;
        const auto identity_it = icon_identity_.find(id);
        if (identity_it != icon_identity_.end()) {
            const QString identity = *identity_it;
            const auto cached = icon_cache_.find(identity);
            if (cached != icon_cache_.end()) {
                png = *cached;
            } else {
                png = shellIconPng(identity, 64);
                icon_cache_.insert(identity, png);
                if (png.isEmpty()) {
                    qWarning().noquote() << "[taskbar] icon extraction failed:" << identity;
                }
            }
        } else {
            qWarning().noquote() << "[taskbar] icon request for unknown id" << id;
        }
        emit iconReady(id, png);
    }

    void performAction(qint64 id, quint8 action) {
        const auto it = targets_.find(id);
        if (it == targets_.end()) {
            qWarning() << "[taskbar] action for stale id=" << id;
            return;
        }
        const Target target = *it;
        if (action == fennec::protocol::taskbar::action::Activate && target.window != nullptr) {
            activate_window(target.window);
            qInfo() << "[taskbar] ACTIVATE id=" << id;
        } else if (action == fennec::protocol::taskbar::action::Close &&
                   target.window != nullptr) {
            PostMessageW(target.window, WM_CLOSE, 0, 0);
            qInfo() << "[taskbar] CLOSE id=" << id;
        } else if (action == fennec::protocol::taskbar::action::Launch &&
                   !target.launch_path.isEmpty()) {
            const auto shell_result = ShellExecuteW(
                nullptr, L"open", reinterpret_cast<LPCWSTR>(target.launch_path.utf16()),
                nullptr, nullptr, SW_SHOWNORMAL);
            const auto result = reinterpret_cast<INT_PTR>(shell_result);
            if (result <= 32) {
                qWarning() << "[taskbar] LAUNCH failed" << target.launch_path
                           << "code=" << static_cast<qlonglong>(result);
            } else {
                qInfo().noquote() << "[taskbar] LAUNCH" << target.launch_path;
            }
        } else {
            qWarning() << "[taskbar] action/target mismatch id=" << id
                       << "action=" << action;
        }
    }

signals:
    void snapshotReady(QVector<fennec::domain::TaskbarItem> items);
    void iconReady(QString icon_id, QByteArray png);

private:
    void refresh_pins() {
        if (pins_elapsed_.isValid() && pins_elapsed_.elapsed() < 30'000 &&
            !pins_.isEmpty()) {
            return;
        }
        pins_ = enumeratePinnedItems();
        pins_elapsed_.restart();
    }

    void poll() {
        refresh_pins();
        const QList<TaskbarWindowInfo> windows = enumerateTaskbarWindows();

        QVector<fennec::domain::TaskbarItem> items;
        QHash<qint64, Target> targets;
        QHash<QString, QString> icon_identity;
        std::vector<bool> used(static_cast<std::size_t>(windows.size()), false);

        auto add_window = [&](const TaskbarWindowInfo& info) {
            const auto hwnd = reinterpret_cast<HWND>(info.hwnd);
            fennec::domain::TaskbarItem item;
            item.id = static_cast<std::int64_t>(info.hwnd);
            item.state = window_state(hwnd);
            item.icon_id = fennec::domain::taskbar::compute_icon_id(info.identity)
                               .toStdString();
            item.title = fennec::domain::taskbar::truncate_title(info.title).toStdString();
            items.push_back(item);
            targets.insert(item.id, Target{hwnd, {}});
            icon_identity.insert(QString::fromStdString(item.icon_id), info.identity);
        };

        for (const auto& pin : pins_) {
            int matched = -1;
            for (int i = 0; i < windows.size(); ++i) {
                if (used[static_cast<std::size_t>(i)]) continue;
                if (QString::compare(windows[i].identity, pin.identity,
                                     Qt::CaseInsensitive) != 0) {
                    continue;
                }
                matched = i;
                break;
            }
            if (matched >= 0) {
                used[static_cast<std::size_t>(matched)] = true;
                add_window(windows[matched]);
                continue;
            }
            if (pin.lnk_path.isEmpty()) continue;
            fennec::domain::TaskbarItem item;
            item.id = fennec::domain::taskbar::stable_item_id(pin.lnk_path);
            item.state = fennec::protocol::taskbar::item_state::PinnedNotRunning;
            item.icon_id = fennec::domain::taskbar::compute_icon_id(pin.identity)
                               .toStdString();
            item.title = fennec::domain::taskbar::truncate_title(pin.title).toStdString();
            items.push_back(item);
            targets.insert(item.id, Target{nullptr, pin.lnk_path});
            icon_identity.insert(QString::fromStdString(item.icon_id), pin.identity);
        }

        for (int i = 0; i < windows.size(); ++i) {
            if (used[static_cast<std::size_t>(i)]) continue;
            if (items.size() >= fennec::protocol::taskbar::MaxItems) break;
            add_window(windows[i]);
        }
        if (items.size() > fennec::protocol::taskbar::MaxItems) {
            items.resize(fennec::protocol::taskbar::MaxItems);
        }

        targets_ = targets;
        icon_identity_ = icon_identity;

        std::vector<fennec::domain::TaskbarItem> current;
        current.reserve(static_cast<std::size_t>(items.size()));
        for (const auto& item : items) current.push_back(item);
        if (session_active_ &&
            (!last_valid_ || fennec::domain::taskbar::has_changed(last_, current))) {
            last_ = current;
            last_valid_ = true;
            qInfo() << "[taskbar] snapshot items:" << items.size();
            emit snapshotReady(items);
        } else if (!session_active_) {
            last_.clear();
            last_valid_ = false;
        }
    }

    QTimer* poll_ = nullptr;
    QElapsedTimer pins_elapsed_;
    QList<TaskbarPinInfo> pins_;
    QHash<qint64, Target> targets_;
    QHash<QString, QString> icon_identity_;
    QHash<QString, QByteArray> icon_cache_;
    std::vector<fennec::domain::TaskbarItem> last_;
    bool last_valid_ = false;
    bool session_active_ = false;
    bool com_initialized_ = false;
};

WindowsTaskbarService::WindowsTaskbarService(QObject* parent) : QObject(parent) {
    qRegisterMetaType<fennec::domain::TaskbarItem>("fennec::domain::TaskbarItem");
    qRegisterMetaType<QVector<fennec::domain::TaskbarItem>>(
        "QVector<fennec::domain::TaskbarItem>");
}

WindowsTaskbarService::~WindowsTaskbarService() { stop(); }

void WindowsTaskbarService::setSnapshotCallback(SnapshotCallback callback) {
    snapshot_callback_ = std::move(callback);
}

void WindowsTaskbarService::setIconCallback(IconCallback callback) {
    icon_callback_ = std::move(callback);
}

void WindowsTaskbarService::start() {
    if (started_) return;
    worker_ = new TaskbarWorker;
    worker_->moveToThread(&thread_);
    connect(&thread_, &QThread::finished, worker_, &QObject::deleteLater);
    connect(&thread_, &QThread::started, worker_, &TaskbarWorker::initialize);
    connect(worker_, &TaskbarWorker::snapshotReady, this,
            [this](QVector<fennec::domain::TaskbarItem> items) {
                if (!snapshot_callback_) return;
                std::vector<fennec::domain::TaskbarItem> out;
                out.reserve(static_cast<std::size_t>(items.size()));
                for (const auto& item : items) out.push_back(item);
                snapshot_callback_(std::move(out));
            });
    connect(worker_, &TaskbarWorker::iconReady, this,
            [this](QString id, QByteArray png) {
                if (!icon_callback_) return;
                if (png.isEmpty()) {
                    icon_callback_(id.toStdString(), std::nullopt);
                } else {
                    icon_callback_(id.toStdString(),
                                   std::string(png.constData(),
                                               static_cast<std::size_t>(png.size())));
                }
            });
    thread_.start();
    started_ = true;
}

void WindowsTaskbarService::stop() {
    if (!started_) return;
    if (thread_.isRunning() && worker_ != nullptr) {
        QMetaObject::invokeMethod(worker_, &TaskbarWorker::shutdown,
                                  Qt::BlockingQueuedConnection);
    }
    thread_.quit();
    thread_.wait();
    worker_ = nullptr;
    started_ = false;
}

void WindowsTaskbarService::setSessionActive(bool active) {
    if (!started_ || worker_ == nullptr) return;
    QMetaObject::invokeMethod(
        worker_, [worker = worker_, active]() { worker->setSessionActive(active); },
        Qt::QueuedConnection);
}

void WindowsTaskbarService::requestIcon(std::string icon_id) {
    if (!started_ || worker_ == nullptr) return;
    const QString id = QString::fromStdString(icon_id);
    QMetaObject::invokeMethod(
        worker_, [worker = worker_, id]() { worker->requestIcon(id); },
        Qt::QueuedConnection);
}

void WindowsTaskbarService::performAction(std::int64_t id, std::uint8_t action) {
    if (!started_ || worker_ == nullptr) return;
    QMetaObject::invokeMethod(
        worker_, [worker = worker_, id, action]() { worker->performAction(id, action); },
        Qt::QueuedConnection);
}

std::unique_ptr<fennec::domain::ITaskbarPort> create_windows_taskbar_service() {
    return std::make_unique<WindowsTaskbarService>();
}

}  // namespace fennec::platform

#include "windows_taskbar_service.moc"
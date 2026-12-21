// Taskbar probe (Phase-0 D8): EnumWindows filtering, UWP AUMID, pinned .lnk targets,
// and Shell icon extraction to PNG. This is diagnostic scaffolding for M4; it deliberately
// mirrors WindowsTaskbarService.cs without the polling/diff/action layers.
#pragma once

#include <QByteArray>
#include <QImage>
#include <QList>
#include <QString>

namespace fennec::platform {

struct TaskbarWindowInfo {
    quintptr hwnd = 0;
    QString title;
    QString exe_path;
    QString aumid;
    QString identity;  // "aumid:<id>" or exe path
};

struct TaskbarPinInfo {
    QString title;
    QString lnk_path;
    QString target_path;
    QString identity;
};

// COM must be initialized on the calling thread (COINIT_APARTMENTTHREADED).
QList<TaskbarWindowInfo> enumerateTaskbarWindows();
QList<TaskbarPinInfo> enumeratePinnedItems();

// identity: "aumid:<id>" or a filesystem path. Returns PNG bytes (empty on failure).
QByteArray shellIconPng(const QString& identity, int size = 64);

}  // namespace fennec::platform
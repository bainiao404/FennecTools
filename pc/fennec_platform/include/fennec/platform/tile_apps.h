// Start-menu application catalog for the tile editor (0.42.0). Scans user + common
// Start Menu .lnk files and resolves target/args via IShellLink; desktop apps only
// (UWP entries without a filesystem target are skipped in v1).
#pragma once

#include <QString>
#include <QVector>

namespace fennec::platform {

struct TileAppEntry {
    QString name;
    QString identity;  // absolute exe path
    QString args;
};

// Synchronous scan (COM STA initialized on the calling thread); sorted by name.
QVector<TileAppEntry> scan_tile_apps();

}  // namespace fennec::platform
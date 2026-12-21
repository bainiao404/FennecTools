// Shared Windows browser discovery/icon/open helpers for negative-one widgets.
#pragma once

#include <QIcon>
#include <QString>
#include <QVector>

namespace fennec::negone {

struct BrowserEntry {
    QString name;
    QString exe;
    // Registry key under Clients\StartMenuInternet, when discovered there.
    // Firefox install keys (Firefox-<hash>) are used to map places profiles.
    QString registry_key;
};

struct OpenExternalResult {
    bool ok = false;
    bool fell_back = false;
    QString warning;
    QString error;
};

[[nodiscard]] QVector<BrowserEntry> detect_browsers();
[[nodiscard]] QIcon browser_icon(const QString& exe);
[[nodiscard]] bool browser_paths_equal(const QString& left, const QString& right);

// Empty browser_exe means the system default browser. Only http/https URLs are
// accepted. An unusable explicit browser falls back to the system default and
// reports fell_back/warning.
[[nodiscard]] OpenExternalResult open_external_url(const QString& url,
                                                   const QString& browser_exe);

}  // namespace fennec::negone
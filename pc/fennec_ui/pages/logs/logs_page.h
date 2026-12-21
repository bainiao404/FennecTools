// The "logs" page (stack index 7): runtime log ring buffer, filters and diagnostics.
// Extracted from GateWindow so the shell no longer owns log rendering state.
#pragma once

#include <QString>
#include <QStringList>
#include <QWidget>

#include <functional>
#include <utility>

class QLineEdit;
class QTextEdit;
class QTimer;

namespace fennec::ui {

// Everything LogsPage needs from the composition root. Empty callbacks mean
// the page runs in gate mode (no controller available).
struct LogsPageDeps {
    QString config_dir;
    bool link_connected = false;
    std::function<QString()> diagnostic_summary;
    std::function<void()> open_config_folder;
};

class LogsPage : public QWidget {
public:
    explicit LogsPage(LogsPageDeps deps, QWidget* parent = nullptr);

    void appendLogLine(const QString& line);

private:
    void flushLogs();
    void renderLogs();
    void clearLogBuffer();

    LogsPageDeps deps_;
    QTextEdit* logText_ = nullptr;
    QLineEdit* logSearch_ = nullptr;
    QTimer* logFlushTimer_ = nullptr;
    QStringList logLines_;
    QStringList pendingLogLines_;
    QString logFilter_ = QStringLiteral("ALL");
};

}  // namespace fennec::ui
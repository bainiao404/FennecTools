#include "logs_page.h"

#include <QApplication>
#include <QButtonGroup>
#include <QClipboard>
#include <QDir>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QTextDocument>
#include <QTextEdit>
#include <QTimer>
#include <QVBoxLayout>
#include <utility>

#include "components/widget_components.h"

namespace fennec::ui {
namespace {

QString logLineHtml(const QString& line) {
    QString escaped = line.toHtmlEscaped();
    escaped.replace(QStringLiteral("[INFO]"),
                    QStringLiteral("<span style='color:#5FA8FF;'>[INFO]</span>"));
    escaped.replace(QStringLiteral("[WARN]"),
                    QStringLiteral("<span style='color:#FF9F0A;'>[WARN]</span>"));
    escaped.replace(QStringLiteral("[ERROR]"),
                    QStringLiteral("<span style='color:#FF3B30;'>[ERROR]</span>"));
    return escaped;
}

}  // namespace

LogsPage::LogsPage(LogsPageDeps deps, QWidget* parent)
    : QWidget(parent), deps_(std::move(deps)) {
    setObjectName(QStringLiteral("page-7"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 2, 4, 0);
    layout->setSpacing(14);

    auto* columns = new QWidget(this);
    auto* column_layout = new QHBoxLayout(columns);
    column_layout->setContentsMargins(0, 0, 0, 0);
    column_layout->setSpacing(0);
    auto* left = new QWidget(columns);
    auto* left_layout = new QVBoxLayout(left);
    left_layout->setContentsMargins(kCardShadowSide, kCardShadowTop,
                                     kCardShadowSide, kCardShadowBottom);
    left_layout->setSpacing(0);
    auto* right = new QWidget(columns);
    auto* right_layout = new QVBoxLayout(right);
    right_layout->setContentsMargins(kCardShadowSide, kCardShadowTop,
                                      kCardShadowSide, kCardShadowBottom);
    right_layout->setSpacing(18);

    auto* log_card = makeCard(columns);
    auto* log_layout = new QVBoxLayout(log_card);
    log_layout->setContentsMargins(0, 0, 0, 14);
    log_layout->setSpacing(0);
    auto* clear_log = new QPushButton(QStringLiteral("清空"), log_card);
    clear_log->setObjectName(QStringLiteral("logClearButton"));
    clear_log->setAccessibleName(QStringLiteral("清空日志"));
    auto* open_config = new QPushButton(QStringLiteral("配置目录"), log_card);
    open_config->setObjectName(QStringLiteral("logOpenConfigButton"));
    open_config->setAccessibleName(QStringLiteral("打开配置目录"));
    auto* copy_diag = new QPushButton(QStringLiteral("复制诊断"), log_card);
    copy_diag->setObjectName(QStringLiteral("logCopyDiagButton"));
    copy_diag->setAccessibleName(QStringLiteral("复制诊断信息"));
    copy_diag->setCursor(Qt::PointingHandCursor);
    auto* log_actions = new QWidget(log_card);
    auto* log_actions_layout = new QHBoxLayout(log_actions);
    log_actions_layout->setContentsMargins(0, 0, 0, 0);
    log_actions_layout->setSpacing(8);
    log_actions_layout->addWidget(clear_log);
    log_actions_layout->addWidget(copy_diag);
    log_layout->addWidget(
        makeCardSection(log_card, QStringLiteral("运行日志"), log_actions));

    auto* filter_row = new QWidget(log_card);
    auto* filter_layout = new QHBoxLayout(filter_row);
    filter_layout->setContentsMargins(18, 0, 18, 8);
    filter_layout->setSpacing(6);
    auto* filter_group = new QButtonGroup(filter_row);
    filter_group->setExclusive(true);
    const QStringList filter_names = {QStringLiteral("全部"), QStringLiteral("INFO"),
                                      QStringLiteral("WARN"), QStringLiteral("ERROR")};
    for (int i = 0; i < filter_names.size(); ++i) {
        auto* chip = new QPushButton(filter_names[i], filter_row);
        chip->setObjectName(QStringLiteral("logChip"));
        chip->setAccessibleName(QStringLiteral("日志筛选: ") + filter_names[i]);
        chip->setCheckable(true);
        chip->setChecked(i == 0);
        chip->setCursor(Qt::PointingHandCursor);
        filter_group->addButton(chip, i);
        filter_layout->addWidget(chip);
    }
    filter_layout->addStretch();
    logSearch_ = new QLineEdit(filter_row);
    logSearch_->setObjectName(QStringLiteral("logSearch"));
    logSearch_->setAccessibleName(QStringLiteral("搜索日志"));
    logSearch_->setPlaceholderText(QStringLiteral("搜索日志…"));
    logSearch_->setClearButtonEnabled(true);
    logSearch_->setFixedWidth(230);
    filter_layout->addWidget(logSearch_);
    log_layout->addWidget(filter_row);

    logText_ = new QTextEdit(log_card);
    logText_->setObjectName(QStringLiteral("logText"));
    logText_->setAccessibleName(QStringLiteral("运行日志文本"));
    logText_->setReadOnly(true);
    logText_->setMinimumHeight(430);
    logText_->document()->setMaximumBlockCount(1000);
    {
        QFont log_font(QStringLiteral("Consolas"));
        log_font.setStyleHint(QFont::Monospace);
        log_font.setPixelSize(11);
        logText_->setFont(log_font);
    }
    auto* log_margin = new QWidget(log_card);
    auto* log_margin_layout = new QVBoxLayout(log_margin);
    log_margin_layout->setContentsMargins(18, 0, 18, 0);
    log_margin_layout->addWidget(logText_);
    log_layout->addWidget(log_margin, 1);

    logFlushTimer_ = new QTimer(this);
    logFlushTimer_->setSingleShot(true);
    logFlushTimer_->setInterval(100);
    connect(logFlushTimer_, &QTimer::timeout, this, &LogsPage::flushLogs);
    connect(filter_group, &QButtonGroup::idClicked, this, [this, filter_names](int id) {
        logFilter_ = id == 0 ? QStringLiteral("ALL") : filter_names[id];
        renderLogs();
    });
    connect(logSearch_, &QLineEdit::textChanged, this,
            [this](const QString&) { renderLogs(); });
    connect(clear_log, &QPushButton::clicked, this, [this]() { clearLogBuffer(); });

    if (deps_.open_config_folder) {
        connect(open_config, &QPushButton::clicked, this,
                [this]() { deps_.open_config_folder(); });
        connect(copy_diag, &QPushButton::clicked, this, [this]() {
            QApplication::clipboard()->setText(deps_.diagnostic_summary());
            appendLogLine(QStringLiteral("[INFO] diagnostic summary copied"));
        });
        appendLogLine(QStringLiteral("[INFO] Qt Agent shell ready"));
        appendLogLine(QStringLiteral("[INFO] config %1").arg(deps_.config_dir));
    } else {
        connect(open_config, &QPushButton::clicked, this, [this]() {
            appendLogLine(QStringLiteral("[INFO] config folder is unavailable in gate mode"));
        });
        connect(copy_diag, &QPushButton::clicked, this, [this]() {
            appendLogLine(QStringLiteral("[INFO] diagnostics unavailable in gate mode"));
        });
        appendLogLine(QStringLiteral("23:00:00 [INFO] Gate window ready"));
        appendLogLine(QStringLiteral("23:00:01 [INFO] UIA-friendly controls registered"));
    }
    left_layout->addWidget(log_card);

    auto* info_card = makeCard(columns);
    auto* info_layout = new QVBoxLayout(info_card);
    info_layout->setContentsMargins(0, 0, 0, 12);
    info_layout->setSpacing(0);
    info_layout->addWidget(
        makeCardSection(info_card, QStringLiteral("会话信息"), open_config));
    auto add_info = [info_card, info_layout](const QString& key, const QString& value) {
        auto* row = new QWidget(info_card);
        auto* row_layout = new QHBoxLayout(row);
        row_layout->setContentsMargins(18, 8, 18, 8);
        row_layout->setSpacing(12);
        auto* key_label = new QLabel(key, row);
        key_label->setObjectName(QStringLiteral("rowSub"));
        key_label->setFixedWidth(64);
        auto* value_label = new QLabel(value, row);
        value_label->setObjectName(QStringLiteral("rowTitle"));
        value_label->setWordWrap(true);
        row_layout->addWidget(key_label);
        row_layout->addWidget(value_label, 1);
        info_layout->addWidget(row);
    };
    add_info(QStringLiteral("版本"),
             QStringLiteral("0.44.0 · Qt %1").arg(QString::fromLatin1(qVersion())));
    add_info(QStringLiteral("协议"), QStringLiteral("v2.2 additive · 76 类消息"));
    add_info(QStringLiteral("连接"),
             deps_.config_dir.isEmpty()
                 ? QStringLiteral("Gate 模式")
                 : (deps_.link_connected ? QStringLiteral("已连接")
                                         : QStringLiteral("未连接")));
    add_info(QStringLiteral("配置目录"),
             deps_.config_dir.isEmpty()
                 ? QStringLiteral("不可用")
                 : QDir::toNativeSeparators(deps_.config_dir));
    right_layout->addWidget(info_card);

    auto* diag_card = makeCard(columns);
    auto* diag_layout = new QVBoxLayout(diag_card);
    diag_layout->setContentsMargins(0, 0, 0, 12);
    diag_layout->setSpacing(0);
    diag_layout->addWidget(makeCardSection(
        diag_card, QStringLiteral("诊断摘要"),
        makeTag(QStringLiteral("不含剪贴板内容 / 令牌"), "tagMuted")));
    auto* diag_text = new QLabel(
        deps_.diagnostic_summary ? deps_.diagnostic_summary()
                                 : QStringLiteral("Gate 模式：诊断摘要不可用"),
        diag_card);
    diag_text->setObjectName(QStringLiteral("diagSummary"));
    diag_text->setWordWrap(true);
    diag_text->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto* diag_margin = new QWidget(diag_card);
    auto* diag_margin_layout = new QVBoxLayout(diag_margin);
    diag_margin_layout->setContentsMargins(18, 0, 18, 0);
    diag_margin_layout->addWidget(diag_text);
    diag_layout->addWidget(diag_margin);
    auto* copy_summary = new QPushButton(QStringLiteral("复制摘要"), diag_card);
    copy_summary->setObjectName(QStringLiteral("secondary"));
    copy_summary->setAccessibleName(QStringLiteral("复制诊断摘要"));
    copy_summary->setCursor(Qt::PointingHandCursor);
    auto* summary_row = new QHBoxLayout();
    summary_row->setContentsMargins(18, 8, 18, 4);
    summary_row->addWidget(copy_summary);
    summary_row->addStretch();
    diag_layout->addLayout(summary_row);
    if (deps_.diagnostic_summary) {
        connect(copy_summary, &QPushButton::clicked, this, [this]() {
            QApplication::clipboard()->setText(deps_.diagnostic_summary());
            appendLogLine(QStringLiteral("[INFO] diagnostic summary copied"));
        });
    }
    right_layout->addWidget(diag_card);
    right_layout->addStretch(1);

    column_layout->addWidget(left, 3);
    column_layout->addWidget(right, 2);
    layout->addWidget(columns, 1);
}

void LogsPage::appendLogLine(const QString& line) {
    logLines_.append(line);
    while (logLines_.size() > 1000) logLines_.removeFirst();
    pendingLogLines_.append(line);
    if (logFlushTimer_ == nullptr) {
        renderLogs();
    } else if (!logFlushTimer_->isActive()) {
        logFlushTimer_->start();
    }
}

void LogsPage::flushLogs() {
    if (logText_ == nullptr) {
        pendingLogLines_.clear();
        return;
    }
    if (pendingLogLines_.isEmpty()) return;
    const QString needle = logSearch_ != nullptr ? logSearch_->text().trimmed() : QString();
    const bool filtering = logFilter_ != QStringLiteral("ALL") || !needle.isEmpty();
    if (filtering) {
        pendingLogLines_.clear();
        renderLogs();
        return;
    }
    const QStringList batch = std::move(pendingLogLines_);
    pendingLogLines_.clear();
    for (const QString& line : batch) {
        logText_->append(logLineHtml(line));
    }
    auto* bar = logText_->verticalScrollBar();
    if (bar != nullptr) bar->setValue(bar->maximum());
}

void LogsPage::renderLogs() {
    if (logText_ == nullptr) return;
    if (logFlushTimer_ != nullptr) logFlushTimer_->stop();
    pendingLogLines_.clear();
    const QString needle = logSearch_ != nullptr ? logSearch_->text().trimmed() : QString();
    QStringList out;
    for (const QString& line : logLines_) {
        if (logFilter_ != QStringLiteral("ALL") &&
            !line.contains(QStringLiteral("[") + logFilter_ + QStringLiteral("]"))) {
            continue;
        }
        if (!needle.isEmpty() && !line.contains(needle, Qt::CaseInsensitive)) continue;
        out.append(line);
    }
    QString html = QStringLiteral(
        "<div style='font-family:Consolas,monospace;font-size:11px;color:#D7DAE0;'>");
    for (const QString& line : out) {
        html += logLineHtml(line) + QStringLiteral("<br/>");
    }
    html += QStringLiteral("</div>");
    logText_->setHtml(html);
    auto* bar = logText_->verticalScrollBar();
    if (bar != nullptr) bar->setValue(bar->maximum());
}

void LogsPage::clearLogBuffer() {
    if (logFlushTimer_ != nullptr) logFlushTimer_->stop();
    logLines_.clear();
    pendingLogLines_.clear();
    renderLogs();
}

}  // namespace fennec::ui
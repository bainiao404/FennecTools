#include "screen_time_page.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDate>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFormLayout>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QScrollArea>
#include <QSet>
#include <QShowEvent>
#include <QSpinBox>
#include <QStyle>
#include <QTime>
#include <QTimer>
#include <QToolTip>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

#include "st/host/app_controller.h"

namespace st::ui {
namespace {

constexpr int kRefreshMs = 5000;

QString format_duration(qint64 ms) {
    const qint64 seconds = std::max<qint64>(0, ms) / 1000;
    if (seconds == 0) return QStringLiteral("0 分钟");
    const qint64 hours = seconds / 3600;
    const qint64 minutes = (seconds % 3600) / 60;
    if (hours > 0 && minutes == 0) return QStringLiteral("%1 小时").arg(hours);
    if (hours > 0) return QStringLiteral("%1 小时 %2 分").arg(hours).arg(minutes);
    if (minutes > 0) return QStringLiteral("%1 分钟").arg(minutes);
    return QStringLiteral("%1 秒").arg(seconds);
}

QString format_compact(qint64 ms) {
    const qint64 seconds = std::max<qint64>(0, ms) / 1000;
    if (seconds == 0) return QStringLiteral("0m");
    const qint64 hours = seconds / 3600;
    const qint64 minutes = (seconds % 3600) / 60;
    if (hours > 0) return QStringLiteral("%1h%2m").arg(hours).arg(minutes);
    if (minutes > 0) return QStringLiteral("%1m").arg(minutes);
    return QStringLiteral("%1s").arg(seconds);
}

QString format_axis(qint64 ms) {
    if (ms <= 0) return QStringLiteral("0");
    const qint64 hours = ms / 3600000;
    const qint64 minutes = (ms % 3600000) / 60000;
    if (hours > 0 && minutes == 0) return QStringLiteral("%1h").arg(hours);
    if (hours > 0) return QStringLiteral("%1h%2m").arg(hours).arg(minutes);
    if (minutes > 0) return QStringLiteral("%1m").arg(minutes);
    return QStringLiteral("%1s").arg(ms / 1000);
}

void set_progress_color(QProgressBar* bar, const char* color) {
    if (bar == nullptr) return;
    bar->setStyleSheet(QStringLiteral(
                           "QProgressBar::chunk { background: %1; border-radius: 3px; }")
                           .arg(QString::fromLatin1(color)));
}

void apply_dialog_theme(QDialog* dialog, QWidget* context) {
    if (dialog == nullptr || context == nullptr) return;
    QWidget* top = context->window();
    if (top != nullptr && !top->styleSheet().isEmpty()) {
        dialog->setStyleSheet(top->styleSheet());
    }
}

const char* limit_color(int percent) {
    if (percent >= 100) return "#FF3B30";
    if (percent >= 80) return "#FF9F0A";
    return "#3482FF";
}

QString weekday_label(const QString& day) {
    static const QStringList names = {QStringLiteral("周一"), QStringLiteral("周二"),
                                      QStringLiteral("周三"), QStringLiteral("周四"),
                                      QStringLiteral("周五"), QStringLiteral("周六"),
                                      QStringLiteral("周日")};
    const QDate date = QDate::fromString(day, Qt::ISODate);
    if (!date.isValid()) return QStringLiteral("—");
    return names.value(date.dayOfWeek() - 1);
}

QFrame* make_card(QWidget* parent) {
    auto* card = new QFrame(parent);
    card->setObjectName(QStringLiteral("card"));
    auto* shadow = new QGraphicsDropShadowEffect(card);
    shadow->setBlurRadius(22);
    shadow->setOffset(0, 7);
    shadow->setColor(QColor(17, 19, 24, 28));
    card->setGraphicsEffect(shadow);
    return card;
}

QFrame* make_divider(QWidget* parent) {
    auto* line = new QFrame(parent);
    line->setObjectName(QStringLiteral("rowDivider"));
    line->setFixedHeight(1);
    return line;
}

QLabel* make_tag(const QString& text, const char* tone) {
    auto* label = new QLabel(text);
    label->setObjectName(QString::fromLatin1(tone));
    label->setAccessibleName(text);
    return label;
}

void apply_tag(QLabel* label, const QString& text, const QString& tone) {
    if (label == nullptr) return;
    label->setText(text);
    label->setAccessibleName(text);
    if (label->objectName() != tone) {
        label->setObjectName(tone);
        label->style()->unpolish(label);
        label->style()->polish(label);
    }
}

QWidget* make_segmented(QWidget* parent, const QStringList& labels, int current,
                        const std::function<void(int)>& on_changed,
                        QVector<QPushButton*>* buttons_out) {
    auto* outer = new QWidget(parent);
    outer->setProperty("segmented", true);
    outer->setFixedHeight(34);
    auto* layout = new QHBoxLayout(outer);
    layout->setContentsMargins(3, 3, 3, 3);
    layout->setSpacing(3);
    auto* group = new QButtonGroup(outer);
    group->setExclusive(true);
    for (int i = 0; i < labels.size(); ++i) {
        auto* button = new QPushButton(labels[i], outer);
        button->setObjectName(QStringLiteral("segItem"));
        button->setAccessibleName(labels[i]);
        button->setCheckable(true);
        button->setChecked(i == current);
        button->setCursor(Qt::PointingHandCursor);
        group->addButton(button);
        layout->addWidget(button);
        QObject::connect(button, &QPushButton::clicked, outer,
                         [on_changed, i]() { on_changed(i); });
        if (buttons_out != nullptr) buttons_out->push_back(button);
    }
    return outer;
}

void clear_layout(QLayout* layout) {
    if (layout == nullptr) return;
    while (QLayoutItem* item = layout->takeAt(0)) {
        if (QWidget* widget = item->widget()) widget->deleteLater();
        delete item;
    }
}

QString percent_text(qint64 part, qint64 total) {
    if (total <= 0 || part <= 0) return QStringLiteral("0%");
    const qint64 percent = part * 100 / total;
    return percent == 0 ? QStringLiteral("<1%") : QStringLiteral("%1%").arg(percent);
}

QColor color_for_key(const QString& key) {
    static const QColor colors[] = {QColor(QStringLiteral("#3482FF")),
                                    QColor(QStringLiteral("#00C2B2")),
                                    QColor(QStringLiteral("#A66BFF")),
                                    QColor(QStringLiteral("#FF9F0A")),
                                    QColor(QStringLiteral("#35C759")),
                                    QColor(QStringLiteral("#E3008C"))};
    uint hash = 0;
    for (const QChar c : key) hash = hash * 31u + c.unicode();
    return colors[hash % (sizeof(colors) / sizeof(colors[0]))];
}

bool is_special_app(const QString& app_key) {
    return app_key == QStringLiteral("shell:desktop") ||
           app_key == QStringLiteral("self") ||
           app_key == QStringLiteral("protected") ||
           app_key == QStringLiteral("unknown") ||
           app_key == QStringLiteral("uwp:frame");
}

}  // namespace

class ScreenTimeRing final : public QWidget {
public:
    explicit ScreenTimeRing(QWidget* parent = nullptr) : QWidget(parent) {
        setFixedSize(150, 150);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    }

    void set_data(qint64 used_ms, int goal_minutes, bool dark) {
        used_ms_ = used_ms;
        goal_minutes_ = goal_minutes;
        dark_ = dark;
        update();
    }

    void set_dark(bool dark) {
        dark_ = dark;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF outer = QRectF(rect()).adjusted(12, 12, -12, -12);
        QPen track(dark_ ? QColor(QStringLiteral("#2A2C31"))
                         : QColor(QStringLiteral("#E9EBF0")),
                   10);
        track.setCapStyle(Qt::RoundCap);
        painter.setPen(track);
        painter.drawArc(outer, 90 * 16, -360 * 16);

        if (goal_minutes_ > 0 && used_ms_ > 0) {
            const qint64 goal_ms = static_cast<qint64>(goal_minutes_) * 60 * 1000;
            const double ratio =
                std::clamp(static_cast<double>(used_ms_) / static_cast<double>(goal_ms),
                           0.0, 1.0);
            QPen accent(ratio >= 1.0 ? QColor(QStringLiteral("#FF3B30"))
                                     : QColor(QStringLiteral("#3482FF")),
                        10);
            accent.setCapStyle(Qt::RoundCap);
            painter.setPen(accent);
            painter.drawArc(outer, 90 * 16, -static_cast<int>(ratio * 360 * 16));
        }

        QFont value_font;
        value_font.setBold(true);
        value_font.setPixelSize(22);
        painter.setFont(value_font);
        painter.setPen(dark_ ? QColor(QStringLiteral("#ECEDF0"))
                             : QColor(QStringLiteral("#17181C")));
        painter.drawText(rect(), Qt::AlignCenter, format_compact(used_ms_));

        if (goal_minutes_ > 0) {
            QFont small;
            small.setPixelSize(11);
            painter.setFont(small);
            painter.setPen(dark_ ? QColor(QStringLiteral("#9A9DA6"))
                                 : QColor(QStringLiteral("#8A8D96")));
            const qint64 goal_ms = static_cast<qint64>(goal_minutes_) * 60 * 1000;
            const int percent = static_cast<int>(
                std::clamp(static_cast<double>(used_ms_) * 100.0 / goal_ms, 0.0, 999.0));
            painter.drawText(QRectF(0, rect().center().y() + 18, rect().width(), 20),
                             Qt::AlignCenter, QStringLiteral("%1%").arg(percent));
        }
    }

private:
    qint64 used_ms_ = 0;
    int goal_minutes_ = 0;
    bool dark_ = false;
};

class StackedUsageBar final : public QWidget {
public:
    explicit StackedUsageBar(QWidget* parent = nullptr) : QWidget(parent) {
        setFixedHeight(12);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

    void set_data(const QVector<QPair<qint64, QColor>>& segments, qint64 total,
                  bool dark) {
        segments_ = segments;
        total_ = total;
        dark_ = dark;
        update();
    }

    void set_dark(bool dark) {
        dark_ = dark;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF area = QRectF(rect());
        QPainterPath track;
        track.addRoundedRect(area, 6, 6);
        painter.fillPath(track, dark_ ? QColor(QStringLiteral("#2A2C31"))
                                      : QColor(QStringLiteral("#E9EBF0")));
        if (total_ <= 0) return;

        double x = 0.0;
        for (const auto& segment : segments_) {
            const double width = area.width() * static_cast<double>(segment.first) /
                                 static_cast<double>(total_);
            if (width <= 0.0) continue;
            const QRectF part(x, 0.0, std::max(1.0, width - 1.0), area.height());
            painter.fillPath([&]() {
                QPainterPath path;
                path.addRoundedRect(part, 3, 3);
                return path;
            }(), segment.second);
            x += width;
        }
        if (x < area.width()) {
            const QRectF rest(x, 0.0, area.width() - x, area.height());
            QPainterPath path;
            path.addRoundedRect(rest, 3, 3);
            painter.fillPath(path, dark_ ? QColor(QStringLiteral("#3A3D45"))
                                         : QColor(QStringLiteral("#C9D6EA")));
        }
    }

private:
    QVector<QPair<qint64, QColor>> segments_;
    qint64 total_ = 0;
    bool dark_ = false;
};

class UsageBarChart final : public QWidget {
public:
    explicit UsageBarChart(QWidget* parent = nullptr) : QWidget(parent) {
        setMinimumHeight(140);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        setMouseTracking(true);
    }

    void set_week(const QVector<st::domain::ScreenTimeDaySummary>& days, bool dark) {
        day_mode_ = false;
        dark_ = dark;
        values_.clear();
        labels_.clear();
        tips_.clear();
        for (const auto& day : days) {
            values_.push_back(day.active_ms);
            labels_.push_back(weekday_label(day.day));
            tips_.push_back(QStringLiteral("%1 %2").arg(weekday_label(day.day),
                                                        format_duration(day.active_ms)));
        }
        highlight_ = days.isEmpty() ? -1 : days.size() - 1;
        update();
    }

    void set_hours(const std::array<qint64, st::domain::kScreenTimeHoursPerDay>& hours,
                   bool dark) {
        day_mode_ = true;
        dark_ = dark;
        values_.clear();
        labels_.clear();
        tips_.clear();
        for (int i = 0; i < static_cast<int>(hours.size()); ++i) {
            values_.push_back(hours[i]);
            labels_.push_back(i % 3 == 0 || i == 23 ? QString::number(i)
                                                    : QString());
            tips_.push_back(QStringLiteral("%1:00 %2")
                                .arg(QString::number(i).rightJustified(2, QLatin1Char('0')),
                                     format_duration(hours[i])));
        }
        highlight_ = QTime::currentTime().hour();
        update();
    }

    void set_dark(bool dark) {
        dark_ = dark;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const QRectF plot = QRectF(rect()).adjusted(38, 14, -8, -24);
        bar_rects_.clear();
        if (values_.isEmpty() || plot.width() <= 0 || plot.height() <= 0) return;

        qint64 max_value = 60000;
        for (const qint64 value : values_) max_value = std::max(max_value, value);
        qint64 step_ms = 60000;
        if (max_value > 60 * 60000) {
            step_ms = 3600000;
        } else if (max_value > 30 * 60000) {
            step_ms = 30 * 60000;
        } else if (max_value > 10 * 60000) {
            step_ms = 5 * 60000;
        }
        max_value = ((max_value + step_ms - 1) / step_ms) * step_ms;

        const QColor grid = dark_ ? QColor(QStringLiteral("#2A2C31"))
                                  : QColor(QStringLiteral("#F1F2F6"));
        const QColor text = dark_ ? QColor(QStringLiteral("#9A9DA6"))
                                  : QColor(QStringLiteral("#8A8D96"));
        QFont label_font;
        label_font.setPixelSize(10);
        painter.setFont(label_font);
        for (int step = 0; step <= 2; ++step) {
            const qint64 value = max_value * step / 2;
            const qreal y = plot.bottom() - plot.height() * step / 2.0;
            painter.setPen(grid);
            painter.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
            painter.setPen(text);
            painter.drawText(QRectF(0, y - 8, 34, 16), Qt::AlignRight | Qt::AlignVCenter,
                             format_axis(value));
        }

        const int count = values_.size();
        const qreal slot = plot.width() / count;
        const qreal bar_width = std::max<qreal>(7.0, slot * 0.55);
        for (int i = 0; i < count; ++i) {
            const qreal height =
                values_[i] <= 0
                    ? 2.0
                    : std::max<qreal>(3.0, plot.height() *
                                               static_cast<double>(values_[i]) / max_value);
            const qreal x = plot.left() + slot * i + (slot - bar_width) / 2.0;
            const QRectF bar(x, plot.bottom() - height, bar_width, height);
            QColor color;
            if (i == highlight_) {
                color = QColor(QStringLiteral("#3482FF"));
            } else if (values_[i] <= 0) {
                color = dark_ ? QColor(QStringLiteral("#33363D"))
                              : QColor(QStringLiteral("#E9EBF0"));
            } else {
                color = dark_ ? QColor(QStringLiteral("#3A4A66"))
                              : QColor(QStringLiteral("#C9D6EA"));
            }
            painter.setPen(Qt::NoPen);
            painter.setBrush(color);
            painter.drawRoundedRect(bar, 3, 3);
            bar_rects_.push_back(bar);

            if (i < labels_.size() && !labels_[i].isEmpty()) {
                painter.setPen(text);
                painter.drawText(QRectF(plot.left() + slot * i, plot.bottom() + 4,
                                        slot, 16),
                                 Qt::AlignCenter, labels_[i]);
            }
        }
    }

    void mouseMoveEvent(QMouseEvent* event) override {
        for (int i = 0; i < bar_rects_.size(); ++i) {
            QRectF hit = bar_rects_[i].adjusted(-4, -6, 4, 6);
            if (!hit.contains(event->position())) continue;
            if (i < tips_.size()) {
                QToolTip::showText(event->globalPosition().toPoint(), tips_[i], this);
            }
            return;
        }
        QToolTip::hideText();
    }

    void leaveEvent(QEvent* event) override {
        QToolTip::hideText();
        QWidget::leaveEvent(event);
    }

private:
    QVector<qint64> values_;
    QStringList labels_;
    QStringList tips_;
    QVector<QRectF> bar_rects_;
    int highlight_ = -1;
    bool day_mode_ = false;
    bool dark_ = false;
};

ScreenTimePage::ScreenTimePage(st::host::AppController* controller, QWidget* parent)
    : QWidget(parent), controller_(controller) {
    setObjectName(QStringLiteral("page-6"));
    buildUi();
    if (controller_ != nullptr) {
        connect(controller_, &st::host::AppController::screenTimeChanged, this,
                &ScreenTimePage::refresh);
    }
}

void ScreenTimePage::buildUi() {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(28, 0, 28, 24);
    root->setSpacing(14);

    auto* header = new QWidget(this);
    auto* header_layout = new QHBoxLayout(header);
    header_layout->setContentsMargins(2, 20, 2, 8);
    header_layout->setSpacing(16);
    auto* header_text = new QVBoxLayout();
    header_text->setSpacing(5);
    auto* title = new QLabel(QStringLiteral("屏幕时间"), header);
    title->setObjectName(QStringLiteral("pageTitle"));
    title->setAccessibleName(QStringLiteral("屏幕时间"));
    header_text->addWidget(title);
    auto* subtitle = new QLabel(
        QStringLiteral("仅统计本机使用情况，数据保存在本地，不上传。"), header);
    subtitle->setObjectName(QStringLiteral("pageSubtitle"));
    subtitle->setWordWrap(true);
    header_text->addWidget(subtitle);
    header_layout->addLayout(header_text, 1);

    auto* actions = new QWidget(header);
    auto* action_layout = new QHBoxLayout(actions);
    action_layout->setContentsMargins(0, 0, 0, 2);
    action_layout->setSpacing(8);
    action_layout->addWidget(make_tag(QStringLiteral("仅本机"), "tagMuted"));
    settingsButton_ = new QPushButton(QStringLiteral("设置"), actions);
    settingsButton_->setObjectName(QStringLiteral("screenTimeSettingsButton"));
    settingsButton_->setAccessibleName(QStringLiteral("屏幕时间设置"));
    settingsButton_->setCursor(Qt::PointingHandCursor);
    connect(settingsButton_, &QPushButton::clicked, this, &ScreenTimePage::openSettings);
    action_layout->addWidget(settingsButton_);
    header_layout->addWidget(actions, 0, Qt::AlignBottom);
    root->addWidget(header);

    if (controller_ == nullptr) {
        auto* card = make_card(this);
        auto* layout = new QVBoxLayout(card);
        layout->setContentsMargins(18, 18, 18, 18);
        auto* label = new QLabel(QStringLiteral("Gate 模式未启用屏幕时间统计。"), card);
        label->setObjectName(QStringLiteral("rowSub"));
        label->setWordWrap(true);
        layout->addWidget(label);
        root->addWidget(card);
        root->addStretch(1);
        settingsButton_->setEnabled(false);
        return;
    }

    auto* scroll = new QScrollArea(this);
    scroll->setObjectName(QStringLiteral("screenTimeScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* content = new QWidget(scroll);
    auto* column = new QVBoxLayout(content);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(16);

    auto* top = new QHBoxLayout();
    top->setSpacing(16);
    auto* hero = make_card(content);
    buildHero(hero);
    top->addWidget(hero, 1);
    auto* chart_card = make_card(content);
    buildChart(chart_card);
    top->addWidget(chart_card, 1);
    column->addLayout(top);

    auto* ranking = make_card(content);
    buildRanking(ranking);
    column->addWidget(ranking);

    auto* input_stats = make_card(content);
    buildInputStats(input_stats);
    column->addWidget(input_stats);

    auto* heat_header = new QWidget(content);
    buildHeatHeader(heat_header);
    column->addWidget(heat_header);
    auto* keyboard_heat = make_card(content);
    buildKeyboardHeat(keyboard_heat);
    column->addWidget(keyboard_heat);
    auto* pointer_heat = make_card(content);
    buildPointerHeat(pointer_heat);
    column->addWidget(pointer_heat);

    auto* bottom = new QHBoxLayout();
    bottom->setSpacing(16);
    auto* limits = make_card(content);
    buildLimits(limits);
    bottom->addWidget(limits, 1);
    auto* quiet = make_card(content);
    buildQuietHours(quiet);
    bottom->addWidget(quiet, 1);
    column->addLayout(bottom);

    auto* breaks = make_card(content);
    buildBreakReminders(breaks);
    column->addWidget(breaks);
    column->addStretch(1);

    scroll->setWidget(content);
    root->addWidget(scroll, 1);

    refreshTimer_ = new QTimer(this);
    refreshTimer_->setInterval(kRefreshMs);
    connect(refreshTimer_, &QTimer::timeout, this, &ScreenTimePage::refresh);
    refresh();
}

void ScreenTimePage::buildHero(QWidget* parent) {
    auto* layout = new QVBoxLayout(parent);
    layout->setContentsMargins(18, 16, 18, 16);
    layout->setSpacing(12);

    auto* head = new QHBoxLayout();
    head->setSpacing(8);
    auto* title = new QLabel(QStringLiteral("今日使用"), parent);
    title->setObjectName(QStringLiteral("sectionTitle"));
    head->addWidget(title, 1);
    statusTag_ = make_tag(QStringLiteral("正在统计"), "tagOk");
    head->addWidget(statusTag_);
    layout->addLayout(head);

    auto* body = new QHBoxLayout();
    body->setSpacing(16);
    ring_ = new ScreenTimeRing(parent);
    ring_->setAccessibleName(QStringLiteral("今日使用目标环"));
    body->addWidget(ring_, 0, Qt::AlignTop);

    auto* info = new QVBoxLayout();
    info->setSpacing(5);
    durationLabel_ = new QLabel(QStringLiteral("0 分钟"), parent);
    durationLabel_->setObjectName(QStringLiteral("screenTimeValue"));
    durationLabel_->setAccessibleName(QStringLiteral("今日使用时长"));
    info->addWidget(durationLabel_);
    goalLabel_ = new QLabel(QStringLiteral("未设置每日目标"), parent);
    goalLabel_->setObjectName(QStringLiteral("screenTimeGoal"));
    goalLabel_->setWordWrap(true);
    info->addWidget(goalLabel_);
    metaLabel_ = new QLabel(parent);
    metaLabel_->setObjectName(QStringLiteral("screenTimeMeta"));
    metaLabel_->setWordWrap(true);
    info->addWidget(metaLabel_);
    info->addSpacing(6);
    stacked_ = new StackedUsageBar(parent);
    info->addWidget(stacked_);
    stackedLegend_ = new QLabel(parent);
    stackedLegend_->setObjectName(QStringLiteral("screenTimeLegend"));
    stackedLegend_->setWordWrap(true);
    info->addWidget(stackedLegend_);
    info->addStretch(1);
    body->addLayout(info, 1);
    layout->addLayout(body, 1);
}

void ScreenTimePage::buildChart(QWidget* parent) {
    auto* layout = new QVBoxLayout(parent);
    layout->setContentsMargins(18, 16, 18, 16);
    layout->setSpacing(10);

    auto* head = new QHBoxLayout();
    head->setSpacing(8);
    auto* title = new QLabel(QStringLiteral("使用趋势"), parent);
    title->setObjectName(QStringLiteral("sectionTitle"));
    head->addWidget(title, 1);
    QVector<QPushButton*> buttons;
    auto* segmented = make_segmented(
        parent, {QStringLiteral("最近 7 天"), QStringLiteral("今天 24 小时")}, 0,
        [this](int index) {
            chart_day_mode_ = index == 1;
            refreshChart();
        },
        &buttons);
    chartWeekButton_ = buttons.value(0);
    chartDayButton_ = buttons.value(1);
    head->addWidget(segmented);
    layout->addLayout(head);

    chart_ = new UsageBarChart(parent);
    chart_->setObjectName(QStringLiteral("screenTimeChart"));
    chart_->setAccessibleName(QStringLiteral("使用趋势图"));
    layout->addWidget(chart_, 1);
    chartSummaryLabel_ = new QLabel(parent);
    chartSummaryLabel_->setObjectName(QStringLiteral("rowSub"));
    chartSummaryLabel_->setWordWrap(true);
    layout->addWidget(chartSummaryLabel_);
}

void ScreenTimePage::buildRanking(QWidget* parent) {
    auto* layout = new QVBoxLayout(parent);
    layout->setContentsMargins(18, 16, 18, 12);
    layout->setSpacing(8);

    auto* head = new QHBoxLayout();
    head->setSpacing(8);
    auto* title = new QLabel(QStringLiteral("应用使用排行"), parent);
    title->setObjectName(QStringLiteral("sectionTitle"));
    head->addWidget(title, 1);
    QVector<QPushButton*> buttons;
    auto* segmented = make_segmented(
        parent, {QStringLiteral("今天"), QStringLiteral("本周")}, 0,
        [this](int index) {
            week_ranking_ = index == 1;
            refreshRanking();
        },
        &buttons);
    rankTodayButton_ = buttons.value(0);
    rankWeekButton_ = buttons.value(1);
    head->addWidget(segmented);
    layout->addLayout(head);

    rankingHost_ = new QWidget(parent);
    rankingHost_->setObjectName(QStringLiteral("screenTimeRanking"));
    rankingHost_->setAccessibleName(QStringLiteral("应用使用排行"));
    auto* host_layout = new QVBoxLayout(rankingHost_);
    host_layout->setContentsMargins(0, 0, 0, 0);
    host_layout->setSpacing(0);
    layout->addWidget(rankingHost_);
}

void ScreenTimePage::buildInputStats(QWidget* parent) {
    parent->setAccessibleName(QStringLiteral("输入统计"));
    auto* layout = new QVBoxLayout(parent);
    layout->setContentsMargins(18, 16, 18, 14);
    layout->setSpacing(10);

    auto* head = new QHBoxLayout();
    head->setSpacing(8);
    auto* title = new QLabel(QStringLiteral("输入统计"), parent);
    title->setObjectName(QStringLiteral("sectionTitle"));
    head->addWidget(title, 1);
    head->addWidget(make_tag(QStringLiteral("仅聚合计数"), "tagMuted"));
    layout->addLayout(head);

    auto* metrics = new QHBoxLayout();
    metrics->setSpacing(24);
    auto add_metric = [&](const QString& label_text, const QString& object_name,
                          QLabel** value_label) {
        auto* block = new QWidget(parent);
        auto* block_layout = new QVBoxLayout(block);
        block_layout->setContentsMargins(0, 0, 0, 0);
        block_layout->setSpacing(2);
        auto* value = new QLabel(QStringLiteral("0"), block);
        value->setObjectName(object_name);
        value->setAccessibleName(label_text);
        block_layout->addWidget(value);
        auto* label = new QLabel(label_text, block);
        label->setObjectName(QStringLiteral("inputLabel"));
        block_layout->addWidget(label);
        metrics->addWidget(block, 1);
        *value_label = value;
    };
    add_metric(QStringLiteral("键盘按键"), QStringLiteral("screenTimeInputKey"),
               &inputKeyLabel_);
    add_metric(QStringLiteral("鼠标点击"), QStringLiteral("screenTimeInputClick"),
               &inputClickLabel_);
    add_metric(QStringLiteral("滚轮格数"), QStringLiteral("screenTimeInputWheel"),
               &inputWheelLabel_);
    add_metric(QStringLiteral("鼠标移动"), QStringLiteral("screenTimeInputMove"),
               &inputMoveLabel_);
    layout->addLayout(metrics);

    inputWeekLabel_ = new QLabel(parent);
    inputWeekLabel_->setObjectName(QStringLiteral("rowSub"));
    inputWeekLabel_->setWordWrap(true);
    layout->addWidget(inputWeekLabel_);
    inputStatusLabel_ = new QLabel(parent);
    inputStatusLabel_->setObjectName(QStringLiteral("hintText"));
    inputStatusLabel_->setWordWrap(true);
    layout->addWidget(inputStatusLabel_);
}

void ScreenTimePage::buildHeatHeader(QWidget* parent) {
    auto* layout = new QHBoxLayout(parent);
    layout->setContentsMargins(2, 6, 2, 0);
    layout->setSpacing(10);
    auto* title = new QLabel(QStringLiteral("输入热点图"), parent);
    title->setObjectName(QStringLiteral("sectionTitle"));
    layout->addWidget(title);
    heatHeaderHint_ = new QLabel(
        QStringLiteral("只保存聚合计数：逐键次数与 128×72 屏幕网格"), parent);
    heatHeaderHint_->setObjectName(QStringLiteral("rowSub"));
    heatHeaderHint_->setAccessibleName(QStringLiteral("热点图说明"));
    heatHeaderHint_->setWordWrap(true);
    layout->addWidget(heatHeaderHint_, 1);

    QVector<QPushButton*> buttons;
    auto* segmented = make_segmented(
        parent, {QStringLiteral("今日"), QStringLiteral("最近 7 天"),
                 QStringLiteral("最近 30 天")},
        0,
        [this](int index) {
            heat_days_ = index == 0 ? 1 : (index == 1 ? 7 : 30);
            refreshHeatmaps();
        },
        &buttons);
    segmented->setObjectName(QStringLiteral("screenTimeHeatRange"));
    segmented->setAccessibleName(QStringLiteral("热点图时间范围"));
    layout->addWidget(segmented);
}

void ScreenTimePage::buildKeyboardHeat(QWidget* parent) {
    auto* layout = new QVBoxLayout(parent);
    layout->setContentsMargins(18, 16, 18, 14);
    layout->setSpacing(8);

    auto* head = new QHBoxLayout();
    head->setSpacing(8);
    auto* title = new QLabel(QStringLiteral("键盘热图"), parent);
    title->setObjectName(QStringLiteral("sectionTitle"));
    head->addWidget(title, 1);
    head->addWidget(make_tag(QStringLiteral("物理按键"), "tagMuted"));
    layout->addLayout(head);

    keyboardHeat_ = new KeyboardHeatmapWidget(parent);
    keyboardHeat_->setObjectName(QStringLiteral("screenTimeKeyboardHeat"));
    keyboardHeat_->setAccessibleName(QStringLiteral("键盘热图"));
    layout->addWidget(keyboardHeat_, 1);

    keyboardHeatStats_ = new QLabel(parent);
    keyboardHeatStats_->setObjectName(QStringLiteral("screenTimeKeyboardHeatStats"));
    keyboardHeatStats_->setAccessibleName(QStringLiteral("键盘热图统计"));
    keyboardHeatStats_->setWordWrap(true);
    layout->addWidget(keyboardHeatStats_);
    auto* hint = new QLabel(
        QStringLiteral("颜色越亮表示次数越多；悬停可查看单个键位。"), parent);
    hint->setObjectName(QStringLiteral("hintText"));
    hint->setWordWrap(true);
    layout->addWidget(hint);
}

void ScreenTimePage::buildPointerHeat(QWidget* parent) {
    auto* layout = new QVBoxLayout(parent);
    layout->setContentsMargins(18, 16, 18, 14);
    layout->setSpacing(8);

    auto* head = new QHBoxLayout();
    head->setSpacing(8);
    auto* title = new QLabel(QStringLiteral("鼠标热图"), parent);
    title->setObjectName(QStringLiteral("sectionTitle"));
    head->addWidget(title, 1);
    QVector<QPushButton*> buttons;
    auto* layer = make_segmented(
        parent, {QStringLiteral("移动"), QStringLiteral("点击"), QStringLiteral("叠加")},
        2,
        [this](int index) {
            pointer_layer_ = index == 0   ? HeatLayer::Move
                             : index == 1 ? HeatLayer::Click
                                          : HeatLayer::Both;
            if (pointerHeat_ != nullptr) pointerHeat_->set_layer(pointer_layer_);
            refreshHeatmaps();
        },
        &buttons);
    layer->setObjectName(QStringLiteral("screenTimePointerLayer"));
    layer->setAccessibleName(QStringLiteral("鼠标热图图层"));
    head->addWidget(layer);
    layout->addLayout(head);

    pointerHeat_ = new PointerHeatmapWidget(parent);
    pointerHeat_->setObjectName(QStringLiteral("screenTimePointerHeat"));
    pointerHeat_->setAccessibleName(QStringLiteral("鼠标热图"));
    layout->addWidget(pointerHeat_, 1);

    pointerHeatStats_ = new QLabel(parent);
    pointerHeatStats_->setObjectName(QStringLiteral("screenTimePointerHeatStats"));
    pointerHeatStats_->setAccessibleName(QStringLiteral("鼠标热图统计"));
    pointerHeatStats_->setWordWrap(true);
    layout->addWidget(pointerHeatStats_);
    auto* hint = new QLabel(
        QStringLiteral("光标每秒采样一次，点击按落点统计；只保存 128×72 网格计数，"
                       "不保存原始坐标。"),
        parent);
    hint->setObjectName(QStringLiteral("hintText"));
    hint->setWordWrap(true);
    layout->addWidget(hint);
}

void ScreenTimePage::buildLimits(QWidget* parent) {
    auto* layout = new QVBoxLayout(parent);
    layout->setContentsMargins(18, 16, 18, 14);
    layout->setSpacing(8);

    auto* head = new QHBoxLayout();
    head->setSpacing(8);
    auto* title = new QLabel(QStringLiteral("使用限额"), parent);
    title->setObjectName(QStringLiteral("sectionTitle"));
    head->addWidget(title, 1);
    addLimitButton_ = new QPushButton(QStringLiteral("添加限额"), parent);
    addLimitButton_->setObjectName(QStringLiteral("screenTimeAddLimitButton"));
    addLimitButton_->setAccessibleName(QStringLiteral("添加限额"));
    addLimitButton_->setCursor(Qt::PointingHandCursor);
    connect(addLimitButton_, &QPushButton::clicked, this, &ScreenTimePage::openAddLimit);
    head->addWidget(addLimitButton_);
    layout->addLayout(head);

    auto* hint = new QLabel(
        QStringLiteral("按应用设置每日额度；80%/100% 只发提醒，不自动关闭应用。"), parent);
    hint->setObjectName(QStringLiteral("rowSub"));
    hint->setWordWrap(true);
    layout->addWidget(hint);

    limitsHost_ = new QWidget(parent);
    limitsHost_->setObjectName(QStringLiteral("screenTimeLimits"));
    limitsHost_->setAccessibleName(QStringLiteral("使用限额"));
    auto* host_layout = new QVBoxLayout(limitsHost_);
    host_layout->setContentsMargins(0, 0, 0, 0);
    host_layout->setSpacing(0);
    layout->addWidget(limitsHost_);
}

void ScreenTimePage::buildBreakReminders(QWidget* parent) {
    auto* layout = new QVBoxLayout(parent);
    layout->setContentsMargins(18, 16, 18, 14);
    layout->setSpacing(8);

    auto* head = new QHBoxLayout();
    head->setSpacing(8);
    auto* title = new QLabel(QStringLiteral("连续使用提醒"), parent);
    title->setObjectName(QStringLiteral("sectionTitle"));
    head->addWidget(title, 1);
    addBreakButton_ = new QPushButton(QStringLiteral("添加提醒"), parent);
    addBreakButton_->setObjectName(QStringLiteral("screenTimeAddBreakReminder"));
    addBreakButton_->setAccessibleName(QStringLiteral("添加连续使用提醒"));
    addBreakButton_->setCursor(Qt::PointingHandCursor);
    connect(addBreakButton_, &QPushButton::clicked, this,
            [this]() { openBreakReminderDialog(); });
    head->addWidget(addBreakButton_);
    layout->addLayout(head);

    auto* hint = new QLabel(
        QStringLiteral("默认关闭。按应用设置阈值；连续在前台使用达到阈值时提醒一次，"
                       "切换应用或空闲后重新计时。"),
        parent);
    hint->setObjectName(QStringLiteral("rowSub"));
    hint->setWordWrap(true);
    layout->addWidget(hint);

    breakHost_ = new QWidget(parent);
    breakHost_->setObjectName(QStringLiteral("screenTimeBreakReminders"));
    breakHost_->setAccessibleName(QStringLiteral("连续使用提醒"));
    auto* host_layout = new QVBoxLayout(breakHost_);
    host_layout->setContentsMargins(0, 0, 0, 0);
    host_layout->setSpacing(0);
    layout->addWidget(breakHost_);
}

void ScreenTimePage::buildQuietHours(QWidget* parent) {
    auto* layout = new QVBoxLayout(parent);
    layout->setContentsMargins(18, 16, 18, 14);
    layout->setSpacing(8);

    auto* head = new QHBoxLayout();
    head->setSpacing(8);
    auto* title = new QLabel(QStringLiteral("停用时间"), parent);
    title->setObjectName(QStringLiteral("sectionTitle"));
    head->addWidget(title, 1);
    quietCheck_ = new QCheckBox(parent);
    quietCheck_->setObjectName(QStringLiteral("screenTimeQuietCheck"));
    quietCheck_->setAccessibleName(QStringLiteral("启用停用时间"));
    connect(quietCheck_, &QCheckBox::toggled, this, [this](bool checked) {
        if (updating_ || controller_ == nullptr) return;
        controller_->setScreenTimeQuietEnabled(checked);
        refreshQuietHours();
    });
    head->addWidget(quietCheck_);
    layout->addLayout(head);

    auto* description = new QLabel(
        QStringLiteral("到点仅提醒休息，不锁定电脑，也不改变屏幕颜色。"), parent);
    description->setObjectName(QStringLiteral("rowSub"));
    description->setWordWrap(true);
    layout->addWidget(description);

    auto* time_row = new QHBoxLayout();
    time_row->setSpacing(8);
    auto* label = new QLabel(QStringLiteral("每天"), parent);
    label->setObjectName(QStringLiteral("rowSub"));
    time_row->addWidget(label);
    const QRegularExpressionValidator* validator = new QRegularExpressionValidator(
        QRegularExpression(QStringLiteral("[0-2][0-9]:[0-5][0-9]")), parent);
    quietStart_ = new QLineEdit(parent);
    quietStart_->setObjectName(QStringLiteral("screenTimeQuietStart"));
    quietStart_->setFixedWidth(68);
    quietStart_->setAlignment(Qt::AlignCenter);
    quietStart_->setValidator(validator);
    quietStart_->setAccessibleName(QStringLiteral("停用时间开始"));
    quietEnd_ = new QLineEdit(parent);
    quietEnd_->setObjectName(QStringLiteral("screenTimeQuietEnd"));
    quietEnd_->setFixedWidth(68);
    quietEnd_->setAlignment(Qt::AlignCenter);
    quietEnd_->setValidator(validator);
    quietEnd_->setAccessibleName(QStringLiteral("停用时间结束"));
    auto* dash = new QLabel(QStringLiteral("–"), parent);
    dash->setObjectName(QStringLiteral("rowSub"));
    time_row->addWidget(quietStart_);
    time_row->addWidget(dash);
    time_row->addWidget(quietEnd_);
    time_row->addStretch(1);
    layout->addLayout(time_row);

    auto commit = [this]() {
        if (updating_ || controller_ == nullptr) return;
        controller_->setScreenTimeQuietWindow(quietStart_->text().trimmed(),
                                              quietEnd_->text().trimmed());
        refreshQuietHours();
    };
    connect(quietStart_, &QLineEdit::editingFinished, this, commit);
    connect(quietEnd_, &QLineEdit::editingFinished, this, commit);

    quietStatus_ = new QLabel(parent);
    quietStatus_->setObjectName(QStringLiteral("rowSub"));
    quietStatus_->setWordWrap(true);
    layout->addWidget(quietStatus_);
    layout->addStretch(1);
}

void ScreenTimePage::refresh() {
    if (controller_ == nullptr) return;
    today_ = controller_->screenTimeToday();
    week_ = controller_->screenTimeDays(7);
    limits_ = controller_->screenTimeLimits();
    break_reminders_ = controller_->screenTimeBreakReminders();
    refreshHero();
    refreshChart();
    refreshRanking();
    refreshInputStats();
    refreshHeatmaps();
    refreshLimits();
    refreshBreakReminders();
    refreshQuietHours();
}

void ScreenTimePage::refreshHero() {
    if (durationLabel_ == nullptr) return;
    durationLabel_->setText(format_duration(today_.summary.active_ms));
    const int goal = controller_ != nullptr ? controller_->screenTimeDailyGoalMinutes() : 0;
    if (goal > 0) {
        const qint64 goal_ms = static_cast<qint64>(goal) * 60 * 1000;
        if (today_.summary.active_ms >= goal_ms) {
            goalLabel_->setText(QStringLiteral("目标 %1 · 已超出 %2")
                                    .arg(format_duration(goal_ms),
                                         format_duration(today_.summary.active_ms - goal_ms)));
        } else {
            goalLabel_->setText(QStringLiteral("目标 %1 · 还差 %2")
                                    .arg(format_duration(goal_ms),
                                         format_duration(goal_ms -
                                                         today_.summary.active_ms)));
        }
    } else {
        goalLabel_->setText(QStringLiteral("未设置每日目标"));
    }
    metaLabel_->setText(QStringLiteral("解锁 %1 次 · 最长 %2 · 亮屏 %3")
                            .arg(today_.summary.unlock_count)
                            .arg(format_compact(today_.summary.longest_session_ms),
                                 format_compact(today_.summary.screen_on_ms)));
    if (ring_ != nullptr) ring_->set_data(today_.summary.active_ms, goal, dark_);
    updateStatusTag();

    QVector<QPair<qint64, QColor>> segments;
    QStringList legend;
    const qint64 total = today_.summary.active_ms;
    static const QColor colors[] = {QColor(QStringLiteral("#3482FF")),
                                    QColor(QStringLiteral("#00C2B2")),
                                    QColor(QStringLiteral("#A66BFF")),
                                    QColor(QStringLiteral("#FF9F0A")),
                                    QColor(QStringLiteral("#35C759"))};
    qint64 covered = 0;
    for (int i = 0; i < today_.apps.size() && i < 5; ++i) {
        const auto& app = today_.apps[i];
        if (app.active_ms <= 0) continue;
        segments.push_back({app.active_ms, colors[i]});
        covered += app.active_ms;
        legend.push_back(QStringLiteral("%1 %2")
                             .arg(app.display_name.isEmpty() ? app.app_key
                                                            : app.display_name,
                                  percent_text(app.active_ms, total)));
    }
    if (total > covered) {
        segments.push_back({total - covered, QColor(QStringLiteral("#C9D6EA"))});
        legend.push_back(QStringLiteral("其他 %1").arg(percent_text(total - covered, total)));
    }
    if (stacked_ != nullptr) stacked_->set_data(segments, total, dark_);
    if (stackedLegend_ != nullptr) {
        stackedLegend_->setText(legend.isEmpty() ? QStringLiteral("今天还没有使用记录")
                                                 : legend.join(QStringLiteral(" · ")));
    }
}

void ScreenTimePage::refreshChart() {
    if (chart_ == nullptr) return;
    if (chart_day_mode_) {
        chart_->set_hours(today_.hourly_ms, dark_);
        qint64 peak = 0;
        for (const qint64 value : today_.hourly_ms) peak = std::max(peak, value);
        chartSummaryLabel_->setText(QStringLiteral("今天 24 小时分布 · 峰值 %1")
                                        .arg(format_duration(peak)));
    } else {
        chart_->set_week(week_, dark_);
        qint64 total = 0;
        qint64 peak = 0;
        for (const auto& day : week_) {
            total += day.active_ms;
            peak = std::max(peak, day.active_ms);
        }
        const qint64 average = week_.isEmpty() ? 0 : total / week_.size();
        chartSummaryLabel_->setText(QStringLiteral("最近 7 天 · 平均 %1 · 最高 %2")
                                        .arg(format_duration(average),
                                             format_duration(peak)));
    }
    if (chartWeekButton_ != nullptr) chartWeekButton_->setChecked(!chart_day_mode_);
    if (chartDayButton_ != nullptr) chartDayButton_->setChecked(chart_day_mode_);
}

void ScreenTimePage::refreshRanking() {
    if (controller_ == nullptr || rankingHost_ == nullptr) return;
    if (week_ranking_) {
        const QDate today = QDate::currentDate();
        ranking_apps_ = controller_->screenTimeAppUsage(today.addDays(-6), today);
    } else {
        ranking_apps_ = today_.apps;
    }
    if (rankTodayButton_ != nullptr) rankTodayButton_->setChecked(!week_ranking_);
    if (rankWeekButton_ != nullptr) rankWeekButton_->setChecked(week_ranking_);
    rebuildRanking();
}

void ScreenTimePage::rebuildRanking() {
    auto* layout = rankingHost_ != nullptr
                       ? qobject_cast<QVBoxLayout*>(rankingHost_->layout())
                       : nullptr;
    if (layout == nullptr) return;
    clear_layout(layout);

    if (ranking_apps_.isEmpty()) {
        auto* empty = new QLabel(week_ranking_ ? QStringLiteral("最近 7 天还没有使用记录")
                                               : QStringLiteral("今天还没有使用记录"),
                                 rankingHost_);
        empty->setObjectName(QStringLiteral("screenTimeEmpty"));
        layout->addWidget(empty);
        return;
    }

    qint64 total = 0;
    for (const auto& app : ranking_apps_) total += app.active_ms;
    const qint64 denominator = std::max<qint64>(1, total);

    for (int index = 0; index < ranking_apps_.size() && index < 20; ++index) {
        const auto& app = ranking_apps_[index];
        auto* row = new QWidget(rankingHost_);
        auto* row_layout = new QVBoxLayout(row);
        row_layout->setContentsMargins(0, 7, 0, 7);
        row_layout->setSpacing(5);

        auto* top = new QHBoxLayout();
        top->setSpacing(10);
        auto* icon = new QLabel(row);
        icon->setFixedSize(30, 30);
        icon->setPixmap(iconFor(app.app_key, app.exe_path, app.display_name)
                            .pixmap(30, 30));
        icon->setAccessibleName(app.display_name);
        top->addWidget(icon);

        auto* text = new QVBoxLayout();
        text->setSpacing(1);
        auto* name = new QLabel(app.display_name.isEmpty() ? app.app_key
                                                           : app.display_name,
                                row);
        name->setObjectName(QStringLiteral("rankName"));
        name->setAccessibleName(name->text());
        text->addWidget(name);
        auto* meta = new QLabel(QStringLiteral("使用 %1 次").arg(app.launches), row);
        meta->setObjectName(QStringLiteral("rankMeta"));
        text->addWidget(meta);
        top->addLayout(text, 1);

        auto* duration = new QLabel(format_compact(app.active_ms), row);
        duration->setObjectName(QStringLiteral("rankDuration"));
        top->addWidget(duration, 0, Qt::AlignVCenter);
        auto* percent = new QLabel(percent_text(app.active_ms, denominator), row);
        percent->setObjectName(QStringLiteral("rankPercent"));
        top->addWidget(percent, 0, Qt::AlignVCenter);

        auto* detail = new QPushButton(QStringLiteral("详情"), row);
        detail->setObjectName(QStringLiteral("screenTimeAppDetailButton"));
        detail->setAccessibleName(QStringLiteral("查看 %1 详情").arg(name->text()));
        detail->setCursor(Qt::PointingHandCursor);
        connect(detail, &QPushButton::clicked, this,
                [this, key = app.app_key]() { openAppDetail(key); });
        top->addWidget(detail);
        row_layout->addLayout(top);

        auto* bottom = new QHBoxLayout();
        bottom->setSpacing(10);
        auto* bar = new QProgressBar(row);
        bar->setRange(0, 1000);
        bar->setValue(static_cast<int>(std::min<qint64>(
            1000, app.active_ms * 1000 / denominator)));
        bar->setTextVisible(false);
        bar->setFixedHeight(6);
        bar->setAccessibleName(QStringLiteral("%1 使用占比").arg(name->text()));
        bottom->addWidget(bar, 1);

        if (app.limit_enabled && app.limit_minutes > 0) {
            const qint64 limit_ms = static_cast<qint64>(app.limit_minutes) * 60 * 1000;
            const int used_percent = static_cast<int>(
                std::clamp(static_cast<double>(app.active_ms) * 100.0 / limit_ms, 0.0,
                           999.0));
            set_progress_color(bar, limit_color(used_percent));
            QString tag_text;
            const char* tone = "tagAccent";
            if (used_percent >= 100) {
                tag_text = QStringLiteral("已到限额");
                tone = "tagDanger";
            } else if (used_percent >= 80) {
                tag_text = QStringLiteral("接近限额 %1%").arg(used_percent);
                tone = "tagWarn";
            } else {
                tag_text = QStringLiteral("限额 %1 分钟").arg(app.limit_minutes);
            }
            bottom->addWidget(make_tag(tag_text, tone));
        }
        row_layout->addLayout(bottom);
        layout->addWidget(row);
        if (index + 1 < ranking_apps_.size() && index + 1 < 20) {
            layout->addWidget(make_divider(rankingHost_));
        }
    }
}

void ScreenTimePage::refreshInputStats() {
    if (inputKeyLabel_ == nullptr || controller_ == nullptr) return;
    const bool enabled = controller_->screenTimeInputStatsEnabled();
    auto number = [](qint64 value) { return QLocale().toString(value); };
    if (!enabled) {
        inputKeyLabel_->setText(QStringLiteral("—"));
        inputClickLabel_->setText(QStringLiteral("—"));
        inputWheelLabel_->setText(QStringLiteral("—"));
        inputMoveLabel_->setText(QStringLiteral("—"));
        inputWeekLabel_->setText(QStringLiteral("输入统计已关闭"));
        inputStatusLabel_->setText(
            QStringLiteral("在设置中开启「统计键盘/鼠标输入」后开始累计。"));
        return;
    }
    const auto& input = today_.input;
    inputKeyLabel_->setText(number(input.key_presses));
    inputClickLabel_->setText(number(input.mouse_clicks));
    inputWheelLabel_->setText(number(input.wheel_notches));
    inputMoveLabel_->setText(
        QStringLiteral("%1 px").arg(number(input.mouse_move_px)));

    st::domain::ScreenTimeInputStats week;
    for (const auto& day : controller_->screenTimeInputDays(7)) week.add(day.stats);
    inputWeekLabel_->setText(
        QStringLiteral("最近 7 天：按键 %1 · 点击 %2 · 滚轮 %3 · 移动 %4 px")
            .arg(number(week.key_presses))
            .arg(number(week.mouse_clicks))
            .arg(number(week.wheel_notches))
            .arg(number(week.mouse_move_px)));
    inputStatusLabel_->setText(
        QStringLiteral("只统计物理输入次数与鼠标移动像素；热点图额外保存逐键聚合次数和"
                       "128×72 屏幕网格计数，不记录按键内容、输入顺序、原始坐标或窗口"
                       "标题；手机注入的输入不计入。"));
}

void ScreenTimePage::refreshHeatmaps() {
    if (keyboardHeat_ == nullptr || pointerHeat_ == nullptr || controller_ == nullptr) {
        return;
    }
    auto number = [](qint64 value) { return QLocale().toString(value); };
    const QString range = heat_days_ == 1   ? QStringLiteral("今日")
                          : heat_days_ == 7 ? QStringLiteral("最近 7 天")
                                            : QStringLiteral("最近 30 天");
    const bool stats_enabled = controller_->screenTimeInputStatsEnabled();
    const bool detailed = controller_->screenTimeInputHeatmapEnabled();
    if (!stats_enabled || !detailed) {
        keyboardHeat_->set_data({}, dark_);
        pointerHeat_->set_data({}, {}, controller_->screenTimePointerAspect(), dark_);
        const QString reason = !stats_enabled ? QStringLiteral("输入统计已关闭")
                                              : QStringLiteral("热点图明细已关闭");
        keyboardHeatStats_->setText(
            QStringLiteral("%1 · 在设置中开启「统计键盘/鼠标输入」与"
                           "「记录热点图明细」后开始累计。")
                .arg(reason));
        pointerHeatStats_->setText(QStringLiteral("%1 · 暂无热点数据").arg(reason));
        return;
    }

    const st::domain::ScreenTimeInputHeat heat =
        controller_->screenTimeInputHeat(heat_days_);
    keyboardHeat_->set_data(heat.keys, dark_);
    pointerHeat_->set_data(heat.move_cells, heat.click_cells,
                           controller_->screenTimePointerAspect(), dark_);
    pointerHeat_->set_layer(pointer_layer_);

    QSet<int> keys;
    for (auto it = heat.keys.cbegin(); it != heat.keys.cend(); ++it) {
        if (it.value() > 0) keys.insert(it.key());
    }
    keyboardHeatStats_->setText(
        QStringLiteral("%1 · 共 %2 次按键 · %3 个键位有输入")
            .arg(range, number(heat.key_total()))
            .arg(static_cast<int>(keys.size())));
    pointerHeatStats_->setText(
        QStringLiteral("%1 · 光标采样 %2 次 · 点击 %3 次")
            .arg(range, number(heat.move_total()), number(heat.click_total())));
}

void ScreenTimePage::refreshLimits() {
    auto* layout = limitsHost_ != nullptr
                       ? qobject_cast<QVBoxLayout*>(limitsHost_->layout())
                       : nullptr;
    if (layout == nullptr) return;
    clear_layout(layout);

    if (limits_.isEmpty()) {
        auto* empty = new QLabel(QStringLiteral("还没有应用限额。"), limitsHost_);
        empty->setObjectName(QStringLiteral("screenTimeEmpty"));
        layout->addWidget(empty);
        return;
    }

    QHash<QString, qint64> used_by_key;
    for (const auto& app : today_.apps) used_by_key.insert(app.app_key, app.active_ms);

    for (int i = 0; i < limits_.size(); ++i) {
        const auto& limit = limits_[i];
        const qint64 used = used_by_key.value(limit.app_key, 0);
        const qint64 limit_ms = static_cast<qint64>(limit.daily_minutes) * 60 * 1000;
        auto* row = new QWidget(limitsHost_);
        auto* row_layout = new QHBoxLayout(row);
        row_layout->setContentsMargins(0, 6, 0, 6);
        row_layout->setSpacing(8);

        auto* icon = new QLabel(row);
        icon->setFixedSize(26, 26);
        icon->setPixmap(iconFor(limit.app_key, QString(), limit.display_name)
                            .pixmap(26, 26));
        row_layout->addWidget(icon);

        auto* text = new QVBoxLayout();
        text->setSpacing(1);
        auto* name = new QLabel(limit.display_name.isEmpty() ? limit.app_key
                                                             : limit.display_name,
                                row);
        name->setObjectName(QStringLiteral("limitName"));
        text->addWidget(name);
        auto* meta = new QLabel(
            limit.enabled
                ? QStringLiteral("已用 %1 / 限额 %2")
                      .arg(format_compact(used), format_compact(limit_ms))
                : QStringLiteral("已停用 · 今日 %1").arg(format_compact(used)),
            row);
        meta->setObjectName(QStringLiteral("limitMeta"));
        text->addWidget(meta);
        row_layout->addLayout(text, 1);

        if (limit.enabled) {
            auto* bar = new QProgressBar(row);
            bar->setRange(0, 1000);
            bar->setValue(static_cast<int>(std::min<qint64>(
                1000, limit_ms > 0 ? used * 1000 / limit_ms : 0)));
            bar->setTextVisible(false);
            bar->setFixedSize(84, 6);
            const int percent = limit_ms > 0
                                    ? static_cast<int>(std::min<qint64>(999, used * 100 / limit_ms))
                                    : 0;
            set_progress_color(bar, limit_color(percent));
            const char* tone = percent >= 100 ? "tagDanger"
                                : percent >= 80 ? "tagWarn"
                                                : "tagAccent";
            row_layout->addWidget(make_tag(
                percent >= 100 ? QStringLiteral("已到限额")
                               : QStringLiteral("%1%").arg(percent),
                tone));
            row_layout->addWidget(bar);
        } else {
            row_layout->addWidget(make_tag(QStringLiteral("已停用"), "tagMuted"));
        }

        auto* edit = new QPushButton(QStringLiteral("编辑"), row);
        edit->setObjectName(QStringLiteral("linkTint"));
        edit->setAccessibleName(QStringLiteral("编辑 %1 限额").arg(name->text()));
        edit->setCursor(Qt::PointingHandCursor);
        connect(edit, &QPushButton::clicked, this,
                [this, key = limit.app_key]() { openAppDetail(key); });
        row_layout->addWidget(edit);
        layout->addWidget(row);
        if (i + 1 < limits_.size()) layout->addWidget(make_divider(limitsHost_));
    }
}

void ScreenTimePage::refreshBreakReminders() {
    auto* layout = breakHost_ != nullptr
                       ? qobject_cast<QVBoxLayout*>(breakHost_->layout())
                       : nullptr;
    if (layout == nullptr) return;
    clear_layout(layout);

    if (break_reminders_.isEmpty()) {
        auto* empty = new QLabel(
            QStringLiteral("尚未配置，功能默认关闭。点击「添加提醒」为应用设置连续使用阈值。"),
            breakHost_);
        empty->setObjectName(QStringLiteral("screenTimeEmpty"));
        empty->setWordWrap(true);
        layout->addWidget(empty);
        return;
    }

    for (int i = 0; i < break_reminders_.size(); ++i) {
        const auto& reminder = break_reminders_[i];
        auto* row = new QWidget(breakHost_);
        auto* row_layout = new QHBoxLayout(row);
        row_layout->setContentsMargins(0, 6, 0, 6);
        row_layout->setSpacing(8);

        auto* icon = new QLabel(row);
        icon->setFixedSize(26, 26);
        icon->setPixmap(iconFor(reminder.app_key, QString(), reminder.display_name)
                            .pixmap(26, 26));
        row_layout->addWidget(icon);

        auto* text = new QVBoxLayout();
        text->setSpacing(1);
        auto* name = new QLabel(
            reminder.display_name.isEmpty() ? reminder.app_key : reminder.display_name,
            row);
        name->setObjectName(QStringLiteral("limitName"));
        text->addWidget(name);
        auto* meta = new QLabel(
            QStringLiteral("连续使用 %1 分钟 · 达到阈值时提醒一次")
                .arg(reminder.minutes),
            row);
        meta->setObjectName(QStringLiteral("limitMeta"));
        text->addWidget(meta);
        row_layout->addLayout(text, 1);

        row_layout->addWidget(make_tag(QStringLiteral("已启用"), "tagAccent"));
        auto* edit = new QPushButton(QStringLiteral("编辑"), row);
        edit->setObjectName(QStringLiteral("linkTint"));
        edit->setAccessibleName(
            QStringLiteral("编辑 %1 连续提醒").arg(name->text()));
        edit->setCursor(Qt::PointingHandCursor);
        connect(edit, &QPushButton::clicked, this,
                [this, key = reminder.app_key]() {
                    openBreakReminderDialog(key);
                });
        row_layout->addWidget(edit);
        layout->addWidget(row);
        if (i + 1 < break_reminders_.size()) {
            layout->addWidget(make_divider(breakHost_));
        }
    }
}

void ScreenTimePage::refreshQuietHours() {
    if (controller_ == nullptr || quietCheck_ == nullptr) return;
    updating_ = true;
    quietCheck_->setChecked(controller_->screenTimeQuietEnabled());
    quietStart_->setText(controller_->screenTimeQuietStart());
    quietEnd_->setText(controller_->screenTimeQuietEnd());
    quietStatus_->setText(controller_->screenTimeQuietEnabled()
                              ? QStringLiteral("已启用 · 只提醒，不锁定电脑")
                              : QStringLiteral("未启用 · 到点不会提醒"));
    updating_ = false;
}

void ScreenTimePage::updateStatusTag() {
    if (statusTag_ == nullptr) return;
    const st::domain::ScreenTimeState state = today_.state;
    apply_tag(statusTag_, stateText(state), stateTone(state));
}

QString ScreenTimePage::stateText(st::domain::ScreenTimeState state) const {
    switch (state) {
        case st::domain::ScreenTimeState::Tracking: return QStringLiteral("正在统计");
        case st::domain::ScreenTimeState::Idle: return QStringLiteral("空闲中");
        case st::domain::ScreenTimeState::Locked: return QStringLiteral("锁屏暂停");
        case st::domain::ScreenTimeState::DisplayOff: return QStringLiteral("灭屏暂停");
        case st::domain::ScreenTimeState::SessionInactive:
            return QStringLiteral("会话断开");
        case st::domain::ScreenTimeState::Disabled: return QStringLiteral("统计已关闭");
    }
    return QString();
}

QString ScreenTimePage::stateTone(st::domain::ScreenTimeState state) const {
    switch (state) {
        case st::domain::ScreenTimeState::Tracking: return QStringLiteral("tagOk");
        case st::domain::ScreenTimeState::Idle: return QStringLiteral("tagWarn");
        case st::domain::ScreenTimeState::Locked:
        case st::domain::ScreenTimeState::DisplayOff:
        case st::domain::ScreenTimeState::SessionInactive:
            return QStringLiteral("tagWarn");
        case st::domain::ScreenTimeState::Disabled: return QStringLiteral("tagMuted");
    }
    return QStringLiteral("tagMuted");
}

QIcon ScreenTimePage::iconFor(const QString& app_key, const QString& exe_path,
                              const QString& display_name) const {
    const auto cached = iconCache_.constFind(app_key);
    if (cached != iconCache_.cend()) return cached.value();
    QIcon icon;
    if (!exe_path.isEmpty()) icon = iconProvider_.icon(QFileInfo(exe_path));
    if (icon.isNull()) {
        QPixmap pixmap(32, 32);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(color_for_key(app_key));
        painter.drawRoundedRect(0, 0, 32, 32, 9, 9);
        QFont font;
        font.setBold(true);
        font.setPixelSize(15);
        painter.setFont(font);
        painter.setPen(Qt::white);
        const QString letter =
            display_name.isEmpty() ? QStringLiteral("?") : display_name.left(1).toUpper();
        painter.drawText(QRect(0, 0, 32, 32), Qt::AlignCenter, letter);
        painter.end();
        icon = QIcon(pixmap);
    }
    iconCache_.insert(app_key, icon);
    return icon;
}

QString ScreenTimePage::formatDuration(qint64 ms) const { return format_duration(ms); }

QString ScreenTimePage::formatCompact(qint64 ms) const { return format_compact(ms); }

void ScreenTimePage::openSettings() {
    if (controller_ == nullptr) return;
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("screenTimeSettingsDialog"));
    dialog.setWindowTitle(QStringLiteral("屏幕时间设置"));
    dialog.setMinimumWidth(480);
    apply_dialog_theme(&dialog, this);
    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(22, 20, 22, 18);
    layout->setSpacing(14);

    auto* title = new QLabel(QStringLiteral("统计设置"), &dialog);
    title->setObjectName(QStringLiteral("sectionTitle"));
    layout->addWidget(title);

    auto* enabled = new QCheckBox(QStringLiteral("启用屏幕时间统计"), &dialog);
    enabled->setObjectName(QStringLiteral("screenTimeEnabled"));
    enabled->setChecked(controller_->screenTimeEnabled());
    enabled->setAccessibleName(QStringLiteral("启用屏幕时间统计"));
    connect(enabled, &QCheckBox::toggled, this, [this](bool checked) {
        if (controller_ != nullptr) controller_->setScreenTimeEnabled(checked);
        refresh();
    });
    layout->addWidget(enabled);

    auto* input_stats = new QCheckBox(
        QStringLiteral("统计键盘/鼠标输入（仅次数与移动像素）"), &dialog);
    input_stats->setObjectName(QStringLiteral("screenTimeInputStats"));
    input_stats->setAccessibleName(QStringLiteral("统计键盘鼠标输入"));
    input_stats->setChecked(controller_->screenTimeInputStatsEnabled());
    connect(input_stats, &QCheckBox::toggled, this, [this](bool checked) {
        if (controller_ != nullptr) controller_->setScreenTimeInputStatsEnabled(checked);
        refresh();
    });
    layout->addWidget(input_stats);

    auto* heatmap = new QCheckBox(
        QStringLiteral("记录热点图明细（逐键次数 + 128×72 屏幕网格）"), &dialog);
    heatmap->setObjectName(QStringLiteral("screenTimeInputHeatmap"));
    heatmap->setAccessibleName(QStringLiteral("记录热点图明细"));
    heatmap->setChecked(controller_->screenTimeInputHeatmapEnabled());
    connect(heatmap, &QCheckBox::toggled, this, [this](bool checked) {
        if (controller_ != nullptr) controller_->setScreenTimeInputHeatmapEnabled(checked);
        refresh();
    });
    layout->addWidget(heatmap);

    auto* form = new QFormLayout();
    form->setSpacing(10);

    auto* idle = new QComboBox(&dialog);
    idle->setObjectName(QStringLiteral("screenTimeIdle"));
    idle->addItem(QStringLiteral("1 分钟"), 60);
    idle->addItem(QStringLiteral("5 分钟"), 300);
    idle->addItem(QStringLiteral("10 分钟"), 600);
    idle->addItem(QStringLiteral("30 分钟"), 1800);
    idle->addItem(QStringLiteral("关闭空闲判定（仅亮屏）"), 0);
    int idle_index = idle->findData(controller_->screenTimeIdleSeconds());
    idle->setCurrentIndex(idle_index >= 0 ? idle_index : 1);
    idle->setAccessibleName(QStringLiteral("空闲判定"));
    connect(idle, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this, idle](int index) {
                if (controller_ != nullptr) {
                    controller_->setScreenTimeIdleSeconds(idle->itemData(index).toInt());
                }
            });
    form->addRow(QStringLiteral("空闲判定"), idle);

    auto* goal = new QSpinBox(&dialog);
    goal->setObjectName(QStringLiteral("screenTimeGoalMinutes"));
    goal->setRange(0, 1440);
    goal->setSpecialValueText(QStringLiteral("不设目标"));
    goal->setSuffix(QStringLiteral(" 分钟"));
    goal->setValue(controller_->screenTimeDailyGoalMinutes());
    goal->setAccessibleName(QStringLiteral("每日目标"));
    connect(goal, qOverload<int>(&QSpinBox::valueChanged), this, [this](int value) {
        if (controller_ != nullptr) controller_->setScreenTimeDailyGoalMinutes(value);
    });
    form->addRow(QStringLiteral("每日目标"), goal);

    auto* retention = new QComboBox(&dialog);
    retention->setObjectName(QStringLiteral("screenTimeRetention"));
    retention->addItem(QStringLiteral("30 天"), 30);
    retention->addItem(QStringLiteral("90 天"), 90);
    retention->addItem(QStringLiteral("180 天"), 180);
    retention->addItem(QStringLiteral("365 天"), 365);
    const int retention_index = retention->findData(controller_->screenTimeRetentionDays());
    retention->setCurrentIndex(retention_index >= 0 ? retention_index : 1);
    retention->setAccessibleName(QStringLiteral("明细保留"));
    connect(retention, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this, retention](int index) {
                if (controller_ != nullptr) {
                    controller_->setScreenTimeRetentionDays(
                        retention->itemData(index).toInt());
                }
            });
    form->addRow(QStringLiteral("明细保留"), retention);
    layout->addLayout(form);

    auto* privacy = new QLabel(
        QStringLiteral("只记录应用路径、使用时长和次数；输入统计只记按键/点击/滚轮次数与"
                       "鼠标移动像素；开启热点图后额外保存每个按键的聚合次数和"
                       "128×72 屏幕网格的光标/点击计数，不记录按键内容、输入顺序、"
                       "原始坐标、窗口标题或截图。数据保存在本机配置目录，不上传。"),
        &dialog);
    privacy->setObjectName(QStringLiteral("privacyNote"));
    privacy->setWordWrap(true);
    layout->addWidget(privacy);

    auto* buttons = new QHBoxLayout();
    buttons->setSpacing(8);
    auto* clear = new QPushButton(QStringLiteral("清除使用记录"), &dialog);
    clear->setObjectName(QStringLiteral("dangerGhost"));
    clear->setCursor(Qt::PointingHandCursor);
    connect(clear, &QPushButton::clicked, this, [this, &dialog]() {
        const auto answer = QMessageBox::question(
            &dialog, QStringLiteral("清除使用记录"),
            QStringLiteral("删除本机所有屏幕时间明细和总览？应用限额设置会保留。"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes || controller_ == nullptr) return;
        controller_->clearScreenTimeUsage();
        refresh();
    });
    buttons->addWidget(clear);
    auto* open_dir = new QPushButton(QStringLiteral("打开数据目录"), &dialog);
    open_dir->setObjectName(QStringLiteral("linkTint"));
    connect(open_dir, &QPushButton::clicked, this, [this]() {
        if (controller_ != nullptr) controller_->openConfigFolder();
    });
    buttons->addWidget(open_dir);
    buttons->addStretch(1);
    auto* close = new QPushButton(QStringLiteral("关闭"), &dialog);
    close->setObjectName(QStringLiteral("accent"));
    connect(close, &QPushButton::clicked, &dialog, &QDialog::accept);
    buttons->addWidget(close);
    layout->addLayout(buttons);

    dialog.exec();
    refresh();
}

void ScreenTimePage::openBreakReminderDialog(const QString& edit_key) {
    if (controller_ == nullptr) return;

    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("screenTimeBreakDialog"));
    dialog.setWindowTitle(QStringLiteral("连续使用提醒"));
    dialog.setMinimumSize(500, 540);
    apply_dialog_theme(&dialog, this);
    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(20, 18, 20, 16);
    layout->setSpacing(10);

    auto* title = new QLabel(QStringLiteral("选择应用与阈值"), &dialog);
    title->setObjectName(QStringLiteral("sectionTitle"));
    layout->addWidget(title);

    auto* list = new QListWidget(&dialog);
    list->setObjectName(QStringLiteral("screenTimeBreakList"));
    list->setAccessibleName(QStringLiteral("连续提醒应用列表"));
    list->setIconSize(QSize(28, 28));
    list->setMinimumHeight(220);

    QHash<QString, st::domain::ScreenTimeAppUsage> entries;
    const QDate today = QDate::currentDate();
    for (const auto& app : controller_->screenTimeAppUsage(today.addDays(-30), today)) {
        if (is_special_app(app.app_key)) continue;
        entries.insert(app.app_key, app);
    }
    for (const auto& app : controller_->screenTimeToday().apps) {
        if (is_special_app(app.app_key)) continue;
        entries.insert(app.app_key, app);
    }
    for (const auto& reminder : controller_->screenTimeBreakReminders()) {
        if (entries.contains(reminder.app_key)) continue;
        st::domain::ScreenTimeAppUsage app;
        app.app_key = reminder.app_key;
        app.display_name = reminder.display_name;
        entries.insert(app.app_key, app);
    }
    QVector<st::domain::ScreenTimeAppUsage> sorted = entries.values().toVector();
    std::sort(sorted.begin(), sorted.end(),
              [](const auto& a, const auto& b) {
                  if (a.active_ms != b.active_ms) return a.active_ms > b.active_ms;
                  return a.display_name < b.display_name;
              });
    const QString normalized_edit =
        st::domain::normalize_screen_time_app_key(edit_key);
    for (const auto& app : sorted) {
        auto* item = new QListWidgetItem(
            iconFor(app.app_key, app.exe_path, app.display_name),
            app.display_name.isEmpty() ? app.app_key : app.display_name, list);
        item->setData(Qt::UserRole, app.app_key);
        item->setData(Qt::UserRole + 1, app.display_name);
        item->setData(Qt::UserRole + 2, app.exe_path);
        item->setSizeHint(QSize(0, 40));
        if (!normalized_edit.isEmpty() && app.app_key == normalized_edit) {
            list->setCurrentItem(item);
            item->setSelected(true);
        }
    }
    if (list->currentItem() == nullptr && list->count() > 0) list->setCurrentRow(0);
    layout->addWidget(list, 1);

    QString picked_key;
    QString picked_name;
    auto* picked = new QLabel(&dialog);
    picked->setObjectName(QStringLiteral("rowSub"));
    picked->setWordWrap(true);
    auto* browse_row = new QHBoxLayout();
    auto* browse = new QPushButton(QStringLiteral("浏览 exe..."), &dialog);
    browse->setObjectName(QStringLiteral("screenTimeBreakBrowse"));
    browse->setAccessibleName(QStringLiteral("浏览连续提醒应用"));
    browse->setCursor(Qt::PointingHandCursor);
    browse_row->addWidget(browse);
    browse_row->addWidget(picked, 1);
    layout->addLayout(browse_row);

    auto* form = new QFormLayout();
    auto* minutes = new QSpinBox(&dialog);
    minutes->setObjectName(QStringLiteral("screenTimeBreakMinutes"));
    minutes->setAccessibleName(QStringLiteral("连续使用阈值分钟"));
    minutes->setRange(1, 480);
    minutes->setValue(45);
    minutes->setSuffix(QStringLiteral(" 分钟"));
    form->addRow(QStringLiteral("连续使用阈值"), minutes);
    layout->addLayout(form);

    auto* note = new QLabel(
        QStringLiteral("达到阈值时托盘提醒一次；切换应用、空闲/锁屏/灭屏后重新计时。"
                       "不配置任何应用时该功能默认关闭。"),
        &dialog);
    note->setObjectName(QStringLiteral("hintText"));
    note->setWordWrap(true);
    layout->addWidget(note);

    const auto rule_minutes = [this](const QString& key) -> int {
        for (const auto& reminder : controller_->screenTimeBreakReminders()) {
            if (reminder.app_key == key) return reminder.minutes;
        }
        return 0;
    };
    const auto update_from_selection = [&]() {
        QString key = picked_key;
        if (key.isEmpty() && !list->selectedItems().isEmpty()) {
            picked_key.clear();
            picked->clear();
            key = list->selectedItems().first()->data(Qt::UserRole).toString();
        }
        if (key.isEmpty()) return;
        const int configured = rule_minutes(key);
        minutes->setValue(configured > 0 ? configured : 45);
    };
    connect(list, &QListWidget::itemSelectionChanged, this, update_from_selection);
    connect(browse, &QPushButton::clicked, this, [&, list]() {
        const QString path = QFileDialog::getOpenFileName(
            this, QStringLiteral("选择应用"), QString(),
            QStringLiteral("可执行文件 (*.exe)"));
        if (path.isEmpty()) return;
        list->clearSelection();
        picked_key = st::domain::normalize_screen_time_app_key(path);
        picked_name = QFileInfo(path).completeBaseName();
        picked->setText(QStringLiteral("已选择：%1").arg(picked_name));
        const int configured = rule_minutes(picked_key);
        minutes->setValue(configured > 0 ? configured : 45);
    });
    update_from_selection();

    auto* buttons = new QHBoxLayout();
    buttons->setSpacing(8);
    auto* remove = new QPushButton(QStringLiteral("删除提醒"), &dialog);
    remove->setObjectName(QStringLiteral("screenTimeBreakDelete"));
    remove->setAccessibleName(QStringLiteral("删除连续提醒"));
    remove->setCursor(Qt::PointingHandCursor);
    remove->setVisible(!controller_->screenTimeBreakReminders().isEmpty());
    buttons->addWidget(remove);
    auto* cancel = new QPushButton(QStringLiteral("取消"), &dialog);
    cancel->setObjectName(QStringLiteral("screenTimeBreakCancel"));
    cancel->setCursor(Qt::PointingHandCursor);
    connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
    buttons->addWidget(cancel);
    buttons->addStretch(1);
    auto* save = new QPushButton(QStringLiteral("保存"), &dialog);
    save->setObjectName(QStringLiteral("screenTimeBreakSave"));
    save->setAccessibleName(QStringLiteral("保存连续提醒"));
    save->setCursor(Qt::PointingHandCursor);
    buttons->addWidget(save);
    layout->addLayout(buttons);

    connect(remove, &QPushButton::clicked, this, [&, list]() {
        QString key = picked_key;
        if (key.isEmpty() && !list->selectedItems().isEmpty()) {
            key = list->selectedItems().first()->data(Qt::UserRole).toString();
        }
        if (key.isEmpty() || !controller_->removeScreenTimeBreakReminder(key)) {
            QMessageBox::information(&dialog, QStringLiteral("连续使用提醒"),
                                     QStringLiteral("所选应用尚未配置连续提醒。"));
            return;
        }
        dialog.accept();
    });
    connect(save, &QPushButton::clicked, this, [&, list]() {
        QString key = picked_key;
        QString name = picked_name;
        if (key.isEmpty() && !list->selectedItems().isEmpty()) {
            QListWidgetItem* item = list->selectedItems().first();
            key = item->data(Qt::UserRole).toString();
            name = item->data(Qt::UserRole + 1).toString();
        }
        if (key.isEmpty()) {
            QMessageBox::warning(&dialog, QStringLiteral("连续使用提醒"),
                                 QStringLiteral("请先选择一个应用。"));
            return;
        }
        QString error;
        if (!controller_->setScreenTimeBreakReminder(key, name, minutes->value(),
                                                     &error)) {
            QMessageBox::warning(&dialog, QStringLiteral("连续使用提醒"), error);
            return;
        }
        dialog.accept();
    });

    dialog.exec();
    refresh();
}

void ScreenTimePage::openAddLimit() {
    if (controller_ == nullptr) return;
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("screenTimeLimitDialog"));
    dialog.setWindowTitle(QStringLiteral("添加应用限额"));
    dialog.setMinimumSize(500, 520);
    apply_dialog_theme(&dialog, this);
    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(20, 18, 20, 16);
    layout->setSpacing(10);

    auto* title = new QLabel(QStringLiteral("选择应用"), &dialog);
    title->setObjectName(QStringLiteral("sectionTitle"));
    layout->addWidget(title);

    auto* list = new QListWidget(&dialog);
    list->setObjectName(QStringLiteral("screenTimeLimitList"));
    list->setIconSize(QSize(28, 28));
    list->setMinimumHeight(230);
    QHash<QString, st::domain::ScreenTimeAppUsage> entries;
    const QDate today = QDate::currentDate();
    for (const auto& app : controller_->screenTimeAppUsage(today.addDays(-30), today)) {
        if (is_special_app(app.app_key)) continue;
        entries.insert(app.app_key, app);
    }
    for (const auto& app : controller_->screenTimeToday().apps) {
        if (is_special_app(app.app_key)) continue;
        entries.insert(app.app_key, app);
    }
    QVector<st::domain::ScreenTimeAppUsage> sorted = entries.values().toVector();
    std::sort(sorted.begin(), sorted.end(),
              [](const auto& a, const auto& b) {
                  if (a.active_ms != b.active_ms) return a.active_ms > b.active_ms;
                  return a.display_name < b.display_name;
              });
    for (const auto& app : sorted) {
        auto* item = new QListWidgetItem(
            iconFor(app.app_key, app.exe_path, app.display_name),
            app.display_name.isEmpty() ? app.app_key : app.display_name, list);
        item->setData(Qt::UserRole, app.app_key);
        item->setData(Qt::UserRole + 1, app.display_name);
        item->setData(Qt::UserRole + 2, app.exe_path);
        item->setSizeHint(QSize(0, 40));
    }
    if (list->count() > 0) list->setCurrentRow(0);
    layout->addWidget(list, 1);

    QString picked_key;
    QString picked_name;
    auto* picked = new QLabel(&dialog);
    picked->setObjectName(QStringLiteral("rowSub"));
    picked->setWordWrap(true);

    auto* browse_row = new QHBoxLayout();
    auto* browse = new QPushButton(QStringLiteral("浏览 exe..."), &dialog);
    browse->setObjectName(QStringLiteral("screenTimeLimitBrowse"));
    connect(browse, &QPushButton::clicked, this, [&, list, picked]() {
        const QString path = QFileDialog::getOpenFileName(
            this, QStringLiteral("选择应用"), QString(),
            QStringLiteral("可执行文件 (*.exe)"));
        if (path.isEmpty()) return;
        list->clearSelection();
        picked_key = st::domain::normalize_screen_time_app_key(path);
        picked_name = QFileInfo(path).completeBaseName();
        picked->setText(QStringLiteral("已选择：%1").arg(picked_name));
    });
    browse_row->addWidget(browse);
    browse_row->addWidget(picked, 1);
    layout->addLayout(browse_row);

    auto* form = new QFormLayout();
    auto* minutes = new QSpinBox(&dialog);
    minutes->setObjectName(QStringLiteral("screenTimeLimitMinutes"));
    minutes->setRange(1, 1440);
    minutes->setValue(60);
    minutes->setSuffix(QStringLiteral(" 分钟/天"));
    minutes->setAccessibleName(QStringLiteral("每日限额分钟"));
    form->addRow(QStringLiteral("每日限额"), minutes);
    auto* enabled = new QCheckBox(QStringLiteral("启用"), &dialog);
    enabled->setObjectName(QStringLiteral("screenTimeLimitEnabled"));
    enabled->setChecked(true);
    form->addRow(QString(), enabled);
    layout->addLayout(form);

    auto update_from_selection = [&, minutes, enabled]() {
        const auto selected = list->selectedItems();
        if (selected.isEmpty()) return;
        QListWidgetItem* current = selected.first();
        picked_key.clear();
        picked->clear();
        const QString key = current->data(Qt::UserRole).toString();
        for (const auto& limit : controller_->screenTimeLimits()) {
            if (limit.app_key != key) continue;
            minutes->setValue(limit.daily_minutes);
            enabled->setChecked(limit.enabled);
            return;
        }
        minutes->setValue(60);
        enabled->setChecked(true);
    };
    connect(list, &QListWidget::itemSelectionChanged, this, update_from_selection);
    update_from_selection();

    auto save_limit = [&]() {
        QString key = picked_key;
        QString name = picked_name;
        QListWidgetItem* selected = list->currentItem();
        if (!list->selectedItems().isEmpty()) selected = list->selectedItems().first();
        if (key.isEmpty() && selected != nullptr) {
            key = selected->data(Qt::UserRole).toString();
            name = selected->data(Qt::UserRole + 1).toString();
        }
        if (key.isEmpty()) {
            QMessageBox::warning(&dialog, QStringLiteral("添加限额"),
                                 QStringLiteral("请先选择一个应用。"));
            return;
        }
        QString error;
        if (!controller_->setScreenTimeLimit(key, name, minutes->value(),
                                             enabled->isChecked(), &error)) {
            QMessageBox::warning(&dialog, QStringLiteral("添加限额"), error);
            return;
        }
        dialog.accept();
    };

    auto* buttons = new QHBoxLayout();
    buttons->setSpacing(8);
    buttons->addStretch(1);
    auto* cancel = new QPushButton(QStringLiteral("取消"), &dialog);
    cancel->setObjectName(QStringLiteral("screenTimeLimitCancel"));
    cancel->setCursor(Qt::PointingHandCursor);
    connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
    buttons->addWidget(cancel);
    auto* save = new QPushButton(QStringLiteral("保存"), &dialog);
    save->setObjectName(QStringLiteral("accent"));
    save->setAccessibleName(QStringLiteral("保存限额"));
    save->setCursor(Qt::PointingHandCursor);
    connect(save, &QPushButton::clicked, &dialog, save_limit);
    buttons->addWidget(save);
    layout->addLayout(buttons);

    dialog.exec();
    refresh();
}

void ScreenTimePage::openAppDetail(const QString& app_key) {
    if (controller_ == nullptr) return;
    const auto today = controller_->screenTimeToday();
    st::domain::ScreenTimeAppUsage usage;
    usage.app_key = app_key;
    usage.display_name = app_key;
    for (const auto& app : today.apps) {
        if (app.app_key == app_key) {
            usage = app;
            break;
        }
    }
    const QDate date = QDate::currentDate();
    qint64 week_ms = usage.active_ms;
    for (const auto& app : controller_->screenTimeAppUsage(date.addDays(-6), date)) {
        if (app.app_key == app_key) {
            week_ms = app.active_ms;
            break;
        }
    }

    st::domain::ScreenTimeLimit limit;
    bool has_limit = false;
    for (const auto& configured : controller_->screenTimeLimits()) {
        if (configured.app_key == app_key) {
            limit = configured;
            has_limit = true;
            break;
        }
    }

    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("screenTimeAppDialog"));
    dialog.setWindowTitle(QStringLiteral("应用详情"));
    dialog.setMinimumWidth(520);
    apply_dialog_theme(&dialog, this);
    auto* layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(20, 18, 20, 16);
    layout->setSpacing(12);

    auto* header = new QHBoxLayout();
    header->setSpacing(12);
    auto* icon = new QLabel(&dialog);
    icon->setFixedSize(46, 46);
    icon->setPixmap(iconFor(app_key, usage.exe_path, usage.display_name).pixmap(46, 46));
    header->addWidget(icon);
    auto* names = new QVBoxLayout();
    names->setSpacing(2);
    auto* name = new QLabel(usage.display_name.isEmpty() ? app_key : usage.display_name,
                            &dialog);
    name->setObjectName(QStringLiteral("sectionTitle"));
    names->addWidget(name);
    auto* path = new QLabel(usage.exe_path.isEmpty() ? app_key : usage.exe_path, &dialog);
    path->setObjectName(QStringLiteral("rowSub"));
    path->setWordWrap(true);
    names->addWidget(path);
    header->addLayout(names, 1);
    layout->addLayout(header);

    auto* stats = new QLabel(QStringLiteral("今日 %1 · 本周 %2 · 使用 %3 次")
                                 .arg(format_duration(usage.active_ms),
                                      format_duration(week_ms))
                                 .arg(usage.launches),
                             &dialog);
    stats->setObjectName(QStringLiteral("rowSub"));
    layout->addWidget(stats);
    layout->addWidget(make_divider(&dialog));

    const bool special = is_special_app(app_key);
    auto* limit_enabled = new QCheckBox(QStringLiteral("启用每日限额"), &dialog);
    limit_enabled->setObjectName(QStringLiteral("screenTimeAppLimitEnabled"));
    limit_enabled->setChecked(has_limit ? limit.enabled : false);
    limit_enabled->setEnabled(!special);
    auto* minutes = new QSpinBox(&dialog);
    minutes->setObjectName(QStringLiteral("screenTimeAppLimitMinutes"));
    minutes->setRange(1, 1440);
    minutes->setValue(has_limit ? limit.daily_minutes : 60);
    minutes->setSuffix(QStringLiteral(" 分钟/天"));
    minutes->setEnabled(!special && limit_enabled->isChecked());
    connect(limit_enabled, &QCheckBox::toggled, minutes, &QWidget::setEnabled);
    auto* form = new QFormLayout();
    form->addRow(QString(), limit_enabled);
    form->addRow(QStringLiteral("每日额度"), minutes);
    layout->addLayout(form);

    auto* note = new QLabel(
        special ? QStringLiteral("桌面/系统/受保护应用不支持限额。")
                : QStringLiteral("80% 和 100% 各提醒一次；不会自动最小化或关闭应用。"),
        &dialog);
    note->setObjectName(QStringLiteral("rowSub"));
    note->setWordWrap(true);
    layout->addWidget(note);

    auto* buttons = new QHBoxLayout();
    buttons->setSpacing(8);
    auto* save = new QPushButton(QStringLiteral("保存"), &dialog);
    save->setObjectName(QStringLiteral("accent"));
    save->setEnabled(!special);
    connect(save, &QPushButton::clicked, this, [&]() {
        QString error;
        if (!controller_->setScreenTimeLimit(app_key, usage.display_name,
                                             minutes->value(),
                                             limit_enabled->isChecked(), &error)) {
            QMessageBox::warning(&dialog, QStringLiteral("保存限额"), error);
            return;
        }
        dialog.accept();
    });
    buttons->addWidget(save);
    if (has_limit) {
        auto* remove = new QPushButton(QStringLiteral("删除限额"), &dialog);
        remove->setObjectName(QStringLiteral("dangerGhost"));
        connect(remove, &QPushButton::clicked, this, [&]() {
            controller_->removeScreenTimeLimit(app_key);
            dialog.accept();
        });
        buttons->addWidget(remove);
    }
    auto* open_location = new QPushButton(QStringLiteral("打开文件位置"), &dialog);
    open_location->setObjectName(QStringLiteral("linkTint"));
    open_location->setEnabled(!usage.exe_path.isEmpty());
    connect(open_location, &QPushButton::clicked, this, [&]() {
        const QFileInfo info(usage.exe_path);
        if (info.exists()) {
            QDesktopServices::openUrl(QUrl::fromLocalFile(info.absolutePath()));
        }
    });
    buttons->addWidget(open_location);
    buttons->addStretch(1);
    auto* close = new QPushButton(QStringLiteral("关闭"), &dialog);
    close->setObjectName(QStringLiteral("ghost"));
    connect(close, &QPushButton::clicked, &dialog, &QDialog::accept);
    buttons->addWidget(close);
    layout->addLayout(buttons);

    dialog.exec();
    refresh();
}

void ScreenTimePage::setDarkTheme(bool dark) {
    dark_ = dark;
    if (ring_ != nullptr) ring_->set_dark(dark);
    if (stacked_ != nullptr) stacked_->set_dark(dark);
    if (chart_ != nullptr) chart_->set_dark(dark);
    if (keyboardHeat_ != nullptr) keyboardHeat_->set_theme(dark);
    if (pointerHeat_ != nullptr) pointerHeat_->set_theme(dark);
    refresh();
}

void ScreenTimePage::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    refresh();
    if (refreshTimer_ != nullptr) refreshTimer_->start();
}

void ScreenTimePage::hideEvent(QHideEvent* event) {
    QWidget::hideEvent(event);
    if (refreshTimer_ != nullptr) refreshTimer_->stop();
}

}  // namespace st::ui
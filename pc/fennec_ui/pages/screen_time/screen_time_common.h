// Screen-time page shared formatting/layout helpers (internal).
#pragma once

#include <QButtonGroup>
#include <QColor>
#include <QDate>
#include <QDialog>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayout>
#include <QProgressBar>
#include <QPushButton>
#include <QString>
#include <QStringList>
#include <QStyle>
#include <QVector>
#include <QWidget>

#include <algorithm>
#include <functional>

namespace fennec::ui {

inline constexpr int kRefreshMs = 5000;

inline QString format_duration(qint64 ms) {
    const qint64 seconds = std::max<qint64>(0, ms) / 1000;
    if (seconds == 0) return QStringLiteral("0 分钟");
    const qint64 hours = seconds / 3600;
    const qint64 minutes = (seconds % 3600) / 60;
    if (hours > 0 && minutes == 0) return QStringLiteral("%1 小时").arg(hours);
    if (hours > 0) return QStringLiteral("%1 小时 %2 分").arg(hours).arg(minutes);
    if (minutes > 0) return QStringLiteral("%1 分钟").arg(minutes);
    return QStringLiteral("%1 秒").arg(seconds);
}

inline QString format_compact(qint64 ms) {
    const qint64 seconds = std::max<qint64>(0, ms) / 1000;
    if (seconds == 0) return QStringLiteral("0m");
    const qint64 hours = seconds / 3600;
    const qint64 minutes = (seconds % 3600) / 60;
    if (hours > 0) return QStringLiteral("%1h%2m").arg(hours).arg(minutes);
    if (minutes > 0) return QStringLiteral("%1m").arg(minutes);
    return QStringLiteral("%1s").arg(seconds);
}

inline QString format_axis(qint64 ms) {
    if (ms <= 0) return QStringLiteral("0");
    const qint64 hours = ms / 3600000;
    const qint64 minutes = (ms % 3600000) / 60000;
    if (hours > 0 && minutes == 0) return QStringLiteral("%1h").arg(hours);
    if (hours > 0) return QStringLiteral("%1h%2m").arg(hours).arg(minutes);
    if (minutes > 0) return QStringLiteral("%1m").arg(minutes);
    return QStringLiteral("%1s").arg(ms / 1000);
}

inline void set_progress_color(QProgressBar* bar, const char* color) {
    if (bar == nullptr) return;
    bar->setStyleSheet(QStringLiteral(
                           "QProgressBar::chunk { background: %1; border-radius: 3px; }")
                           .arg(QString::fromLatin1(color)));
}

inline void apply_dialog_theme(QDialog* dialog, QWidget* context) {
    if (dialog == nullptr || context == nullptr) return;
    QWidget* top = context->window();
    if (top != nullptr && !top->styleSheet().isEmpty()) {
        dialog->setStyleSheet(top->styleSheet());
    }
}

inline const char* limit_color(int percent) {
    if (percent >= 100) return "#FF3B30";
    if (percent >= 80) return "#FF9F0A";
    return "#3482FF";
}

inline QString weekday_label(const QString& day) {
    static const QStringList names = {QStringLiteral("周一"), QStringLiteral("周二"),
                                      QStringLiteral("周三"), QStringLiteral("周四"),
                                      QStringLiteral("周五"), QStringLiteral("周六"),
                                      QStringLiteral("周日")};
    const QDate date = QDate::fromString(day, Qt::ISODate);
    if (!date.isValid()) return QStringLiteral("—");
    return names.value(date.dayOfWeek() - 1);
}

inline QFrame* make_card(QWidget* parent) {
    auto* card = new QFrame(parent);
    card->setObjectName(QStringLiteral("card"));
    auto* shadow = new QGraphicsDropShadowEffect(card);
    shadow->setBlurRadius(22);
    shadow->setOffset(0, 7);
    shadow->setColor(QColor(17, 19, 24, 28));
    card->setGraphicsEffect(shadow);
    return card;
}

inline QFrame* make_divider(QWidget* parent) {
    auto* line = new QFrame(parent);
    line->setObjectName(QStringLiteral("rowDivider"));
    line->setFixedHeight(1);
    return line;
}

inline QLabel* make_tag(const QString& text, const char* tone) {
    auto* label = new QLabel(text);
    label->setObjectName(QString::fromLatin1(tone));
    label->setAccessibleName(text);
    return label;
}

inline void apply_tag(QLabel* label, const QString& text, const QString& tone) {
    if (label == nullptr) return;
    label->setText(text);
    label->setAccessibleName(text);
    if (label->objectName() != tone) {
        label->setObjectName(tone);
        label->style()->unpolish(label);
        label->style()->polish(label);
    }
}

inline QWidget* make_segmented(QWidget* parent, const QStringList& labels, int current,
                        const std::function<void(int)>& on_changed,
                        QVector<QPushButton*>* buttons_out) {
    auto* outer = new QWidget(parent);
    outer->setProperty("segmented", true);
    outer->setAttribute(Qt::WA_StyledBackground, true);
    // Height/2 must stay >= the 17px QSS radius, otherwise Qt paints a square track.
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

inline void clear_layout(QLayout* layout) {
    if (layout == nullptr) return;
    while (QLayoutItem* item = layout->takeAt(0)) {
        if (QWidget* widget = item->widget()) widget->deleteLater();
        delete item;
    }
}

inline QString percent_text(qint64 part, qint64 total) {
    if (total <= 0 || part <= 0) return QStringLiteral("0%");
    const qint64 percent = part * 100 / total;
    return percent == 0 ? QStringLiteral("<1%") : QStringLiteral("%1%").arg(percent);
}

inline QColor color_for_key(const QString& key) {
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

inline bool is_special_app(const QString& app_key) {
    return app_key == QStringLiteral("shell:desktop") ||
           app_key == QStringLiteral("self") ||
           app_key == QStringLiteral("protected") ||
           app_key == QStringLiteral("unknown") ||
           app_key == QStringLiteral("uwp:frame");
}


}  // namespace fennec::ui

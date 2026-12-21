#include "widget_components.h"

#include <QButtonGroup>
#include <QColor>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSvgRenderer>
#include <QVBoxLayout>
#include <QWidget>

namespace fennec::ui {

QPixmap tintedPixmap(const QString& name, const QColor& color, int size) {
    QSvgRenderer renderer(QStringLiteral(":/ui/icons/%1.svg").arg(name));
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);
    if (!renderer.isValid()) return pixmap;
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    renderer.render(&painter, QRectF(0, 0, size, size));
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(pixmap.rect(), color);
    return pixmap;
}

QIcon tintedIcon(const QString& name, const QColor& color) {
    return QIcon(tintedPixmap(name, color, 40));
}

QLabel* iconLabel(const QString& name, const QColor& color, int size) {
    auto* label = new QLabel();
    label->setFixedSize(size, size);
    label->setPixmap(tintedPixmap(name, color, size));
    label->setAlignment(Qt::AlignCenter);
    return label;
}

QFrame* makeCard(QWidget* parent) {
    auto* card = new QFrame(parent);
    card->setObjectName(QStringLiteral("card"));
    auto* shadow = new QGraphicsDropShadowEffect(card);
    shadow->setBlurRadius(22);
    shadow->setOffset(0, 7);
    shadow->setColor(QColor(17, 19, 24, 28));
    card->setGraphicsEffect(shadow);
    return card;
}

void applyCardShadowContentPadding(QLayout* layout) {
    if (layout == nullptr) return;
    layout->setContentsMargins(kCardShadowSide, kCardShadowTop, kCardShadowSide,
                               kCardShadowBottom);
}

QFrame* makeDivider(QWidget* parent) {
    auto* line = new QFrame(parent);
    line->setObjectName(QStringLiteral("rowDivider"));
    line->setFixedHeight(1);
    return line;
}

QWidget* makeRow(QWidget* parent, const QString& icon, const QColor& color,
                 const QString& title, const QString& subtitle, QWidget* trailing) {
    auto* row = new QWidget(parent);
    row->setMinimumHeight(56);
    auto* h = new QHBoxLayout(row);
    h->setContentsMargins(18, 12, 18, 12);
    h->setSpacing(14);
    if (!icon.isEmpty()) h->addWidget(iconLabel(icon, color));
    auto* text = new QVBoxLayout();
    text->setSpacing(2);
    auto* titleLabel = new QLabel(title, row);
    titleLabel->setObjectName(QStringLiteral("rowTitle"));
    titleLabel->setAccessibleName(title);
    text->addWidget(titleLabel);
    if (!subtitle.isEmpty()) {
        auto* subLabel = new QLabel(subtitle, row);
        subLabel->setObjectName(QStringLiteral("rowSub"));
        subLabel->setWordWrap(true);
        text->addWidget(subLabel);
    }
    h->addLayout(text, 1);
    if (trailing != nullptr) h->addWidget(trailing, 0, Qt::AlignVCenter);
    return row;
}

QWidget* makePage(const QString& title, const QString& subtitle, int index,
                  QWidget* owner, bool with_header) {
    auto* page = new QWidget(owner);
    page->setObjectName(QStringLiteral("page-%1").arg(index));
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(28, with_header ? 0 : 20, 28, 24);
    layout->setSpacing(14);
    if (!with_header) return page;

    auto* header = new QWidget(page);
    auto* header_layout = new QHBoxLayout(header);
    header_layout->setContentsMargins(2, 20, 2, 8);
    header_layout->setSpacing(16);
    auto* header_text = new QVBoxLayout();
    header_text->setSpacing(5);
    auto* heading = new QLabel(title, header);
    heading->setObjectName("pageTitle");
    heading->setAccessibleName(title);
    header_text->addWidget(heading);
    auto* sub = new QLabel(subtitle, header);
    sub->setObjectName("pageSubtitle");
    sub->setWordWrap(true);
    header_text->addWidget(sub);
    header_layout->addLayout(header_text, 1);
    auto* actions = new QWidget(header);
    actions->setObjectName(QStringLiteral("pageHeaderActions"));
    auto* action_layout = new QHBoxLayout(actions);
    action_layout->setContentsMargins(0, 0, 0, 2);
    action_layout->setSpacing(8);
    header_layout->addWidget(actions, 0, Qt::AlignBottom);
    layout->addWidget(header);
    return page;
}

QWidget* makeSegmentedRow(QWidget* parent, const QString& icon, const QColor& color,
                          const QString& title, const QString& subtitle,
                          QWidget* segmented) {
    auto* block = new QWidget(parent);
    auto* layout = new QVBoxLayout(block);
    layout->setContentsMargins(18, 10, 18, 12);
    layout->setSpacing(10);
    auto* head = new QHBoxLayout();
    head->setSpacing(14);
    head->addWidget(iconLabel(icon, color), 0, Qt::AlignVCenter);
    auto* text = new QVBoxLayout();
    text->setSpacing(2);
    auto* title_label = new QLabel(title, block);
    title_label->setObjectName(QStringLiteral("rowTitle"));
    text->addWidget(title_label);
    auto* sub_label = new QLabel(subtitle, block);
    sub_label->setObjectName(QStringLiteral("rowSub"));
    sub_label->setWordWrap(true);
    text->addWidget(sub_label);
    head->addLayout(text, 1);
    layout->addLayout(head);
    layout->addWidget(segmented);
    return block;
}

QWidget* makeGroupHeader(QWidget* parent, const QString& title, QWidget* trailing) {
    auto* header = new QWidget(parent);
    auto* h = new QHBoxLayout(header);
    h->setContentsMargins(8, 0, 8, 0);
    h->setSpacing(8);
    auto* label = new QLabel(title, header);
    label->setObjectName(QStringLiteral("groupTitle"));
    label->setAccessibleName(title);
    h->addWidget(label, 1);
    if (trailing != nullptr) h->addWidget(trailing, 0, Qt::AlignVCenter);
    return header;
}

QWidget* makeFieldRow(QWidget* parent, const QString& label, QWidget* field) {
    auto* row = new QWidget(parent);
    auto* h = new QHBoxLayout(row);
    h->setContentsMargins(18, 10, 18, 10);
    h->setSpacing(12);
    auto* label_widget = new QLabel(label, row);
    label_widget->setObjectName(QStringLiteral("rowSub"));
    label_widget->setFixedWidth(88);
    h->addWidget(label_widget);
    h->addWidget(field, 1);
    return row;
}

QWidget* makeSegmented(QWidget* parent,
                       const QVector<QPair<QString, QString>>& options,
                       const QString& current, const QString& automation_id,
                       const QString& accessible_name,
                       std::function<void(const QString&)> on_changed) {
    auto* outer = new QWidget(parent);
    outer->setObjectName(automation_id);
    outer->setAccessibleName(accessible_name);
    outer->setProperty("segmented", true);
    outer->setAttribute(Qt::WA_StyledBackground, true);
    // 38px height keeps the 17px QSS radius below half; see make_segmented().
    outer->setFixedHeight(38);
    auto* layout = new QHBoxLayout(outer);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(4);
    auto* group = new QButtonGroup(outer);
    group->setExclusive(true);
    bool matched = false;
    for (const auto& option : options) {
        auto* button = new QPushButton(option.first, outer);
        button->setObjectName(QStringLiteral("segItem"));
        button->setAccessibleName(option.first);
        button->setCheckable(true);
        button->setCursor(Qt::PointingHandCursor);
        button->setProperty("segmentValue", option.second);
        const bool checked = option.second == current;
        button->setChecked(checked);
        matched = matched || checked;
        group->addButton(button);
        layout->addWidget(button, 1);
        if (on_changed) {
            QObject::connect(button, &QPushButton::clicked, outer,
                             [on_changed, value = option.second]() { on_changed(value); });
        }
    }
    if (!matched && !options.isEmpty()) {
        if (auto* first = group->buttons().value(0)) first->setChecked(true);
    }
    return outer;
}

void setSegmentedCurrent(QWidget* segmented, const QString& value) {
    if (segmented == nullptr) return;
    const auto buttons = segmented->findChildren<QPushButton*>(QStringLiteral("segItem"));
    for (auto* button : buttons) {
        const bool checked = button->property("segmentValue").toString() == value;
        if (button->isChecked() != checked) {
            const QSignalBlocker blocker(button);
            button->setChecked(checked);
        }
    }
}

QWidget* makeCardSection(QWidget* parent, const QString& title, QWidget* trailing) {
    auto* header = new QWidget(parent);
    auto* h = new QHBoxLayout(header);
    h->setContentsMargins(18, 16, 18, 10);
    h->setSpacing(8);
    auto* label = new QLabel(title, header);
    label->setObjectName(QStringLiteral("sectionTitle"));
    label->setAccessibleName(title);
    h->addWidget(label, 1);
    if (trailing != nullptr) h->addWidget(trailing, 0, Qt::AlignVCenter);
    return header;
}

QLabel* makeTag(const QString& text, const char* tone) {
    auto* label = new QLabel(text);
    label->setObjectName(QString::fromLatin1(tone));
    label->setAccessibleName(text);
    return label;
}

}  // namespace fennec::ui
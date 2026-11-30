#include "widget_components.h"

#include <QColor>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>
#include <QVBoxLayout>
#include <QWidget>

namespace st::ui {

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

}  // namespace st::ui
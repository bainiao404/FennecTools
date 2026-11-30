#include "widget_components.h"

#include <QColor>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QLabel>
#include <QVBoxLayout>
#include <QWidget>

namespace st::ui {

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
// Shared Widgets building blocks used by the shell and standalone pages.
// Extracted from gate_window.cpp so page classes can stop sharing one translation unit.
#pragma once

#include <QPair>
#include <QString>
#include <QVector>

#include <functional>

class QColor;
class QFrame;
class QIcon;
class QLabel;
class QLayout;
class QPixmap;
class QWidget;

namespace fennec::ui {

// QGraphicsDropShadowEffect (blur 22, offset 0,7) paints outside the card frame.
// Scroll contents and column layouts must reserve this padding, otherwise the shadow
// is hard-clipped at the viewport/content boundary.
inline constexpr int kCardShadowSide = 24;
inline constexpr int kCardShadowTop = 18;
inline constexpr int kCardShadowBottom = 32;

QPixmap tintedPixmap(const QString& name, const QColor& color, int size);
QIcon tintedIcon(const QString& name, const QColor& color);
QLabel* iconLabel(const QString& name, const QColor& color, int size = 20);
void applyCardShadowContentPadding(QLayout* layout);

QWidget* makePage(const QString& title, const QString& subtitle, int index,
                  QWidget* owner, bool with_header = true);
QFrame* makeCard(QWidget* parent);
QFrame* makeDivider(QWidget* parent);
QWidget* makeCardSection(QWidget* parent, const QString& title,
                         QWidget* trailing = nullptr);
QWidget* makeRow(QWidget* parent, const QString& icon, const QColor& color,
                 const QString& title, const QString& subtitle, QWidget* trailing);
QWidget* makeSegmentedRow(QWidget* parent, const QString& icon, const QColor& color,
                          const QString& title, const QString& subtitle,
                          QWidget* segmented);
QWidget* makeGroupHeader(QWidget* parent, const QString& title,
                         QWidget* trailing = nullptr);
QWidget* makeFieldRow(QWidget* parent, const QString& label, QWidget* field);
QWidget* makeSegmented(QWidget* parent,
                       const QVector<QPair<QString, QString>>& options,
                       const QString& current, const QString& automation_id,
                       const QString& accessible_name,
                       std::function<void(const QString&)> on_changed);
void setSegmentedCurrent(QWidget* segmented, const QString& value);
QLabel* makeTag(const QString& text, const char* tone = "tagMuted");

}  // namespace fennec::ui
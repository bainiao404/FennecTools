// Shared Widgets building blocks used by the shell and standalone pages.
// Extracted from gate_window.cpp so page classes can stop sharing one translation unit.
#pragma once

#include <QString>

class QColor;
class QFrame;
class QIcon;
class QLabel;
class QPixmap;
class QWidget;

namespace st::ui {

QPixmap tintedPixmap(const QString& name, const QColor& color, int size);
QIcon tintedIcon(const QString& name, const QColor& color);
QLabel* iconLabel(const QString& name, const QColor& color, int size = 20);

QFrame* makeCard(QWidget* parent);
QFrame* makeDivider(QWidget* parent);
QWidget* makeCardSection(QWidget* parent, const QString& title,
                         QWidget* trailing = nullptr);
QWidget* makeRow(QWidget* parent, const QString& icon, const QColor& color,
                 const QString& title, const QString& subtitle, QWidget* trailing);
QLabel* makeTag(const QString& text, const char* tone = "tagMuted");

}  // namespace st::ui
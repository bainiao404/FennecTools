// Shared Widgets building blocks used by the shell and standalone pages.
// Extracted from gate_window.cpp so page classes can stop sharing one translation unit.
#pragma once

#include <QString>

class QFrame;
class QLabel;
class QWidget;

namespace st::ui {

QFrame* makeCard(QWidget* parent);
QWidget* makeCardSection(QWidget* parent, const QString& title,
                         QWidget* trailing = nullptr);
QLabel* makeTag(const QString& text, const char* tone = "tagMuted");

}  // namespace st::ui
#include "panel_window.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <QApplication>
#include <QCursor>
#include <QDate>
#include <QDateTime>
#include <QDialog>
#include <QEnterEvent>
#include <QEvent>
#include <QFileInfo>
#include <QFrame>
#include <QGuiApplication>
#include <QImage>
#include <QHBoxLayout>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QListWidget>
#include <QListWidgetItem>
#include <QLocale>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTime>
#include <QTimer>
#include <QVariant>
#include <QVBoxLayout>

#include <algorithm>

#include "fennec/addon/addon_api.h"
#include "grid_page.h"
#include "negone_layout.h"
#include "widget_registry.h"
#include "widget_gallery.h"

namespace fennec::negone {
namespace {

constexpr int kRadius = 18;
constexpr int kHideGraceMs = 700;
constexpr int kAnimationMs = 240;

QPushButton* make_header_button(const QString& text, const QString& name, QWidget* parent,
                                const QString& accessible) {
    auto* button = new QPushButton(text, parent);
    button->setObjectName(name);
    button->setAccessibleName(accessible);
    button->setCursor(Qt::PointingHandCursor);
    button->setFlat(true);
    button->setFocusPolicy(Qt::NoFocus);
    return button;
}

QPushButton* make_footer_button(const QString& text, const QString& name,
                                const QString& accessible, QWidget* parent) {
    auto* button = new QPushButton(text, parent);
    button->setObjectName(name);
    button->setAccessibleName(accessible);
    button->setCursor(Qt::PointingHandCursor);
    button->setFlat(true);
    return button;
}

QString widget_qss(bool dark) {
    return dark ? QStringLiteral(
                      "QStackedWidget#negonePageStack { background: transparent; }"
                      "QScrollArea#negoneGridPage { background: transparent;"
                      " border:none; }"
                      "QScrollArea#negoneGridPage > QWidget > QWidget {"
                      " background: transparent; }"
                      "QWidget#negoneGridCanvas { background: transparent; }"
                      "QScrollArea#negoneGalleryScroll { background: transparent;"
                      " border:none; }"
                      "QScrollArea#negoneGalleryScroll > QWidget > QWidget {"
                      " background: transparent; }"
                      "QListWidget#negoneTodoList { background:transparent;"
                      " border:none; outline:0; }"
                      "QListWidget#negoneTodoList::item { border:none;"
                      " border-radius:6px; background:transparent; }"
                      "QToolButton#negoneTodoFilter { background:rgba(255,255,255,0.06);"
                      " border:none; border-radius:9px; color:#C2C6CF;"
                      " padding:2px 7px; font-size:10px; font-weight:600; }"
                      "QToolButton#negoneTodoFilter:hover {"
                      " background:rgba(255,255,255,0.10); color:#ECEDF0; }"
                      "QToolButton#negoneTodoFilter:checked {"
                      " background:rgba(52,130,255,0.20); color:#9CC3FF; }"
                      "QToolButton#negoneTodoOverflow { background:transparent;"
                      " border:none; border-radius:5px; color:#8A8D96;"
                      " font-size:13px; font-weight:600; padding:1px 5px; }"
                      "QToolButton#negoneTodoOverflow:hover {"
                      " background:rgba(255,255,255,0.09); color:#ECEDF0; }"
                      "QListWidget#negoneTodoList QScrollBar:vertical { width:6px;"
                      " background:transparent; margin:0; }"
                      "QListWidget#negoneTodoList QScrollBar::handle:vertical {"
                      " background:rgba(255,255,255,0.18); border-radius:3px;"
                      " min-height:20px; }"
                      "QListWidget#negoneTodoList QScrollBar::handle:vertical:hover {"
                      " background:rgba(255,255,255,0.30); }"
                      "QListWidget#negoneTodoList QScrollBar::add-line:vertical,"
                      "QListWidget#negoneTodoList QScrollBar::sub-line:vertical {"
                      " height:0; }"
                      "QListWidget#negoneTodoList QScrollBar::add-page:vertical,"
                      "QListWidget#negoneTodoList QScrollBar::sub-page:vertical {"
                      " background:transparent; }"
                      "QTextEdit#negoneNoteEdit > QWidget { background: transparent; }"
                      "QFrame#negoneWidgetFrame { background:rgba(255,255,255,0.055);"
                      " border:1px solid rgba(255,255,255,0.08);"
                      " border-radius:14px; }"
                      "QFrame#negoneWidgetFrame[kind=\"shortcut\"],"
                      "QFrame#negoneWidgetFrame[kind=\"folder\"] {"
                      " background:transparent; border:none; }"
                      "QWidget#negoneWidgetHeader { background:transparent; }"
                      "QLabel#negoneWidgetTitle { color:#8A8D96; font-size:10px;"
                      " font-weight:600; }"
                      "QPushButton#negoneWidgetConfigButton { background:transparent;"
                      " color:#8A8D96; border:none; border-radius:5px;"
                      " font-size:12px; }"
                      "QPushButton#negoneWidgetConfigButton:hover {"
                      " background:rgba(255,255,255,0.09); color:#ECEDF0; }"
                      "QToolButton#negoneWidgetDrag,"
                      "QToolButton#negoneWidgetAction { color:#8A8D96;"
                      " background:transparent; border:none; border-radius:5px;"
                      " font-size:12px; }"
                      "QToolButton#negoneWidgetDrag:hover,"
                      "QToolButton#negoneWidgetAction:hover {"
                      " background:rgba(255,255,255,0.09); color:#ECEDF0; }"
                      "QLabel#negoneClockTime { color:#ECEDF0; font-size:26px;"
                      " font-weight:600; }"
                      "QLabel#negoneClockDate { color:#9A9DA6; font-size:11px; }"
                      "QTextEdit#negoneNoteEdit { background:transparent; border:none;"
                      " color:#C2C6CF; font-size:12px;"
                      " selection-background-color:rgba(52,130,255,0.35); }"
                      "QLineEdit#negoneTodoInput { background:rgba(255,255,255,0.055);"
                      " border:1px solid transparent; border-radius:6px; color:#ECEDF0;"
                      " padding:3px 6px; font-size:11px; }"
                      "QLineEdit#negoneTodoInput:focus {"
                      " border-color:rgba(52,130,255,0.65); }"
                      "QLineEdit#negoneTodoInput:disabled { color:#5F626A; }"
                      "QLineEdit#negoneTodoEditor { background:rgba(255,255,255,0.10);"
                      " border:1px solid #3482FF; border-radius:5px; color:#ECEDF0;"
                      " padding:1px 4px; font-size:11px; }"
                      "QToolButton#negoneTodoAdd { color:#8A8D96; background:transparent;"
                      " border:none; border-radius:5px; font-size:12px; }"
                      "QToolButton#negoneTodoAdd:hover { background:rgba(255,255,255,0.09);"
                      " color:#ECEDF0; }"
                      "QToolButton#negoneSystemButton { background:rgba(255,255,255,0.06);"
                      " border:none; border-radius:8px; color:#C2C6CF;"
                      " font-size:11px; padding:4px; }"
                      "QToolButton#negoneSystemButton:hover {"
                      " background:rgba(255,255,255,0.12); color:#ECEDF0; }"
                      "QToolButton#negoneShortcutButton { background:transparent;"
                      " border:none; color:#C2C6CF; font-size:10px; padding:2px; }"
                      "QToolButton#negoneShortcutButton:hover {"
                      " background:rgba(255,255,255,0.06); border-radius:9px; }"
                      "QLabel#negoneEmptyHint { color:#777B85; font-size:11px; }"
                      "QWidget#negoneFooterBar { background:transparent; }"
                      "QLabel#delete-hint { color:#0B7A3A; font-size:11px;"
                      " font-weight:600; background:rgba(15,180,80,0.10);"
                      " border:1px solid rgba(15,180,80,0.35); border-radius:6px;"
                      " padding:2px 10px; }"
                      "QLabel#delete-hint[negoneDeleteZone=\"true\"] {"
                      " background:rgba(15,180,80,0.25);"
                      " border:1px solid rgba(15,180,80,0.80); }"
                      "QPushButton#negoneEditButton { background:rgba(52,130,255,0.18);"
                      " color:#9CC3FF; border:none; border-radius:9px;"
                      " padding:4px 10px; font-size:11px; }"
                      "QPushButton#negoneAddWidgetButton,"
                      "QPushButton#negoneAddPageButton,"
                      "QPushButton#negoneRemovePageButton { background:transparent;"
                      " color:#8A8D96; border:none; border-radius:7px;"
                      " padding:4px 6px; font-size:11px; }"
                      "QPushButton#negoneAddWidgetButton:hover,"
                      "QPushButton#negoneAddPageButton:hover,"
                      "QPushButton#negoneRemovePageButton:hover {"
                      " background:rgba(255,255,255,0.08); color:#ECEDF0; }"
                      "QPushButton#negonePageDot { color:#8A8D96;"
                      " background:transparent; border:none; padding:0;"
                      " font-size:10px; }"
                      "QLabel#negoneToast { background:rgba(16,17,20,242);"
                      " color:#ECEDF0; border:1px solid rgba(255,255,255,0.12);"
                      " border-radius:10px; padding:7px 12px; font-size:11px; }"
                      "QDialog#negoneGalleryDialog { background:#15161A; }"
                      "QFrame#negoneGalleryRow { background:rgba(255,255,255,0.055);"
                      " border:1px solid rgba(255,255,255,0.08);"
                      " border-radius:12px; }"
                      "QLabel#negoneGalleryTitle { color:#ECEDF0; font-size:13px;"
                      " font-weight:600; }"
                      "QLabel#negoneGalleryCategory { color:#9CC3FF;"
                      " background:rgba(52,130,255,0.18); border-radius:8px;"
                      " padding:1px 6px; font-size:10px; }"
                      "QLabel#negoneGalleryDescription { color:#A8ACB6;"
                      " font-size:11px; }"
                      "QLabel#negoneGallerySize { color:#777B85; font-size:10px; }"
                      "QLabel#negoneGalleryHint { color:#A8ACB6; font-size:11px; }"
                      "QPushButton#negoneGalleryAdd { background:rgba(52,130,255,0.2);"
                      " color:#DCEAFF; border:none; border-radius:8px;"
                      " padding:5px 10px; font-size:11px; }"
                      "QPushButton#negoneDialogClose { background:rgba(52,130,255,0.22);"
                      " color:#DCEAFF; border:none; border-radius:8px;"
                      " padding:6px 18px; font-size:12px; }"
                      "QPushButton#negoneDialogClose:hover {"
                      " background:rgba(52,130,255,0.36); }")
                : QStringLiteral(
                      "QStackedWidget#negonePageStack { background: transparent; }"
                      "QScrollArea#negoneGridPage { background: transparent;"
                      " border:none; }"
                      "QScrollArea#negoneGridPage > QWidget > QWidget {"
                      " background: transparent; }"
                      "QWidget#negoneGridCanvas { background: transparent; }"
                      "QScrollArea#negoneGalleryScroll { background: transparent;"
                      " border:none; }"
                      "QScrollArea#negoneGalleryScroll > QWidget > QWidget {"
                      " background: transparent; }"
                      "QListWidget#negoneTodoList { background:transparent;"
                      " border:none; outline:0; }"
                      "QListWidget#negoneTodoList::item { border:none;"
                      " border-radius:6px; background:transparent; }"
                      "QToolButton#negoneTodoFilter { background:#F1F3F7;"
                      " border:none; border-radius:9px; color:#5A5D66;"
                      " padding:2px 7px; font-size:10px; font-weight:600; }"
                      "QToolButton#negoneTodoFilter:hover { background:#E7E9EE;"
                      " color:#17181C; }"
                      "QToolButton#negoneTodoFilter:checked { background:#EAF3FF;"
                      " color:#2569D9; }"
                      "QToolButton#negoneTodoOverflow { background:transparent;"
                      " border:none; border-radius:5px; color:#8A8D96;"
                      " font-size:13px; font-weight:600; padding:1px 5px; }"
                      "QToolButton#negoneTodoOverflow:hover { background:#F1F3F7;"
                      " color:#17181C; }"
                      "QListWidget#negoneTodoList QScrollBar:vertical { width:6px;"
                      " background:transparent; margin:0; }"
                      "QListWidget#negoneTodoList QScrollBar::handle:vertical {"
                      " background:#D6D9E0; border-radius:3px; min-height:20px; }"
                      "QListWidget#negoneTodoList QScrollBar::handle:vertical:hover {"
                      " background:#C2C6CF; }"
                      "QListWidget#negoneTodoList QScrollBar::add-line:vertical,"
                      "QListWidget#negoneTodoList QScrollBar::sub-line:vertical {"
                      " height:0; }"
                      "QListWidget#negoneTodoList QScrollBar::add-page:vertical,"
                      "QListWidget#negoneTodoList QScrollBar::sub-page:vertical {"
                      " background:transparent; }"
                      "QTextEdit#negoneNoteEdit > QWidget { background: transparent; }"
                      "QFrame#negoneWidgetFrame { background:rgba(255,255,255,0.9);"
                      " border:1px solid #E7E9EE; border-radius:14px; }"
                      "QFrame#negoneWidgetFrame[kind=\"shortcut\"],"
                      "QFrame#negoneWidgetFrame[kind=\"folder\"] {"
                      " background:transparent; border:none; }"
                      "QWidget#negoneWidgetHeader { background:transparent; }"
                      "QLabel#negoneWidgetTitle { color:#8A8D96; font-size:10px;"
                      " font-weight:600; }"
                      "QPushButton#negoneWidgetConfigButton { background:transparent;"
                      " color:#8A8D96; border:none; border-radius:5px;"
                      " font-size:12px; }"
                      "QPushButton#negoneWidgetConfigButton:hover {"
                      " background:rgba(0,0,0,0.06); color:#17181C; }"
                      "QToolButton#negoneWidgetDrag,"
                      "QToolButton#negoneWidgetAction { color:#8A8D96;"
                      " background:transparent; border:none; border-radius:5px;"
                      " font-size:12px; }"
                      "QToolButton#negoneWidgetDrag:hover,"
                      "QToolButton#negoneWidgetAction:hover {"
                      " background:rgba(0,0,0,0.06); color:#17181C; }"
                      "QLabel#negoneClockTime { color:#17181C; font-size:26px;"
                      " font-weight:600; }"
                      "QLabel#negoneClockDate { color:#5A5D66; font-size:11px; }"
                      "QTextEdit#negoneNoteEdit { background:transparent; border:none;"
                      " color:#5A5D66; font-size:12px;"
                      " selection-background-color:#DCEAFF; }"
                      "QLineEdit#negoneTodoInput { background:#F1F3F7;"
                      " border:1px solid transparent; border-radius:6px; color:#17181C;"
                      " padding:3px 6px; font-size:11px; }"
                      "QLineEdit#negoneTodoInput:focus { border-color:#3482FF; }"
                      "QLineEdit#negoneTodoInput:disabled { color:#A9ADB8; }"
                      "QLineEdit#negoneTodoEditor { background:#FFFFFF;"
                      " border:1px solid #3482FF; border-radius:5px; color:#17181C;"
                      " padding:1px 4px; font-size:11px; }"
                      "QToolButton#negoneTodoAdd { color:#8A8D96; background:transparent;"
                      " border:none; border-radius:5px; font-size:12px; }"
                      "QToolButton#negoneTodoAdd:hover { background:#F1F3F7;"
                      " color:#17181C; }"
                      "QToolButton#negoneSystemButton { background:#F1F3F7;"
                      " border:none; border-radius:8px; color:#5A5D66;"
                      " font-size:11px; padding:4px; }"
                      "QToolButton#negoneSystemButton:hover {"
                      " background:#E7E9EE; color:#17181C; }"
                      "QToolButton#negoneShortcutButton { background:transparent;"
                      " border:none; color:#5A5D66; font-size:10px; padding:2px; }"
                      "QToolButton#negoneShortcutButton:hover {"
                      " background:rgba(0,0,0,0.05); border-radius:9px; }"
                      "QLabel#negoneEmptyHint { color:#8A8D96; font-size:11px; }"
                      "QWidget#negoneFooterBar { background:transparent; }"
                      "QLabel#delete-hint { color:#0B7A3A; font-size:11px;"
                      " font-weight:600; background:rgba(15,180,80,0.10);"
                      " border:1px solid rgba(15,180,80,0.35); border-radius:6px;"
                      " padding:2px 10px; }"
                      "QLabel#delete-hint[negoneDeleteZone=\"true\"] {"
                      " background:rgba(15,180,80,0.25);"
                      " border:1px solid rgba(15,180,80,0.80); }"
                      "QPushButton#negoneEditButton { background:#EAF3FF;"
                      " color:#3482FF; border:none; border-radius:9px;"
                      " padding:4px 10px; font-size:11px; }"
                      "QPushButton#negoneAddWidgetButton,"
                      "QPushButton#negoneAddPageButton,"
                      "QPushButton#negoneRemovePageButton { background:transparent;"
                      " color:#8A8D96; border:none; border-radius:7px;"
                      " padding:4px 6px; font-size:11px; }"
                      "QPushButton#negoneAddWidgetButton:hover,"
                      "QPushButton#negoneAddPageButton:hover,"
                      "QPushButton#negoneRemovePageButton:hover {"
                      " background:rgba(0,0,0,0.06); color:#17181C; }"
                      "QPushButton#negonePageDot { color:#8A8D96;"
                      " background:transparent; border:none; padding:0;"
                      " font-size:10px; }"
                      "QLabel#negoneToast { background:rgba(255,255,255,244);"
                      " color:#17181C; border:1px solid #D9DCE4;"
                      " border-radius:10px; padding:7px 12px; font-size:11px; }"
                      "QDialog#negoneGalleryDialog { background:#F3F4F7; }"
                      "QFrame#negoneGalleryRow { background:#FFFFFF;"
                      " border:1px solid #E7E9EE; border-radius:12px; }"
                      "QLabel#negoneGalleryTitle { color:#17181C; font-size:13px;"
                      " font-weight:600; }"
                      "QLabel#negoneGalleryCategory { color:#3482FF;"
                      " background:#EAF3FF; border-radius:8px;"
                      " padding:1px 6px; font-size:10px; }"
                      "QLabel#negoneGalleryDescription { color:#5A5D66;"
                      " font-size:11px; }"
                      "QLabel#negoneGallerySize { color:#8A8D96; font-size:10px; }"
                      "QLabel#negoneGalleryHint { color:#5A5D66; font-size:11px; }"
                      "QPushButton#negoneGalleryAdd { background:#EAF3FF;"
                      " color:#2569D9; border:none; border-radius:8px;"
                      " padding:5px 10px; font-size:11px; }"
                      "QPushButton#negoneDialogClose { background:#EAF3FF;"
                      " color:#2569D9; border:none; border-radius:8px;"
                      " padding:6px 18px; font-size:12px; }"
                      "QPushButton#negoneDialogClose:hover { background:#DCEAFF; }");
}

QString host_qss(bool dark) {
    return dark ? QStringLiteral(
                      "QLabel#negoneHostPrimary { color:#ECEDF0; font-size:17px;"
                      " font-weight:600; }"
                      "QLabel#negoneHostSecondary { color:#9A9DA6; font-size:11px; }"
                      "QLabel#negoneHostDetail { color:#8A8D96; font-size:10px; }"
                      "QLabel#negoneHostError { color:#FF6961; font-size:11px; }"
                      "QLabel#negoneHostPreview { color:#C2C6CF; font-size:11px; }"
                      "QPushButton#negoneHostButton { background:rgba(52,130,255,0.18);"
                      " color:#DCEAFF; border:none; border-radius:8px;"
                      " padding:4px 8px; font-size:11px; }"
                      "QPushButton#negoneHostButton:hover {"
                      " background:rgba(52,130,255,0.28); }"
                      "QPushButton#negoneHostButton:disabled {"
                      " color:#777B85; background:rgba(255,255,255,0.05); }"
                      "QFrame#negoneHostClipboardTabs { background:rgba(255,255,255,0.05);"
                      " border:1px solid rgba(255,255,255,0.06); border-radius:9px; }"
                      "QPushButton#negoneHostChip { background:transparent;"
                      " color:#9A9DA6; border:none; border-radius:7px;"
                      " padding:2px 10px; font-size:10.5px; font-weight:600; }"
                      "QPushButton#negoneHostChip:hover {"
                      " background:rgba(255,255,255,0.08); color:#ECEDF0; }"
                      "QPushButton#negoneHostChip:checked {"
                      " background:rgba(52,130,255,0.30); color:#DCEAFF; }"
                      "QPushButton#negoneHostLink { background:transparent;"
                      " color:#9CC3FF; border:none; padding:2px 4px;"
                      " font-size:10px; font-weight:600; }"
                      "QPushButton#negoneHostLink:hover { color:#DCEAFF; }"
                      "QLabel#negoneHostClipTag { color:#9CC3FF;"
                      " background:rgba(52,130,255,0.16); border-radius:4px;"
                      " padding:0px 3px; font-size:9px; font-weight:600; }"
                      "QLabel#negoneHostClipboardPreview { color:#ECEDF0;"
                      " font-size:11.5px; font-weight:500; }"
                      "QLabel#negoneHostClipBadgeText { color:#9CC3FF;"
                      " background:rgba(52,130,255,0.18); border-radius:7px;"
                      " font-size:10px; font-weight:600; }"
                      "QLabel#negoneHostClipBadgeImage { color:#FFCF8A;"
                      " background:rgba(255,159,10,0.16); border-radius:7px;"
                      " font-size:10px; font-weight:600; }"
                      "QLabel#negoneHostClipThumb { background:rgba(255,255,255,0.06);"
                      " border-radius:7px; }"
                      "QLabel#negoneHostMeta { color:#8A8D96; font-size:10px; }"
                      "QListWidget#negoneHostClipboardList { background:transparent;"
                      " border:none; outline:0; }"
                      "QListWidget#negoneHostClipboardList::item { border:none;"
                      " border-radius:8px; }"
                      "QListWidget#negoneHostClipboardList::item:hover {"
                      " background:rgba(255,255,255,0.06); }"
                      "QListWidget#negoneHostClipboardList::item:selected {"
                      " background:rgba(52,130,255,0.16); }"
                      "QFrame#negoneHostClipboardRow { background:transparent;"
                      " border:none; border-bottom:1px solid rgba(255,255,255,0.055); }"
                      "QListWidget#negoneHostClipboardList QScrollBar:vertical {"
                      " background:transparent; width:6px; margin:0; }"
                      "QListWidget#negoneHostClipboardList QScrollBar::handle:vertical {"
                      " background:rgba(255,255,255,0.18); border-radius:3px;"
                      " min-height:20px; }"
                      "QListWidget#negoneHostClipboardList QScrollBar::handle:vertical:hover {"
                      " background:rgba(255,255,255,0.28); }"
                      "QListWidget#negoneHostClipboardList QScrollBar::add-line:vertical,"
                      "QListWidget#negoneHostClipboardList QScrollBar::sub-line:vertical {"
                      " height:0; background:none; border:none; }"
                      "QListWidget#negoneHostClipboardList QScrollBar::add-page:vertical,"
                      "QListWidget#negoneHostClipboardList QScrollBar::sub-page:vertical {"
                      " background:none; }"
                      "QFrame#negoneHostClipboardPinMark { background:#3482FF;"
                      " border:none; border-radius:1px; }"
                      "QLabel#negoneHostClipboardEmpty { color:#8A8D96;"
                      " font-size:10.5px; }"
                      "QLabel#negoneResourceLabel { color:#9A9DA6;"
                      " font-size:10px; font-weight:600; }"
                      "QLabel#negoneResourceValue { color:#ECEDF0;"
                      " font-size:12px; font-weight:600; }"
                      "QLabel#negoneResourceNumberValue { color:#ECEDF0;"
                      " font-size:15px; font-weight:600; }"
                      "QLabel#negoneResourceNetworkValue { color:#C2C6CF;"
                      " font-size:9.5px; font-weight:500; }"
                      "QLabel#negoneResourceRingValue { color:#ECEDF0;"
                      " font-size:11px; font-weight:600; }"
                      "QLabel#negoneResourceDetail { color:#8A8D96;"
                      " font-size:9.5px; }"
                      "QLabel#negoneResourceFooter { color:#8A8D96;"
                      " font-size:9.5px; }"
                      "QLineEdit#negoneWebSearchInput { background:rgba(255,255,255,0.06);"
                      " border:none; border-radius:8px; padding:4px 8px;"
                      " color:#ECEDF0; font-size:11px;"
                      " selection-background-color:rgba(52,130,255,0.35); }"
                      "QToolButton#negoneWebSearchBrowser { background:transparent;"
                      " border:none; border-radius:7px; padding:2px; }"
                      "QToolButton#negoneWebSearchBrowser:hover {"
                      " background:rgba(255,255,255,0.08); }"
                      "QPushButton#negoneWebSearchGo { background:rgba(52,130,255,0.22);"
                      " color:#DCEAFF; border:none; border-radius:8px; padding:0;"
                      " font-size:11px; font-weight:600; }"
                      "QPushButton#negoneWebSearchGo:hover {"
                      " background:rgba(52,130,255,0.34); }"
                      "QLabel#negoneWebSearchSection { color:#8A8D96; font-size:9.5px;"
                      " font-weight:600; }"
                      "QPushButton#negoneWebSearchClear { background:transparent;"
                      " color:#9CC3FF; border:none; padding:0 2px; font-size:9.5px;"
                      " font-weight:600; }"
                      "QPushButton#negoneWebSearchClear:hover { color:#DCEAFF; }"
                      "QPushButton#negoneWebSearchRecentRow { background:transparent;"
                      " color:#C2C6CF; border:none; text-align:left; padding:1px 4px;"
                      " font-size:10.5px; border-radius:6px; }"
                      "QPushButton#negoneWebSearchRecentRow:hover {"
                      " background:rgba(255,255,255,0.07); color:#ECEDF0; }"
                      "QPushButton#negoneWebSearchSiteChip {"
                      " background:rgba(255,255,255,0.055); color:#C2C6CF;"
                      " border:none; border-radius:7px; padding:2px 4px;"
                      " font-size:10px; }"
                      "QPushButton#negoneWebSearchSiteChip:hover {"
                      " background:rgba(52,130,255,0.18); color:#DCEAFF; }"
                      "QLabel#negoneWebSearchEmpty { color:#777B85; font-size:10px; }"
                      "QLabel#negoneWebSearchHint { color:#8A8D96; font-size:9.5px; }"
                      "QToolButton#negoneBookmarkNav { background:transparent;"
                      " color:#8A8D96; border:none; border-radius:6px;"
                      " font-size:15px; font-weight:600; }"
                      "QToolButton#negoneBookmarkNav:hover {"
                      " background:rgba(255,255,255,0.08); color:#ECEDF0; }"
                      "QToolButton#negoneBookmarkNav:disabled { color:#555A64; }"
                      "QToolButton#negoneBookmarkSource { background:transparent;"
                      " color:#C2C6CF; border:none; border-radius:7px;"
                      " padding:0; font-size:10px; }"
                      "QToolButton#negoneBookmarkSource:hover {"
                      " background:rgba(255,255,255,0.08); color:#ECEDF0; }"
                      "QToolButton#negoneBookmarkViewToggle { background:transparent;"
                      " color:#9A9DA6; border:none; border-radius:7px;"
                      " padding:0; font-size:9.5px; font-weight:600; }"
                      "QToolButton#negoneBookmarkViewToggle:hover {"
                      " background:rgba(255,255,255,0.08); color:#ECEDF0; }"
                      "QLabel#negoneBookmarkCrumb { color:#9A9DA6;"
                      " font-size:10px; font-weight:600; }"
                      "QLineEdit#negoneBookmarkSearch { background:rgba(255,255,255,0.06);"
                      " border:none; border-radius:7px; padding:2px 7px;"
                      " color:#ECEDF0; font-size:10px; }"
                      "QLineEdit#negoneBookmarkSearch:focus {"
                      " border:1px solid rgba(52,130,255,0.65);"
                      " padding:1px 6px; }"
                      "QLineEdit#negoneBookmarkSearch:disabled { color:#666B74; }"
                      "QLineEdit#negoneBookmarkSearch QToolButton {"
                      " background:transparent; border:none; padding:0; margin:0; }"
                      "QListWidget#negoneBookmarkList { background:transparent;"
                      " border:none; outline:0; }"
                      "QListWidget#negoneBookmarkList::item { border:none;"
                      " background:transparent; }"
                      "QListWidget#negoneBookmarkList::item:selected {"
                      " background:rgba(52,130,255,0.12); }"
                      "QListWidget#negoneBookmarkList QScrollBar:vertical {"
                      " background:transparent; width:6px; margin:0; }"
                      "QListWidget#negoneBookmarkList QScrollBar::handle:vertical {"
                      " background:rgba(255,255,255,0.18); border-radius:3px;"
                      " min-height:20px; }"
                      "QListWidget#negoneBookmarkList QScrollBar::handle:vertical:hover {"
                      " background:rgba(255,255,255,0.28); }"
                      "QListWidget#negoneBookmarkList QScrollBar::add-line:vertical,"
                      "QListWidget#negoneBookmarkList QScrollBar::sub-line:vertical {"
                      " height:0; background:none; border:none; }"
                      "QListWidget#negoneBookmarkList QScrollBar::add-page:vertical,"
                      "QListWidget#negoneBookmarkList QScrollBar::sub-page:vertical {"
                      " background:none; }"
                      "QFrame#negoneBookmarkRow { background:transparent;"
                      " border:none; border-radius:7px; }"
                      "QFrame#negoneBookmarkRow:hover {"
                      " background:rgba(255,255,255,0.06); }"
                      "QLabel#negoneBookmarkChevron { color:#777B85;"
                      " font-size:11px; font-weight:600; }"
                      "QLabel#negoneBookmarkTitle { color:#C2C6CF;"
                      " font-size:11px; font-weight:500; }"
                      "QLabel#negoneBookmarkTitleStrong { color:#E3E5EA;"
                      " font-size:11px; font-weight:600; }"
                      "QLabel#negoneBookmarkMeta { color:#777B85; font-size:9.5px; }"
                      "QLabel#negoneBookmarkBadge { color:#9CC3FF;"
                      " background:rgba(52,130,255,0.18); border-radius:6px;"
                      " padding:0 4px; font-size:9px; font-weight:600; }"
                      "QWidget#negoneBookmarkEmptyHost { background:transparent; }"
                      "QLabel#negoneBookmarkEmpty { color:#A2A6AE;"
                      " font-size:10.5px; font-weight:500; }"
                      "QLabel#negoneBookmarkEmptyHint { color:#6F747E; font-size:9px; }"
                      "QPushButton#negoneMessageRow { background:transparent;"
                      " color:#C2C6CF; border:none; text-align:left;"
                      " padding:2px 4px; font-size:11px; border-radius:6px; }"
                      "QPushButton#negoneMessageRow:hover {"
                      " background:rgba(255,255,255,0.07); color:#ECEDF0; }"
                      "QPushButton#negoneCommandButton { background:rgba(255,255,255,0.055);"
                      " color:#C2C6CF; border:none; border-radius:7px;"
                      " padding:3px 5px; font-size:10px; text-align:left; }"
                      "QPushButton#negoneCommandButton:hover {"
                      " background:rgba(52,130,255,0.18); color:#DCEAFF; }"
                      "QPushButton#negoneCommandButton:disabled { color:#777B85;"
                      " background:rgba(255,255,255,0.03); }"
                      "QProgressBar#negoneTransferBar { background:rgba(255,255,255,0.08);"
                      " border:none; border-radius:3px; }"
                      "QProgressBar#negoneTransferBar::chunk { background:#3482FF;"
                      " border-radius:3px; }"
                      "QScrollArea#negoneHostScroll, QWidget#negoneHostRows {"
                      " background:transparent; border:none; }"
                      "QScrollArea#negoneHostScroll > QWidget > QWidget {"
                      " background:transparent; }")
                : QStringLiteral(
                      "QLabel#negoneHostPrimary { color:#17181C; font-size:17px;"
                      " font-weight:600; }"
                      "QLabel#negoneHostSecondary { color:#5A5D66; font-size:11px; }"
                      "QLabel#negoneHostDetail { color:#8A8D96; font-size:10px; }"
                      "QLabel#negoneHostError { color:#FF3B30; font-size:11px; }"
                      "QLabel#negoneHostPreview { color:#5A5D66; font-size:11px; }"
                      "QPushButton#negoneHostButton { background:#EAF3FF;"
                      " color:#2569D9; border:none; border-radius:8px;"
                      " padding:4px 8px; font-size:11px; }"
                      "QPushButton#negoneHostButton:hover { background:#DCEAFF; }"
                      "QPushButton#negoneHostButton:disabled { color:#8A8D96;"
                      " background:#F1F3F7; }"
                      "QFrame#negoneHostClipboardTabs { background:rgba(0,0,0,0.035);"
                      " border:1px solid rgba(0,0,0,0.055); border-radius:9px; }"
                      "QPushButton#negoneHostChip { background:transparent;"
                      " color:#8A8D96; border:none; border-radius:7px;"
                      " padding:2px 10px; font-size:10.5px; font-weight:600; }"
                      "QPushButton#negoneHostChip:hover {"
                      " background:rgba(0,0,0,0.05); color:#17181C; }"
                      "QPushButton#negoneHostChip:checked {"
                      " background:#FFFFFF; color:#2569D9;"
                      " border:1px solid rgba(37,105,217,0.16); }"
                      "QPushButton#negoneHostLink { background:transparent;"
                      " color:#2569D9; border:none; padding:2px 4px;"
                      " font-size:10px; font-weight:600; }"
                      "QPushButton#negoneHostLink:hover { color:#1F54B0; }"
                      "QLabel#negoneHostClipTag { color:#2569D9;"
                      " background:#EAF3FF; border-radius:4px;"
                      " padding:0px 3px; font-size:9px; font-weight:600; }"
                      "QLabel#negoneHostClipboardPreview { color:#17181C;"
                      " font-size:11.5px; font-weight:500; }"
                      "QLabel#negoneHostClipBadgeText { color:#2569D9;"
                      " background:#EAF3FF; border-radius:7px;"
                      " font-size:10px; font-weight:600; }"
                      "QLabel#negoneHostClipBadgeImage { color:#B26A00;"
                      " background:#FFF3E0; border-radius:7px;"
                      " font-size:10px; font-weight:600; }"
                      "QLabel#negoneHostClipThumb { background:#EEF2F8;"
                      " border-radius:7px; }"
                      "QLabel#negoneHostMeta { color:#8A8D96; font-size:10px; }"
                      "QListWidget#negoneHostClipboardList { background:transparent;"
                      " border:none; outline:0; }"
                      "QListWidget#negoneHostClipboardList::item { border:none;"
                      " border-radius:8px; }"
                      "QListWidget#negoneHostClipboardList::item:hover {"
                      " background:rgba(0,0,0,0.045); }"
                      "QListWidget#negoneHostClipboardList::item:selected {"
                      " background:#EAF3FF; }"
                      "QFrame#negoneHostClipboardRow { background:transparent;"
                      " border:none; border-bottom:1px solid rgba(0,0,0,0.05); }"
                      "QListWidget#negoneHostClipboardList QScrollBar:vertical {"
                      " background:transparent; width:6px; margin:0; }"
                      "QListWidget#negoneHostClipboardList QScrollBar::handle:vertical {"
                      " background:rgba(0,0,0,0.18); border-radius:3px;"
                      " min-height:20px; }"
                      "QListWidget#negoneHostClipboardList QScrollBar::handle:vertical:hover {"
                      " background:rgba(0,0,0,0.30); }"
                      "QListWidget#negoneHostClipboardList QScrollBar::add-line:vertical,"
                      "QListWidget#negoneHostClipboardList QScrollBar::sub-line:vertical {"
                      " height:0; background:none; border:none; }"
                      "QListWidget#negoneHostClipboardList QScrollBar::add-page:vertical,"
                      "QListWidget#negoneHostClipboardList QScrollBar::sub-page:vertical {"
                      " background:none; }"
                      "QFrame#negoneHostClipboardPinMark { background:#3482FF;"
                      " border:none; border-radius:1px; }"
                      "QLabel#negoneHostClipboardEmpty { color:#8A8D96;"
                      " font-size:10.5px; }"
                      "QLabel#negoneResourceLabel { color:#5A5D66;"
                      " font-size:10px; font-weight:600; }"
                      "QLabel#negoneResourceValue { color:#17181C;"
                      " font-size:12px; font-weight:600; }"
                      "QLabel#negoneResourceNumberValue { color:#17181C;"
                      " font-size:15px; font-weight:600; }"
                      "QLabel#negoneResourceNetworkValue { color:#5A5D66;"
                      " font-size:9.5px; font-weight:500; }"
                      "QLabel#negoneResourceRingValue { color:#17181C;"
                      " font-size:11px; font-weight:600; }"
                      "QLabel#negoneResourceDetail { color:#8A8D96;"
                      " font-size:9.5px; }"
                      "QLabel#negoneResourceFooter { color:#8A8D96;"
                      " font-size:9.5px; }"
                      "QLineEdit#negoneWebSearchInput { background:#F1F3F7;"
                      " border:none; border-radius:8px; padding:4px 8px;"
                      " color:#17181C; font-size:11px;"
                      " selection-background-color:#DCEAFF; }"
                      "QToolButton#negoneWebSearchBrowser { background:transparent;"
                      " border:none; border-radius:7px; padding:2px; }"
                      "QToolButton#negoneWebSearchBrowser:hover {"
                      " background:rgba(0,0,0,0.06); }"
                      "QPushButton#negoneWebSearchGo { background:#EAF3FF;"
                      " color:#2569D9; border:none; border-radius:8px; padding:0;"
                      " font-size:11px; font-weight:600; }"
                      "QPushButton#negoneWebSearchGo:hover { background:#DCEAFF; }"
                      "QLabel#negoneWebSearchSection { color:#8A8D96; font-size:9.5px;"
                      " font-weight:600; }"
                      "QPushButton#negoneWebSearchClear { background:transparent;"
                      " color:#2569D9; border:none; padding:0 2px; font-size:9.5px;"
                      " font-weight:600; }"
                      "QPushButton#negoneWebSearchClear:hover { color:#1F54B0; }"
                      "QPushButton#negoneWebSearchRecentRow { background:transparent;"
                      " color:#5A5D66; border:none; text-align:left; padding:1px 4px;"
                      " font-size:10.5px; border-radius:6px; }"
                      "QPushButton#negoneWebSearchRecentRow:hover {"
                      " background:rgba(0,0,0,0.05); color:#17181C; }"
                      "QPushButton#negoneWebSearchSiteChip { background:#F1F3F7;"
                      " color:#5A5D66; border:none; border-radius:7px;"
                      " padding:2px 4px; font-size:10px; }"
                      "QPushButton#negoneWebSearchSiteChip:hover {"
                      " background:#EAF3FF; color:#2569D9; }"
                      "QLabel#negoneWebSearchEmpty { color:#8A8D96; font-size:10px; }"
                      "QLabel#negoneWebSearchHint { color:#8A8D96; font-size:9.5px; }"
                      "QToolButton#negoneBookmarkNav { background:transparent;"
                      " color:#8A8D96; border:none; border-radius:6px;"
                      " font-size:15px; font-weight:600; }"
                      "QToolButton#negoneBookmarkNav:hover {"
                      " background:rgba(0,0,0,0.06); color:#17181C; }"
                      "QToolButton#negoneBookmarkNav:disabled { color:#B9BDC7; }"
                      "QToolButton#negoneBookmarkSource { background:transparent;"
                      " color:#5A5D66; border:none; border-radius:7px;"
                      " padding:0; font-size:10px; }"
                      "QToolButton#negoneBookmarkSource:hover {"
                      " background:rgba(0,0,0,0.06); color:#17181C; }"
                      "QToolButton#negoneBookmarkViewToggle { background:transparent;"
                      " color:#7B7F89; border:none; border-radius:7px;"
                      " padding:0; font-size:9.5px; font-weight:600; }"
                      "QToolButton#negoneBookmarkViewToggle:hover {"
                      " background:rgba(0,0,0,0.06); color:#17181C; }"
                      "QLabel#negoneBookmarkCrumb { color:#9A9DA6;"
                      " font-size:10px; font-weight:600; }"
                      "QLineEdit#negoneBookmarkSearch { background:#F1F3F7;"
                      " border:none; border-radius:7px; padding:2px 7px;"
                      " color:#17181C; font-size:10px; }"
                      "QLineEdit#negoneBookmarkSearch:focus {"
                      " border:1px solid rgba(37,105,217,0.55);"
                      " padding:1px 6px; }"
                      "QLineEdit#negoneBookmarkSearch:disabled { color:#A9ACB4; }"
                      "QLineEdit#negoneBookmarkSearch QToolButton {"
                      " background:transparent; border:none; padding:0; margin:0; }"
                      "QListWidget#negoneBookmarkList { background:transparent;"
                      " border:none; outline:0; }"
                      "QListWidget#negoneBookmarkList::item { border:none;"
                      " background:transparent; }"
                      "QListWidget#negoneBookmarkList::item:selected {"
                      " background:#EAF3FF; }"
                      "QListWidget#negoneBookmarkList QScrollBar:vertical {"
                      " background:transparent; width:6px; margin:0; }"
                      "QListWidget#negoneBookmarkList QScrollBar::handle:vertical {"
                      " background:rgba(0,0,0,0.18); border-radius:3px;"
                      " min-height:20px; }"
                      "QListWidget#negoneBookmarkList QScrollBar::handle:vertical:hover {"
                      " background:rgba(0,0,0,0.30); }"
                      "QListWidget#negoneBookmarkList QScrollBar::add-line:vertical,"
                      "QListWidget#negoneBookmarkList QScrollBar::sub-line:vertical {"
                      " height:0; background:none; border:none; }"
                      "QListWidget#negoneBookmarkList QScrollBar::add-page:vertical,"
                      "QListWidget#negoneBookmarkList QScrollBar::sub-page:vertical {"
                      " background:none; }"
                      "QFrame#negoneBookmarkRow { background:transparent;"
                      " border:none; border-radius:7px; }"
                      "QFrame#negoneBookmarkRow:hover {"
                      " background:rgba(0,0,0,0.05); }"
                      "QLabel#negoneBookmarkChevron { color:#A2A6AE;"
                      " font-size:11px; font-weight:600; }"
                      "QLabel#negoneBookmarkTitle { color:#5A5D66;"
                      " font-size:11px; font-weight:500; }"
                      "QLabel#negoneBookmarkTitleStrong { color:#2B2D33;"
                      " font-size:11px; font-weight:600; }"
                      "QLabel#negoneBookmarkMeta { color:#8A8D96; font-size:9.5px; }"
                      "QLabel#negoneBookmarkBadge { color:#2569D9;"
                      " background:#EAF3FF; border-radius:6px;"
                      " padding:0 4px; font-size:9px; font-weight:600; }"
                      "QWidget#negoneBookmarkEmptyHost { background:transparent; }"
                      "QLabel#negoneBookmarkEmpty { color:#8A8D96;"
                      " font-size:10.5px; font-weight:500; }"
                      "QLabel#negoneBookmarkEmptyHint { color:#A9ACB4; font-size:9px; }"
                      "QPushButton#negoneMessageRow { background:transparent;"
                      " color:#5A5D66; border:none; text-align:left;"
                      " padding:2px 4px; font-size:11px; border-radius:6px; }"
                      "QPushButton#negoneMessageRow:hover {"
                      " background:rgba(0,0,0,0.05); color:#17181C; }"
                      "QPushButton#negoneCommandButton { background:#F1F3F7;"
                      " color:#5A5D66; border:none; border-radius:7px;"
                      " padding:3px 5px; font-size:10px; text-align:left; }"
                      "QPushButton#negoneCommandButton:hover {"
                      " background:#EAF3FF; color:#2569D9; }"
                      "QPushButton#negoneCommandButton:disabled { color:#A9ACB4;"
                      " background:#F6F7FA; }"
                      "QProgressBar#negoneTransferBar { background:#F1F3F7;"
                      " border:none; border-radius:3px; }"
                      "QProgressBar#negoneTransferBar::chunk { background:#3482FF;"
                      " border-radius:3px; }"
                      "QScrollArea#negoneHostScroll, QWidget#negoneHostRows {"
                      " background:transparent; border:none; }"
                      "QScrollArea#negoneHostScroll > QWidget > QWidget {"
                      " background:transparent; }");
}

QString content_qss(bool dark) {
    return dark ? QStringLiteral(
                      "QLabel#negoneWeatherCity { color:#9A9DA6; font-size:11px; }"
                      "QLabel#negoneWeatherCondition { color:#9CC3FF;"
                      " background:rgba(52,130,255,0.18); border-radius:7px;"
                      " padding:1px 7px; font-size:10px; font-weight:600; }"
                      "QLabel#negoneWeatherTemp { color:#ECEDF0; font-size:32px;"
                      " font-weight:600; }"
                      "QLabel#negoneWeatherDetail { color:#A8ACB6; font-size:10px; }"
                      "QLabel#negoneWeatherDate { color:#777B85; font-size:10px; }"
                      "QLabel#negoneWeatherDay { color:#C2C6CF; font-size:10px; }"
                      "QLabel#negoneWeatherRange { color:#ECEDF0; font-size:10px; }"
                      "QPushButton#negoneWeatherButton { background:transparent;"
                      " color:#8A8D96; border:none; border-radius:6px;"
                      " padding:2px 6px; font-size:10px; }"
                      "QPushButton#negoneWeatherButton:hover {"
                      " background:rgba(255,255,255,0.08); color:#ECEDF0; }"
                      "QLabel#negoneGithubTitle { color:#ECEDF0; font-size:12px;"
                      " font-weight:600; }"
                      "QLabel#negoneGithubYear { color:#9CC3FF;"
                      " background:rgba(52,130,255,0.18); border-radius:7px;"
                      " padding:1px 8px; font-size:10px; font-weight:600; }"
                      "QPushButton#negoneGithubButton { background:transparent;"
                      " color:#8A8D96; border:none; border-radius:6px;"
                      " padding:2px 6px; font-size:10px; }"
                      "QPushButton#negoneGithubButton:hover {"
                      " background:rgba(255,255,255,0.08); color:#ECEDF0; }"
                      "QPushButton#negoneGithubButton:disabled { color:#555A64; }"
                      "QPushButton#negoneGithubArrow { background:transparent;"
                      " color:#8A8D96; border:none; border-radius:6px;"
                      " padding:0px 6px; font-size:15px; font-weight:600;"
                      " min-width:14px; }"
                      "QPushButton#negoneGithubArrow:hover {"
                      " background:rgba(255,255,255,0.08); color:#ECEDF0; }"
                      "QPushButton#negoneGithubArrow:disabled { color:#555A64; }"
                      "QLabel#negonePhotoImage { background:rgba(255,255,255,0.05);"
                      " border-radius:10px; color:#8A8D96; font-size:11px; }"
                      "QLineEdit#negoneSearch { background:rgba(255,255,255,0.06);"
                      " border:none; border-radius:10px; padding:7px 10px;"
                      " color:#ECEDF0; font-size:12px; }"
                      "QFrame#negoneSearchPopup { background:rgba(23,24,28,246);"
                      " border:1px solid rgba(255,255,255,0.1);"
                      " border-radius:10px; }"
                      "QListWidget#negoneSearchList { background:transparent;"
                      " border:none; color:#C2C6CF; font-size:11px; }"
                      "QListWidget#negoneSearchList::item { padding:5px 8px;"
                      " border-radius:6px; }"
                      "QListWidget#negoneSearchList::item:selected {"
                      " background:rgba(52,130,255,0.22); color:#ECEDF0; }")
                : QStringLiteral(
                      "QLabel#negoneWeatherCity { color:#5A5D66; font-size:11px; }"
                      "QLabel#negoneWeatherCondition { color:#2569D9;"
                      " background:#EAF3FF; border-radius:7px;"
                      " padding:1px 7px; font-size:10px; font-weight:600; }"
                      "QLabel#negoneWeatherTemp { color:#17181C; font-size:32px;"
                      " font-weight:600; }"
                      "QLabel#negoneWeatherDetail { color:#5A5D66; font-size:10px; }"
                      "QLabel#negoneWeatherDate { color:#8A8D96; font-size:10px; }"
                      "QLabel#negoneWeatherDay { color:#5A5D66; font-size:10px; }"
                      "QLabel#negoneWeatherRange { color:#17181C; font-size:10px; }"
                      "QPushButton#negoneWeatherButton { background:transparent;"
                      " color:#8A8D96; border:none; border-radius:6px;"
                      " padding:2px 6px; font-size:10px; }"
                      "QPushButton#negoneWeatherButton:hover {"
                      " background:rgba(0,0,0,0.05); color:#17181C; }"
                      "QLabel#negoneGithubTitle { color:#17181C; font-size:12px;"
                      " font-weight:600; }"
                      "QLabel#negoneGithubYear { color:#2569D9;"
                      " background:#EAF3FF; border-radius:7px;"
                      " padding:1px 8px; font-size:10px; font-weight:600; }"
                      "QPushButton#negoneGithubButton { background:transparent;"
                      " color:#8A8D96; border:none; border-radius:6px;"
                      " padding:2px 6px; font-size:10px; }"
                      "QPushButton#negoneGithubButton:hover {"
                      " background:rgba(0,0,0,0.05); color:#17181C; }"
                      "QPushButton#negoneGithubButton:disabled { color:#B9BDC7; }"
                      "QPushButton#negoneGithubArrow { background:transparent;"
                      " color:#8A8D96; border:none; border-radius:6px;"
                      " padding:0px 6px; font-size:15px; font-weight:600;"
                      " min-width:14px; }"
                      "QPushButton#negoneGithubArrow:hover {"
                      " background:rgba(0,0,0,0.05); color:#17181C; }"
                      "QPushButton#negoneGithubArrow:disabled { color:#B9BDC7; }"
                      "QLabel#negonePhotoImage { background:#F1F3F7;"
                      " border-radius:10px; color:#8A8D96; font-size:11px; }"
                      "QLineEdit#negoneSearch { background:#F1F3F7; border:none;"
                      " border-radius:10px; padding:7px 10px; color:#17181C;"
                      " font-size:12px; }"
                      "QFrame#negoneSearchPopup { background:#FFFFFF;"
                      " border:1px solid #E7E9EE; border-radius:10px; }"
                      "QListWidget#negoneSearchList { background:transparent;"
                      " border:none; color:#5A5D66; font-size:11px; }"
                      "QListWidget#negoneSearchList::item { padding:5px 8px;"
                      " border-radius:6px; }"
                      "QListWidget#negoneSearchList::item:selected {"
                      " background:#EAF3FF; color:#2569D9; }");
}

QImage blurred_image(const QImage& source, int radius) {
    if (source.isNull() || radius <= 0) return source;
    constexpr int kDownscale = 4;
    const int small_width = std::max(1, source.width() / kDownscale);
    const int small_height = std::max(1, source.height() / kDownscale);
    QImage small_image = source.scaled(small_width, small_height,
                                 Qt::IgnoreAspectRatio, Qt::FastTransformation);
    small_image = small_image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const int r = std::max(1, radius / kDownscale);
    const int window = r * 2 + 1;
    const int width = small_image.width();
    const int height = small_image.height();
    QImage horizontal(width, height, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < height; ++y) {
        const QRgb* src = reinterpret_cast<const QRgb*>(small_image.constScanLine(y));
        QRgb* dst = reinterpret_cast<QRgb*>(horizontal.scanLine(y));
        int a = 0;
        int rr = 0;
        int gg = 0;
        int bb = 0;
        for (int i = -r; i <= r; ++i) {
            const QRgb pixel = src[std::clamp(i, 0, width - 1)];
            a += qAlpha(pixel);
            rr += qRed(pixel);
            gg += qGreen(pixel);
            bb += qBlue(pixel);
        }
        for (int x = 0; x < width; ++x) {
            dst[x] = qRgba(rr / window, gg / window, bb / window, a / window);
            const QRgb add = src[std::clamp(x + r + 1, 0, width - 1)];
            const QRgb sub = src[std::clamp(x - r, 0, width - 1)];
            a += qAlpha(add) - qAlpha(sub);
            rr += qRed(add) - qRed(sub);
            gg += qGreen(add) - qGreen(sub);
            bb += qBlue(add) - qBlue(sub);
        }
    }
    QImage result(width, height, QImage::Format_ARGB32_Premultiplied);
    for (int x = 0; x < width; ++x) {
        int a = 0;
        int rr = 0;
        int gg = 0;
        int bb = 0;
        for (int i = -r; i <= r; ++i) {
            const QRgb pixel = reinterpret_cast<const QRgb*>(
                horizontal.constScanLine(std::clamp(i, 0, height - 1)))[x];
            a += qAlpha(pixel);
            rr += qRed(pixel);
            gg += qGreen(pixel);
            bb += qBlue(pixel);
        }
        for (int y = 0; y < height; ++y) {
            reinterpret_cast<QRgb*>(result.scanLine(y))[x] =
                qRgba(rr / window, gg / window, bb / window, a / window);
            const QRgb add = reinterpret_cast<const QRgb*>(
                horizontal.constScanLine(std::clamp(y + r + 1, 0, height - 1)))[x];
            const QRgb sub = reinterpret_cast<const QRgb*>(
                horizontal.constScanLine(std::clamp(y - r, 0, height - 1)))[x];
            a += qAlpha(add) - qAlpha(sub);
            rr += qRed(add) - qRed(sub);
            gg += qGreen(add) - qGreen(sub);
            bb += qBlue(add) - qBlue(sub);
        }
    }
    return result.scaled(source.size(), Qt::IgnoreAspectRatio,
                         Qt::SmoothTransformation);
}

QPainterPath panel_path(const QRectF& rect, const QString& edge) {
    const qreal radius = kRadius;
    QPainterPath path;
    if (edge == QStringLiteral("right")) {
        // Dock on the right: round the left corners.
        path.moveTo(rect.topRight());
        path.lineTo(rect.topLeft() + QPointF(radius, 0));
        path.quadTo(rect.topLeft(), rect.topLeft() + QPointF(0, radius));
        path.lineTo(rect.bottomLeft() - QPointF(0, radius));
        path.quadTo(rect.bottomLeft(), rect.bottomLeft() + QPointF(radius, 0));
        path.lineTo(rect.bottomRight());
    } else {
        // Dock on the left: round the right corners.
        path.moveTo(rect.topLeft());
        path.lineTo(rect.topRight() - QPointF(radius, 0));
        path.quadTo(rect.topRight(), rect.topRight() + QPointF(0, radius));
        path.lineTo(rect.bottomRight() - QPointF(0, radius));
        path.quadTo(rect.bottomRight(), rect.bottomRight() - QPointF(radius, 0));
        path.lineTo(rect.bottomLeft());
    }
    path.closeSubpath();
    return path;
}

}  // namespace

PanelWindow::PanelWindow(NegoneLayoutStore* layout,
                         fennec::addon::IHostServices* services, WidgetRegistry* widgets,
                         QWidget* parent)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint),
      layout_(layout),
      services_(services),
      registry_(widgets) {
    setObjectName(QStringLiteral("negonePanel"));
    setAccessibleName(QStringLiteral("负一屏"));
    setWindowTitle(QStringLiteral("负一屏"));
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_ShowWithoutActivating, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);

    animation_ = new QPropertyAnimation(this, "pos", this);
    animation_->setEasingCurve(QEasingCurve::OutCubic);
    animation_->setDuration(kAnimationMs);

    clock_timer_ = new QTimer(this);
    clock_timer_->setInterval(1000);
    connect(clock_timer_, &QTimer::timeout, this, &PanelWindow::updateClock);

    toast_timer_ = new QTimer(this);
    toast_timer_->setSingleShot(true);
    toast_timer_->setInterval(2200);
    connect(toast_timer_, &QTimer::timeout, this, [this]() {
        if (toast_ != nullptr) toast_->hide();
    });

    visibility_timer_ = new QTimer(this);
    visibility_timer_->setInterval(150);
    connect(visibility_timer_, &QTimer::timeout, this, [this]() {
        if (QApplication::activeModalWidget() != nullptr) return;
        if (!isVisible() || pinned_ || auto_hide_suppressed_ ||
            (!preview_ && !edge_opened_)) {
            outside_since_ms_ = -1;
            return;
        }
        if (geometry().contains(QCursor::pos())) {
            outside_since_ms_ = -1;
            return;
        }
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (outside_since_ms_ < 0) {
            outside_since_ms_ = now;
            return;
        }
        if ((preview_ || edge_opened_) && hide_on_leave_ &&
            now - outside_since_ms_ >= kHideGraceMs) {
            hidePanel(false);
        }
    });

    buildUi();
    rebuild_pages();
    applyTheme();
    updateClock();
}

PanelWindow::~PanelWindow() {
    setEventFilterEnabled(false);
}

void PanelWindow::buildUi() {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 26, 20, 16);
    layout->setSpacing(12);

    auto* header = new QHBoxLayout();
    header->setSpacing(12);
    auto* clock_column = new QVBoxLayout();
    clock_column->setSpacing(0);
    time_label_ = new QLabel(this);
    time_label_->setObjectName(QStringLiteral("negoneTime"));
    time_label_->setAccessibleName(QStringLiteral("当前时间"));
    clock_column->addWidget(time_label_);
    date_label_ = new QLabel(this);
    date_label_->setObjectName(QStringLiteral("negoneDate"));
    date_label_->setAccessibleName(QStringLiteral("当前日期"));
    clock_column->addWidget(date_label_);
    header->addLayout(clock_column, 1);

    auto* buttons = new QHBoxLayout();
    buttons->setSpacing(4);
    settings_button_ = make_header_button(QStringLiteral("设置"),
                                          QStringLiteral("negoneSettingsButton"), this,
                                          QStringLiteral("负一屏设置"));
    pin_button_ = make_header_button(QStringLiteral("固定"),
                                     QStringLiteral("negonePinButton"), this,
                                     QStringLiteral("固定负一屏"));
    pin_button_->setCheckable(true);
    close_button_ = make_header_button(QStringLiteral("关闭"),
                                       QStringLiteral("negoneCloseButton"), this,
                                       QStringLiteral("关闭负一屏"));
    buttons->addWidget(settings_button_);
    buttons->addWidget(pin_button_);
    buttons->addWidget(close_button_);
    header->addLayout(buttons);
    layout->addLayout(header);

    search_ = new QLineEdit(this);
    search_->setObjectName(QStringLiteral("negoneSearch"));
    search_->setAccessibleName(QStringLiteral("搜索快捷方式、指令与组件"));
    search_->setPlaceholderText(QStringLiteral("搜索快捷方式、指令与组件"));
    search_->setClearButtonEnabled(true);
    search_->installEventFilter(this);
    layout->addWidget(search_);

    search_popup_ = new QFrame(this);
    search_popup_->setObjectName(QStringLiteral("negoneSearchPopup"));
    auto* popup_layout = new QVBoxLayout(search_popup_);
    popup_layout->setContentsMargins(4, 4, 4, 4);
    popup_layout->setSpacing(0);
    search_list_ = new QListWidget(search_popup_);
    search_list_->setObjectName(QStringLiteral("negoneSearchList"));
    search_list_->setAccessibleName(QStringLiteral("搜索结果"));
    search_list_->setFrameShape(QFrame::NoFrame);
    search_list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    popup_layout->addWidget(search_list_);
    search_popup_->hide();
    connect(search_, &QLineEdit::textChanged, this,
            [this](const QString& text) { update_search(text); });
    connect(search_, &QLineEdit::returnPressed, this,
            [this]() { activate_search_item(); });
    connect(search_list_, &QListWidget::itemClicked, this,
            [this](QListWidgetItem*) { activate_search_item(); });

    page_stack_ = new QStackedWidget(this);
    page_stack_->setObjectName(QStringLiteral("negonePageStack"));
    layout->addWidget(page_stack_, 1);

    auto* footer_bar = new QWidget(this);
    footer_bar->setObjectName(QStringLiteral("negoneFooterBar"));
    auto* footer = new QHBoxLayout(footer_bar);
    footer->setContentsMargins(0, 4, 0, 0);
    footer->setSpacing(2);
    dots_layout_ = new QHBoxLayout();
    dots_layout_->setContentsMargins(0, 0, 0, 0);
    dots_layout_->setSpacing(4);
    footer->addLayout(dots_layout_);
    footer->addStretch(1);
    delete_hint_ = new QLabel(QStringLiteral("拖动磁贴到此处删除"), footer_bar);
    delete_hint_->setObjectName(QStringLiteral("delete-hint"));
    delete_hint_->setAccessibleName(QStringLiteral("拖动磁贴到此处删除"));
    delete_hint_->setAlignment(Qt::AlignCenter);
    delete_hint_->setFixedSize(200, 22);
    delete_hint_->setVisible(false);
    footer->addWidget(delete_hint_);

    add_widget_button_ = make_footer_button(QStringLiteral("＋组件"),
                                            QStringLiteral("negoneAddWidgetButton"),
                                            QStringLiteral("添加组件"), footer_bar);
    add_page_button_ = make_footer_button(QStringLiteral("＋页"),
                                          QStringLiteral("negoneAddPageButton"),
                                          QStringLiteral("添加页面"), footer_bar);
    remove_page_button_ = make_footer_button(QStringLiteral("－页"),
                                             QStringLiteral("negoneRemovePageButton"),
                                             QStringLiteral("删除当前页面"), footer_bar);
    footer->addWidget(add_widget_button_);
    footer->addWidget(add_page_button_);
    footer->addWidget(remove_page_button_);
    layout->addWidget(footer_bar);

    connect(settings_button_, &QPushButton::clicked, this, [this]() {
        if (settings_callback_) settings_callback_();
    });
    connect(pin_button_, &QPushButton::clicked, this, [this](bool checked) {
        setPinned(checked);
    });
    connect(close_button_, &QPushButton::clicked, this, [this]() { hidePanel(true); });
    connect(add_widget_button_, &QPushButton::clicked, this,
            [this]() { open_gallery(); });
    connect(add_page_button_, &QPushButton::clicked, this, [this]() {
        if (layout_ == nullptr || !layout_->data().add_page()) {
            show_toast(QStringLiteral("最多只能有 3 页"));
            return;
        }
        save_layout();
        const int new_page = static_cast<int>(layout_->data().pages.size()) - 1;
        rebuild_pages();
        set_page(new_page);
    });
    connect(remove_page_button_, &QPushButton::clicked, this, [this]() {
        if (layout_ == nullptr || layout_->data().pages.size() <= 1) return;
        if (QMessageBox::question(this, QStringLiteral("删除页面"),
                                  QStringLiteral("删除当前页及其中所有组件？"),
                                  QMessageBox::Yes | QMessageBox::No,
                                  QMessageBox::No) != QMessageBox::Yes) {
            return;
        }
        const int page = current_page();
        layout_->data().remove_page(page);
        save_layout();
        rebuild_pages();
    });
    update_footer_buttons();
}

void PanelWindow::rebuild_pages() {
    if (page_stack_ == nullptr) return;
    while (page_stack_->count() > 0) {
        QWidget* page = page_stack_->widget(0);
        page_stack_->removeWidget(page);
        page->deleteLater();
    }
    pages_.clear();
    if (layout_ == nullptr || layout_->data().pages.isEmpty()) {
        update_dots();
        return;
    }

    WidgetEnvironment environment;
    environment.services = services_;
    environment.favicons = fennec::addon::favicon_service(services_);
    environment.widgets = registry_;
    environment.dark = dark_;
    environment.site_icons_enabled = site_icons_enabled_;
    environment.toast = [this](const QString& text) { show_toast(text); };
    for (int i = 0; i < layout_->data().pages.size(); ++i) {
        auto* page = new GridPage(
            &layout_->data(), i, environment, [this]() { save_layout(); },
            [this](int delta) { set_page(current_page() + delta); },
            [this]() {
                QTimer::singleShot(0, this, [this]() { rebuild_pages(); });
            },
            page_stack_);
        page_stack_->addWidget(page);
        page->rebuild();
        pages_.push_back(page);
    }
    const int active = std::clamp(layout_->data().active_page, 0,
                                  static_cast<int>(pages_.size()) - 1);
    page_stack_->setCurrentIndex(active);
    update_dots();
    update_footer_buttons();
}

void PanelWindow::update_dots() {
    if (dots_layout_ == nullptr) return;
    while (QLayoutItem* item = dots_layout_->takeAt(0)) {
        if (QWidget* widget = item->widget()) widget->deleteLater();
        delete item;
    }
    if (layout_ == nullptr) return;
    const int active = current_page();
    for (int i = 0; i < layout_->data().pages.size(); ++i) {
        auto* dot = new QPushButton(i == active ? QStringLiteral("●")
                                                : QStringLiteral("○"),
                                    this);
        dot->setObjectName(QStringLiteral("negonePageDot"));
        dot->setAccessibleName(QStringLiteral("第 %1 页").arg(i + 1));
        dot->setCursor(Qt::PointingHandCursor);
        dot->setFlat(true);
        dot->setStyleSheet(i == active ? QStringLiteral("color:#3482FF;")
                                       : QStringLiteral("color:#8A8D96;"));
        dot->setFixedSize(20, 20);
        connect(dot, &QPushButton::clicked, this, [this, i]() { set_page(i); });
        dots_layout_->addWidget(dot);
    }
}

void PanelWindow::change_page_by(int delta) {
    if (delta == 0 || page_stack_ == nullptr || layout_ == nullptr) return;
    set_page(current_page() + delta);
}

void PanelWindow::set_page(int index) {
    if (page_stack_ == nullptr || layout_ == nullptr) return;
    const int count = static_cast<int>(layout_->data().pages.size());
    if (count <= 0) return;
    const int page = std::clamp(index, 0, count - 1);
    page_stack_->setCurrentIndex(page);
    layout_->data().active_page = page;
    save_layout();
    update_dots();
    hide_search();
}

int PanelWindow::current_page() const {
    if (page_stack_ == nullptr) return 0;
    return std::max(0, page_stack_->currentIndex());
}

void PanelWindow::update_footer_buttons() {
    if (add_widget_button_ != nullptr) {
        add_widget_button_->setVisible(true);
        add_widget_button_->setEnabled(true);
    }
    if (add_page_button_ != nullptr) {
        add_page_button_->setVisible(true);
        add_page_button_->setEnabled(layout_ != nullptr &&
                                     layout_->data().pages.size() < NegoneLayout::kMaxPages);
    }
    if (remove_page_button_ != nullptr) {
        remove_page_button_->setVisible(true);
        remove_page_button_->setEnabled(layout_ != nullptr &&
                                        layout_->data().pages.size() > 1);
    }
}

void PanelWindow::open_gallery() {
    hide_search();
    setAutoHideSuppressed(true);
    WidgetGalleryDialog dialog(
        registry_ != nullptr ? registry_->all() : QVector<WidgetDescriptor>{},
        [this](const WidgetDescriptor& info, const QJsonObject& config) {
            add_widget(info, config);
        },
        styleSheet(), this, manage_widgets_);
    dialog.resize(560, 620);
    const QScreen* target = current_screen_ != nullptr ? current_screen_
                                                       : QGuiApplication::primaryScreen();
    if (target != nullptr) {
        const QRect available = target->availableGeometry();
        QPoint anchor = mapToGlobal(QPoint(width() + 16, 96));
        anchor.setX(std::clamp(anchor.x(), available.left() + 8,
                               std::max(available.left() + 8,
                                        available.right() - dialog.width() - 8)));
        anchor.setY(std::clamp(anchor.y(), available.top() + 8,
                               std::max(available.top() + 8,
                                        available.bottom() - dialog.height() - 8)));
        dialog.move(anchor);
    }
    dialog.exec();
    setAutoHideSuppressed(false);
}

void PanelWindow::add_widget(const WidgetDescriptor& info, const QJsonObject& config) {
    if (layout_ == nullptr) return;
    const int w = info.default_size.width();
    const int h = info.default_size.height();
    int page = current_page();
    int x = 0;
    int y = 0;
    if (!layout_->data().find_slot_any_page(page, w, h, &page, &x, &y)) {
        if (layout_->data().pages.size() < NegoneLayout::kMaxPages) {
            layout_->data().add_page();
            page = static_cast<int>(layout_->data().pages.size()) - 1;
            if (!layout_->data().find_slot(page, w, h, &x, &y)) {
                show_toast(QStringLiteral("没有可用空位"));
                return;
            }
        } else {
            show_toast(QStringLiteral("页面已满，请先移除组件或删除一页"));
            return;
        }
    }
    QString id;
    if (!layout_->data().add_item(page, info.type, w, h, config, &id)) {
        show_toast(QStringLiteral("添加失败：没有可用空位"));
        return;
    }
    save_layout();
    rebuild_pages();
    set_page(page);
    show_toast(QStringLiteral("已添加「%1」").arg(info.title));
}

void PanelWindow::save_layout() {
    if (layout_ == nullptr) return;
    QString error;
    if (!layout_->save(&error) && !error.isEmpty()) {
        show_toast(QStringLiteral("保存布局失败：%1").arg(error));
    }
}

void PanelWindow::show_toast(const QString& text) {
    if (toast_ == nullptr) {
        toast_ = new QLabel(this);
        toast_->setObjectName(QStringLiteral("negoneToast"));
        toast_->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        toast_->setAlignment(Qt::AlignCenter);
        toast_->setWordWrap(true);
    }
    toast_->setText(text);
    toast_->setMaximumWidth(std::max(180, width() - 48));
    toast_->adjustSize();
    position_toast();
    toast_->show();
    toast_->raise();
    toast_timer_->start();
}

void PanelWindow::position_toast() {
    if (toast_ == nullptr || !toast_->isVisible()) return;
    toast_->adjustSize();
    const int x = (width() - toast_->width()) / 2;
    const int y = height() - toast_->height() - 64;
    toast_->move(std::max(0, x), std::max(0, y));
}

void PanelWindow::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    position_toast();
    position_search_popup();
}

void PanelWindow::update_search(const QString& query) {
    if (search_list_ == nullptr || search_popup_ == nullptr) return;
    search_list_->clear();
    const QString needle = query.trimmed();
    if (needle.isEmpty()) {
        hide_search();
        return;
    }

    auto add_item = [this](int kind, const QString& title, const QString& payload,
                           const QJsonObject& args) {
        auto* item = new QListWidgetItem(title, search_list_);
        item->setData(Qt::UserRole, kind);
        item->setData(Qt::UserRole + 1, payload);
        item->setData(Qt::UserRole + 2,
                      QString::fromUtf8(QJsonDocument(args).toJson(QJsonDocument::Compact)));
    };

    if (layout_ != nullptr) {
        for (int page = 0; page < layout_->data().pages.size(); ++page) {
            for (const auto& widget : layout_->data().pages.at(page).items) {
                if (widget.type != QStringLiteral("shortcut")) continue;
                const QString path =
                    widget.config.value(QStringLiteral("path")).toString();
                if (path.isEmpty()) continue;
                QString text = widget.config.value(QStringLiteral("label")).toString();
                if (text.isEmpty()) text = QFileInfo(path).completeBaseName();
                if (!text.contains(needle, Qt::CaseInsensitive) &&
                    !path.contains(needle, Qt::CaseInsensitive)) {
                    continue;
                }
                add_item(0, QStringLiteral("快捷方式 · %1 · 第 %2 页")
                                .arg(text)
                                .arg(page + 1),
                         path, {});
            }
        }
    }

    if (services_ != nullptr) {
        const auto commands = services_->query(QStringLiteral("commands.list"));
        if (commands.value(QStringLiteral("ok")).toBool()) {
            for (const auto& value :
                 commands.value(QStringLiteral("commands")).toArray()) {
                const auto command = value.toObject();
                const QString title = command.value(QStringLiteral("title")).toString();
                if (!title.contains(needle, Qt::CaseInsensitive)) continue;
                add_item(1, QStringLiteral("指令 · %1").arg(title),
                         command.value(QStringLiteral("id")).toString(),
                         command.value(QStringLiteral("args")).toObject());
            }
        }
    }

    if (registry_ != nullptr) {
        for (const auto& info : registry_->all()) {
            if (!info.title.contains(needle, Qt::CaseInsensitive) &&
                !info.description.contains(needle, Qt::CaseInsensitive)) {
                continue;
            }
            add_item(2, QStringLiteral("组件 · %1").arg(info.title), info.type, {});
        }
    }

    if (search_list_->count() == 0) {
        auto* empty = new QListWidgetItem(QStringLiteral("没有匹配项"), search_list_);
        empty->setFlags(Qt::NoItemFlags);
    }
    search_list_->setCurrentRow(0);
    search_popup_->show();
    search_popup_->raise();
    position_search_popup();
}

void PanelWindow::activate_search_item() {
    if (search_list_ == nullptr) return;
    auto* item = search_list_->currentItem();
    if (item == nullptr || !(item->flags() & Qt::ItemIsEnabled)) return;
    const int kind = item->data(Qt::UserRole).toInt();
    const QString payload = item->data(Qt::UserRole + 1).toString();
    const QJsonObject args = QJsonDocument::fromJson(
                                 item->data(Qt::UserRole + 2).toString().toUtf8())
                                 .object();
    hide_search();
    if (search_ != nullptr) search_->clear();
    if (kind == 0) {
        const auto result = ShellExecuteW(
            nullptr, L"open", reinterpret_cast<LPCWSTR>(payload.utf16()), nullptr,
            nullptr, SW_SHOWNORMAL);
        if (reinterpret_cast<qintptr>(result) <= 32) {
            show_toast(QStringLiteral("无法打开快捷方式"));
        }
        return;
    }
    if (kind == 1) {
        if (services_ == nullptr) return;
        const auto result = services_->invoke(payload, args);
        if (!result.value(QStringLiteral("ok")).toBool()) {
            show_toast(result.value(QStringLiteral("error")).toString());
        }
        return;
    }
    if (kind == 2) {
        if (registry_ == nullptr) return;
        const auto* info = registry_->find(payload);
        if (info == nullptr) return;
        if (payload == QStringLiteral("shortcut")) {
            open_gallery();
        } else {
            add_widget(*info, {});
        }
    }
}

void PanelWindow::hide_search() {
    if (search_popup_ != nullptr) search_popup_->hide();
    if (search_list_ != nullptr) search_list_->clear();
}

void PanelWindow::position_search_popup() {
    if (search_ == nullptr || search_popup_ == nullptr || !search_popup_->isVisible()) {
        return;
    }
    const int rows = std::max(1, static_cast<int>(search_list_->count()));
    const int popup_height = std::min(280, rows * 28 + 10);
    const int y = search_->y() + search_->height() + 4;
    const int max_height = std::max(40, height() - y - 12);
    search_popup_->setGeometry(search_->x(), y, search_->width(),
                               std::min(popup_height, max_height));
}

void PanelWindow::setDark(bool dark) {
    if (dark_ == dark) return;
    dark_ = dark;
    for (auto* page : pages_) page->set_dark(dark);
    applyTheme();
    update();
}

int PanelWindow::setPanelWidth(int width) {
    if (layout_ == nullptr) {
        width_ = std::clamp(width, NegoneLayout::kMinPanelWidth,
                            NegoneLayout::kMaxPanelWidth);
        return width_;
    }
    auto& layout_data = layout_->data();
    const int min_width =
        NegoneLayout::minimum_width_for_columns(layout_data.required_columns());
    width_ = std::clamp(width, min_width, NegoneLayout::kMaxPanelWidth);
    const int target_columns = NegoneLayout::columns_for_width(width_);
    if (layout_data.columns != target_columns) {
        layout_data.columns = target_columns;
        save_layout();
        rebuild_pages();
    }
    if (isVisible() && current_screen_ != nullptr) {
        const QRect target = targetGeometry(current_screen_);
        resize(target.size());
        move(target.topLeft());
    }
    return width_;
}

int PanelWindow::minimumWidth() const {
    if (layout_ == nullptr) return NegoneLayout::kMinPanelWidth;
    return NegoneLayout::minimum_width_for_columns(
        layout_->data().required_columns());
}

void PanelWindow::setBackground(const QString& path, const QString& fit, int dim,
                                 int blur) {
    const QString normalized_fit =
        fit == QStringLiteral("contain") || fit == QStringLiteral("stretch")
            ? fit
            : QStringLiteral("cover");
    const int normalized_dim = std::clamp(dim, 0, 80);
    const int normalized_blur = std::clamp(blur, 0, 30);
    const bool path_changed = path != background_path_;
    const bool fit_changed = normalized_fit != background_fit_;
    const bool dim_changed = normalized_dim != background_dim_;
    const bool blur_changed = normalized_blur != background_blur_;
    background_path_ = path;
    background_fit_ = normalized_fit;
    background_dim_ = normalized_dim;
    background_blur_ = normalized_blur;
    if (path_changed) {
        background_image_ = QImage();
        if (!background_path_.isEmpty()) {
            QImageReader reader(background_path_);
            reader.setAutoTransform(true);
            const QSize source = reader.size();
            const QSize cap(2048, 2048);
            if (source.isValid() &&
                (source.width() > cap.width() || source.height() > cap.height())) {
                reader.setScaledSize(source.scaled(cap, Qt::KeepAspectRatio));
            }
            background_image_ = reader.read();
        }
    }
    if (path_changed || fit_changed || blur_changed) {
        background_scaled_ = QPixmap();
        background_scaled_size_ = QSize();
    }
    if (path_changed || fit_changed || dim_changed || blur_changed) update();
}

void PanelWindow::setBackgroundEdgeFade(int opacity) {
    const int normalized = std::clamp(opacity, 0, 100);
    if (normalized == background_edge_fade_) return;
    background_edge_fade_ = normalized;
    update();
}

void PanelWindow::setTileGlass(bool enabled, int opacity) {
    const int normalized = std::clamp(opacity, 20, 100);
    if (enabled == tile_glass_ && normalized == tile_glass_opacity_) return;
    tile_glass_ = enabled;
    tile_glass_opacity_ = normalized;
    applyTheme();
}

void PanelWindow::setSiteIconsEnabled(bool enabled) {
    if (enabled == site_icons_enabled_) return;
    site_icons_enabled_ = enabled;
    rebuild_pages();
}

QPixmap PanelWindow::backgroundPixmap(const QSize& size) {
    if (background_image_.isNull() || size.isEmpty()) return QPixmap();
    const qreal dpr = devicePixelRatioF();
    const QSize pixel_size(qRound(size.width() * dpr), qRound(size.height() * dpr));
    if (background_scaled_size_ == pixel_size &&
        qFuzzyCompare(background_scaled_dpr_, dpr)) {
        return background_scaled_;
    }
    QImage scaled;
    if (background_fit_ == QStringLiteral("contain")) {
        QImage fitted = background_image_.scaled(pixel_size, Qt::KeepAspectRatio,
                                                 Qt::SmoothTransformation);
        if (background_blur_ > 0) fitted = blurred_image(fitted, background_blur_);
        scaled = QImage(pixel_size, QImage::Format_ARGB32_Premultiplied);
        scaled.fill(Qt::transparent);
        {
            QPainter canvas_painter(&scaled);
            canvas_painter.drawImage((pixel_size.width() - fitted.width()) / 2,
                                     (pixel_size.height() - fitted.height()) / 2,
                                     fitted);
        }
    } else if (background_fit_ == QStringLiteral("stretch")) {
        scaled = background_image_.scaled(pixel_size, Qt::IgnoreAspectRatio,
                                          Qt::SmoothTransformation);
        if (background_blur_ > 0) scaled = blurred_image(scaled, background_blur_);
    } else {
        scaled = background_image_.scaled(pixel_size, Qt::KeepAspectRatioByExpanding,
                                          Qt::SmoothTransformation);
        scaled = scaled.copy((scaled.width() - pixel_size.width()) / 2,
                             (scaled.height() - pixel_size.height()) / 2,
                             pixel_size.width(), pixel_size.height());
        if (background_blur_ > 0) scaled = blurred_image(scaled, background_blur_);
    }
    background_scaled_ = QPixmap::fromImage(scaled);
    background_scaled_.setDevicePixelRatio(dpr);
    background_scaled_size_ = pixel_size;
    background_scaled_dpr_ = dpr;
    return background_scaled_;
}

void PanelWindow::setEdge(const QString& edge) {
    edge_ = edge == QStringLiteral("right") ? QStringLiteral("right")
                                            : QStringLiteral("left");
    if (isVisible() && current_screen_ != nullptr) {
        const QRect target = targetGeometry(current_screen_);
        resize(target.size());
        move(target.topLeft());
    }
    update();
}

void PanelWindow::setBehavior(bool preview_without_focus, bool hide_on_leave,
                              bool hide_on_focus_loss, bool animations) {
    preview_without_focus_ = preview_without_focus;
    hide_on_leave_ = hide_on_leave;
    hide_on_focus_loss_ = hide_on_focus_loss;
    animations_ = animations;
}

void PanelWindow::setManageWidgetsCallback(std::function<void()> callback) {
    manage_widgets_ = std::move(callback);
}

void PanelWindow::refreshWidgets() { rebuild_pages(); }

void PanelWindow::setSettingsCallback(std::function<void()> callback) {
    settings_callback_ = std::move(callback);
}

void PanelWindow::setAutoHideSuppressed(bool suppressed) {
    auto_hide_suppressed_ = suppressed;
    if (suppressed) outside_since_ms_ = -1;
}

void PanelWindow::setPinned(bool pinned) {
    pinned_ = pinned;
    updatePinButton();
}

void PanelWindow::updatePinButton() {
    if (pin_button_ == nullptr) return;
    const QSignalBlocker blocker(pin_button_);
    pin_button_->setChecked(pinned_);
    pin_button_->setText(pinned_ ? QStringLiteral("已固定") : QStringLiteral("固定"));
    pin_button_->setAccessibleName(pinned_ ? QStringLiteral("取消固定负一屏")
                                           : QStringLiteral("固定负一屏"));
}

void PanelWindow::updateClock() {
    if (time_label_ != nullptr) {
        time_label_->setText(QTime::currentTime().toString(QStringLiteral("HH:mm")));
    }
    if (date_label_ != nullptr) {
        date_label_->setText(QLocale(QLocale::Chinese)
                                 .toString(QDate::currentDate(),
                                           QStringLiteral("M月d日 dddd")));
    }
}

void PanelWindow::applyTheme() {
    setProperty("negoneDark", dark_);
    QString qss = (dark_ ? QStringLiteral(
                                   "QWidget#negonePanel { background: transparent; }"
                                   "QLabel#negoneTime { color:#ECEDF0; font-size:34px;"
                                   " font-weight:600; }"
                                   "QLabel#negoneDate { color:#9A9DA6; font-size:13px; }"
                                   "QPushButton#negoneSettingsButton,"
                                   "QPushButton#negonePinButton,"
                                   "QPushButton#negoneCloseButton { color:#A8ACB6;"
                                   " background:transparent; border:none; padding:4px 8px;"
                                   " border-radius:8px; font-size:11px; }"
                                   "QPushButton#negoneSettingsButton:hover,"
                                   "QPushButton#negonePinButton:hover,"
                                   "QPushButton#negoneCloseButton:hover {"
                                   " background:rgba(255,255,255,0.08); color:#ECEDF0; }"
                                   "QPushButton#negonePinButton:checked {"
                                   " background:rgba(52,130,255,0.26); color:#DCEAFF; }"
                                   "QFrame#negoneCard { background:rgba(255,255,255,0.055);"
                                   " border:1px solid rgba(255,255,255,0.08);"
                                   " border-radius:16px; }"
                                   "QLabel#negoneCardTitle { color:#ECEDF0; font-size:16px;"
                                   " font-weight:600; }"
                                   "QLabel#negoneCardBody { color:#C2C6CF; font-size:12px;"
                                   " line-height:1.5; }"
                                   "QLabel#negoneCardNote { color:#8A8D96; font-size:11px; }"
                                   "QLabel#negoneChip { background:rgba(52,130,255,0.18);"
                                   " color:#9CC3FF; border-radius:9px; padding:4px 8px;"
                                   " font-size:11px; }"
                                   "QLabel#negoneFooter { color:#777B85; font-size:11px; }")
                             : QStringLiteral(
                                   "QWidget#negonePanel { background: transparent; }"
                                   "QLabel#negoneTime { color:#17181C; font-size:34px;"
                                   " font-weight:600; }"
                                   "QLabel#negoneDate { color:#5A5D66; font-size:13px; }"
                                   "QPushButton#negoneSettingsButton,"
                                   "QPushButton#negonePinButton,"
                                   "QPushButton#negoneCloseButton { color:#5A5D66;"
                                   " background:transparent; border:none; padding:4px 8px;"
                                   " border-radius:8px; font-size:11px; }"
                                   "QPushButton#negoneSettingsButton:hover,"
                                   "QPushButton#negonePinButton:hover,"
                                   "QPushButton#negoneCloseButton:hover {"
                                   " background:rgba(0,0,0,0.06); color:#17181C; }"
                                   "QPushButton#negonePinButton:checked {"
                                   " background:rgba(52,130,255,0.16); color:#2569D9; }"
                                   "QFrame#negoneCard { background:rgba(255,255,255,0.92);"
                                   " border:1px solid #E7E9EE; border-radius:16px; }"
                                   "QLabel#negoneCardTitle { color:#17181C; font-size:16px;"
                                   " font-weight:600; }"
                                   "QLabel#negoneCardBody { color:#5A5D66; font-size:12px;"
                                   " line-height:1.5; }"
                                   "QLabel#negoneCardNote { color:#8A8D96; font-size:11px; }"
                                   "QLabel#negoneChip { background:#EAF3FF; color:#3482FF;"
                                   " border-radius:9px; padding:4px 8px; font-size:11px; }"
                                   "QLabel#negoneFooter { color:#8A8D96; font-size:11px; }"))
                       + widget_qss(dark_) + host_qss(dark_) + content_qss(dark_);
    if (tile_glass_) {
        const int alpha = tile_glass_opacity_ * 255 / 100;
        qss += dark_
                   ? QStringLiteral("QFrame#negoneWidgetFrame {"
                                    " background:rgba(23,24,28,%1);"
                                    " border:1px solid rgba(255,255,255,0.18);"
                                    " border-radius:16px; }")
                         .arg(alpha)
                   : QStringLiteral("QFrame#negoneWidgetFrame {"
                                    " background:rgba(255,255,255,%1);"
                                    " border:1px solid rgba(0,0,0,0.08);"
                                    " border-radius:16px; }")
                         .arg(alpha);
    }
    setStyleSheet(qss);
}

QString PanelWindow::settingsStyleSheet() const {
    return dark_ ? QStringLiteral(
                       "QDialog { background:#15161A; }"
                       "QScrollArea { background:transparent; border:none; }"
                       "QScrollArea > QWidget > QWidget { background:transparent; }"
                       "QWidget#negoneSettingsWidget { background:transparent; }"
                       "QLabel { color:#ECEDF0; }"
                       "QCheckBox { color:#C2C6CF; }"
                       "QComboBox, QSpinBox, QKeySequenceEdit, QLineEdit {"
                       " background:#1D1F24; color:#ECEDF0; border:1px solid #33363D;"
                       " border-radius:6px; padding:4px 6px; }"
                       "QPushButton { background:#26282E; color:#ECEDF0; border:none;"
                       " border-radius:6px; padding:6px 10px; }"
                       "QPushButton#negoneDialogClose { background:rgba(52,130,255,0.22);"
                       " color:#DCEAFF; border:none; border-radius:8px;"
                       " padding:6px 18px; font-size:12px; }"
                       "QPushButton#negoneDialogClose:hover {"
                       " background:rgba(52,130,255,0.36); }")
                 : QStringLiteral(
                       "QDialog { background:#F3F4F7; }"
                       "QScrollArea { background:transparent; border:none; }"
                       "QScrollArea > QWidget > QWidget { background:transparent; }"
                       "QWidget#negoneSettingsWidget { background:transparent; }"
                       "QLabel { color:#17181C; }"
                       "QCheckBox { color:#5A5D66; }"
                       "QComboBox, QSpinBox, QKeySequenceEdit, QLineEdit {"
                       " background:#FFFFFF; color:#17181C; border:1px solid #D9DCE4;"
                       " border-radius:6px; padding:4px 6px; }"
                       "QPushButton { background:#FFFFFF; color:#17181C; border:none;"
                       " border-radius:6px; padding:6px 10px; }"
                       "QPushButton#negoneDialogClose { background:#EAF3FF;"
                       " color:#2569D9; border:none; border-radius:8px;"
                       " padding:6px 18px; font-size:12px; }"
                       "QPushButton#negoneDialogClose:hover { background:#DCEAFF; }");
}

QRect PanelWindow::targetGeometry(QScreen* screen) const {
    if (screen == nullptr) screen = QGuiApplication::primaryScreen();
    if (screen == nullptr) return {};
    const QRect available = screen->availableGeometry();
    const int width = std::min(width_, available.width());
    const int x = edge_ == QStringLiteral("right") ? available.right() - width + 1
                                                   : available.left();
    return QRect(x, available.top(), width, available.height());
}

QPoint PanelWindow::hiddenPosition(QScreen* screen) const {
    if (screen == nullptr) screen = QGuiApplication::primaryScreen();
    if (screen == nullptr) return {};
    const QRect available = screen->availableGeometry();
    const int width = std::min(width_, available.width());
    return QPoint(edge_ == QStringLiteral("right") ? available.right() + 1
                                                   : available.left() - width,
                  available.top());
}

bool PanelWindow::reducedMotion() const {
    BOOL enabled = TRUE;
    if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0)) {
        return enabled == FALSE;
    }
    return false;
}

void PanelWindow::showOnScreen(QScreen* screen, bool activate, bool preview) {
    if (screen == nullptr) screen = QGuiApplication::screenAt(QCursor::pos());
    if (screen == nullptr) screen = QGuiApplication::primaryScreen();
    if (screen == nullptr) return;
    current_screen_ = screen;
    rememberForegroundWindow();

    const bool want_preview = preview && preview_without_focus_;
    const QRect target = targetGeometry(screen);

    if (isVisible()) {
        if (activate) edge_opened_ = false;
        if (geometry().size() != target.size()) resize(target.size());
        if (pos() != target.topLeft() && !hiding_) move(target.topLeft());
        if (activate || !want_preview) activatePanel();
        clock_timer_->start();
        visibility_timer_->start();
        return;
    }

    preview_ = want_preview;
    edge_opened_ = preview;
    resize(target.size());
    setNoActivate(preview_);
    show();
    raise();
    if (activate || !preview_) activatePanel();
    setEventFilterEnabled(preview_);
    clock_timer_->start();
    visibility_timer_->start();
    outside_since_ms_ = -1;
    updateClock();

    if (animations_ && !reducedMotion()) {
        move(hiddenPosition(screen));
        animation_->stop();
        animation_->setStartValue(pos());
        animation_->setEndValue(target.topLeft());
        animation_->setDuration(kAnimationMs);
        animation_->start();
    } else {
        move(target.topLeft());
    }
}

void PanelWindow::showActive(QScreen* screen) {
    showOnScreen(screen, true, false);
    activatePanel();
}

void PanelWindow::toggle(QScreen* screen) {
    if (isVisible()) {
        hidePanel(true);
    } else {
        showActive(screen);
    }
}

void PanelWindow::hidePanel(bool force) {
    if (!isVisible() || hiding_) return;
    if (!force && (pinned_ || auto_hide_suppressed_)) return;
    outside_since_ms_ = -1;
    setEventFilterEnabled(false);
    visibility_timer_->stop();
    if (animations_ && !reducedMotion() && current_screen_ != nullptr) {
        hiding_ = true;
        animation_->stop();
        disconnect(animation_, &QPropertyAnimation::finished, this, nullptr);
        connect(animation_, &QPropertyAnimation::finished, this, [this]() {
            if (hiding_) finishHide();
        });
        animation_->setStartValue(pos());
        animation_->setEndValue(hiddenPosition(current_screen_));
        animation_->setDuration(200);
        animation_->start();
        return;
    }
    finishHide();
}

void PanelWindow::finishHide() {
    hide();
    hide_search();
    if (search_ != nullptr) search_->clear();
    preview_ = false;
    edge_opened_ = false;
    pinned_ = false;
    had_focus_ = false;
    hiding_ = false;
    outside_since_ms_ = -1;
    clock_timer_->stop();
    visibility_timer_->stop();
    setEventFilterEnabled(false);
    updatePinButton();
    emit hidden();
}

void PanelWindow::setNoActivate(bool enabled) {
    const HWND hwnd = reinterpret_cast<HWND>(winId());
    if (hwnd == nullptr) return;
    LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if (enabled) {
        style |= WS_EX_NOACTIVATE;
    } else {
        style &= ~static_cast<LONG_PTR>(WS_EX_NOACTIVATE);
    }
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, style);
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE |
                     SWP_FRAMECHANGED);
}

void PanelWindow::rememberForegroundWindow() {
    const HWND foreground = GetForegroundWindow();
    if (foreground == nullptr) return;
    const HWND self = reinterpret_cast<HWND>(winId());
    if (self != nullptr && foreground == self) return;
    previous_foreground_ = reinterpret_cast<quintptr>(foreground);
    setProperty("negonePreviousForeground",
                QVariant::fromValue<qulonglong>(previous_foreground_));
}

void PanelWindow::activatePanel() {
    rememberForegroundWindow();
    if (preview_) {
        preview_ = false;
        setEventFilterEnabled(false);
    }
    setNoActivate(false);
    raise();
    activateWindow();

    const HWND hwnd = reinterpret_cast<HWND>(winId());
    if (hwnd == nullptr) return;
    const HWND foreground = GetForegroundWindow();
    const DWORD foreground_thread =
        foreground != nullptr ? GetWindowThreadProcessId(foreground, nullptr) : 0;
    const DWORD self_thread = GetCurrentThreadId();
    const bool attach = foreground_thread != 0 && foreground_thread != self_thread;
    if (attach) AttachThreadInput(self_thread, foreground_thread, TRUE);
    BringWindowToTop(hwnd);
    SetForegroundWindow(hwnd);
    SetActiveWindow(hwnd);
    SetFocus(hwnd);
    if (attach) AttachThreadInput(self_thread, foreground_thread, FALSE);
    setFocus(Qt::OtherFocusReason);
}

void PanelWindow::setEventFilterEnabled(bool enabled) {
    if (enabled && !event_filter_installed_) {
        qApp->installEventFilter(this);
        event_filter_installed_ = true;
    } else if (!enabled && event_filter_installed_) {
        qApp->removeEventFilter(this);
        event_filter_installed_ = false;
    }
}

bool PanelWindow::eventFilter(QObject* watched, QEvent* event) {
    if (watched == search_ && event->type() == QEvent::KeyPress) {
        auto* key_event = static_cast<QKeyEvent*>(event);
        if (key_event->key() == Qt::Key_Escape) {
            hide_search();
            search_->clear();
            return true;
        }
    }
        // Edge previews stay passive until the user explicitly interacts with the
    // panel. A click on a clipboard row is click-through: it pastes into the
    // window that still holds focus, so do not activate the panel for that case.
    if (preview_ && event->type() == QEvent::MouseButtonPress) {
        auto* widget = qobject_cast<QWidget*>(watched);
        bool clipboard_row = false;
        for (QWidget* current = widget; current != nullptr;
             current = current->parentWidget()) {
            if (current == this) break;
            if (current->objectName() == QStringLiteral("negoneHostClipboardList")) {
                clipboard_row = true;
                break;
            }
        }
        if (!clipboard_row) activatePanel();
    }
    return QWidget::eventFilter(watched, event);
}

void PanelWindow::enterEvent(QEnterEvent* event) {
    // Remember the outside window while hovering; do not activate the panel.
    rememberForegroundWindow();
    QWidget::enterEvent(event);
}

void PanelWindow::changeEvent(QEvent* event) {
    if (event->type() == QEvent::WindowActivate) {
        had_focus_ = true;
    }
    if (event->type() == QEvent::WindowDeactivate && isVisible() && had_focus_ &&
        !preview_ && !pinned_ && hide_on_focus_loss_ &&
        !auto_hide_suppressed_) {
        // Defer one event-loop turn: a component config dialog becomes the active
        // window immediately after this event, and hiding the panel would also hide
        // its owned modal dialog before the user can interact with it.
        QTimer::singleShot(0, this, [this]() {
            if (!isVisible() || isActiveWindow() || preview_ || pinned_ ||
                !hide_on_focus_loss_ || auto_hide_suppressed_) {
                return;
            }
            if (QApplication::activeModalWidget() != nullptr) return;
            if (qobject_cast<QDialog*>(QApplication::activeWindow()) != nullptr) return;
            had_focus_ = false;
            hidePanel(false);
        });
    }
    QWidget::changeEvent(event);
}

void PanelWindow::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Escape) {
        hidePanel(true);
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void PanelWindow::paintEvent(QPaintEvent* event) {
    static_cast<void>(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QRectF rect = QRectF(this->rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const QPainterPath path = panel_path(rect, edge_);
    painter.fillPath(path, dark_ ? QColor(16, 17, 20, 252)
                                 : QColor(249, 250, 252, 252));
    if (!background_image_.isNull()) {
        const QPixmap background = backgroundPixmap(size());
        if (!background.isNull()) {
            painter.save();
            painter.setClipPath(path);
            painter.drawPixmap(0, 0, background);
            const int alpha = background_dim_ * 255 / 100;
            if (alpha > 0) {
                painter.fillPath(path, dark_ ? QColor(0, 0, 0, alpha)
                                             : QColor(255, 255, 255, alpha));
            }
            const int edge_alpha = background_edge_fade_ * 255 / 100;
            if (edge_alpha > 0) {
                const QColor base =
                    dark_ ? QColor(16, 17, 20) : QColor(249, 250, 252);
                QLinearGradient top_scrim(0, 0, 0, 160);
                top_scrim.setColorAt(
                    0.0, QColor(base.red(), base.green(), base.blue(), edge_alpha));
                top_scrim.setColorAt(
                    1.0, QColor(base.red(), base.green(), base.blue(), 0));
                painter.fillRect(QRectF(0, 0, width(), 160), top_scrim);
                QLinearGradient bottom_scrim(0, height() - 90, 0, height());
                bottom_scrim.setColorAt(
                    0.0, QColor(base.red(), base.green(), base.blue(), 0));
                bottom_scrim.setColorAt(
                    1.0, QColor(base.red(), base.green(), base.blue(), edge_alpha));
                painter.fillRect(QRectF(0, height() - 90, width(), 90),
                                 bottom_scrim);
            }
            painter.restore();
        }
    }
    painter.setPen(QPen(dark_ ? QColor(255, 255, 255, 24) : QColor(0, 0, 0, 18), 1));
    painter.drawPath(path);

    // A soft accent line on the inner edge makes the panel feel attached to the screen.
    QLinearGradient glow(0, 0, 0, height());
    const QColor accent(52, 130, 255);
    glow.setColorAt(0.0, QColor(accent.red(), accent.green(), accent.blue(), 0));
    glow.setColorAt(0.25, QColor(accent.red(), accent.green(), accent.blue(), 70));
    glow.setColorAt(0.75, QColor(accent.red(), accent.green(), accent.blue(), 70));
    glow.setColorAt(1.0, QColor(accent.red(), accent.green(), accent.blue(), 0));
    const int x = edge_ == QStringLiteral("left") ? width() - 2 : 1;
    painter.fillRect(QRect(x, 14, 1, height() - 28), glow);
}

}  // namespace fennec::negone

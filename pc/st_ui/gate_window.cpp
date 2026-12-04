#include "gate_window.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <QCloseEvent>
#include <QColor>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSettings>
#include <QTimer>
#include <QStackedWidget>
#include <QStyle>
#include <QVBoxLayout>

#include <algorithm>
#include <cstdio>
#include <functional>
#include <utility>

#include "st/host/app_controller.h"
#include "st/host/chat/chat_controller.h"
#include "st/host/file_transfer_controller.h"
#include "st/host/connection_controller.h"
#include "chat_page.h"
#include "clipboard_page.h"
#include "connection_page.h"
#include "logs_page.h"
#include "screen_time_page.h"
#include "settings_page.h"
#include "shared_page.h"
#include "tile_editor_page.h"
#include "widget_components.h"

namespace st::ui {
namespace {

constexpr int kTitleHeight = 44;
constexpr int kRailWidth = 224;
constexpr int kRailCollapsedWidth = 76;
constexpr int kResizeBorder = 8;
constexpr int kWinBtnWidth = 38;

const char kQss[] = R"(
* { font-family: "MiSans", "MiSans VF", "Microsoft YaHei UI", "Microsoft YaHei"; }
#gateRoot { background: #F3F4F7; color: #17181C; }
#titlebar { background: #FFFFFF; border-bottom: 1px solid #ECEDF2; }
#titlebar QLabel { color: #17181C; }
#appTitle { font-size: 13px; font-weight: 600; }
#appVersion { color: #8A8D96; font-size: 10px; font-weight: 600;
              background: transparent; padding: 2px 2px 2px 4px; }
#titleStatus { color: #35C759; font-size: 12px; font-weight: 600;
               background: transparent; padding: 5px 2px 5px 4px; }
#titleStatusOff { color: #777B85; font-size: 12px; font-weight: 600;
                  background: transparent; padding: 5px 2px 5px 4px; }
#logoBox { background: #3482FF; border-radius: 9px; }

QWidget#rail { background: #FAFBFD; border-right: 1px solid #ECEDF2; }
QListWidget#navList { background: transparent; border: none; outline: 0;
                      padding: 0 10px 6px; }
QListWidget#navList::item { height: 44px; padding-left: 12px; margin-bottom: 2px;
                            color: #5A5D66; font-size: 13px; border-radius: 12px;
                            border: none; }
QListWidget#navList::item:selected { background: #EAF2FF; color: #3482FF; font-weight: 600; }
QListWidget#navList::item:hover:!selected { background: #F1F3F7; color: #17181C; }
QLabel#navMessageBadge { background: #FF3B30; color: #FFFFFF; border-radius: 8px;
                         padding: 0 5px; font-size: 10px; font-weight: 700; }

#railGroup { color: #8A8D96; font-size: 11px; font-weight: 600;
             letter-spacing: 0.5px; padding: 18px 22px 7px; }
#titleBarSep { background: #ECEDF2; border: none; }
QLabel#groupTitle { font-size: 13px; font-weight: 600; color: #5A5D66;
                    padding: 0 8px 8px; }
QWidget[segmented="true"] { background: #F1F3F7; border-radius: 18px; }
QPushButton#segItem { background: transparent; color: #5A5D66;
                      border-radius: 14px; padding: 7px 14px;
                      font-size: 12px; font-weight: 600; }
QPushButton#segItem:hover:!checked { background: #E7E9EE; color: #17181C; }
QPushButton#segItem:checked { background: #3482FF; color: #FFFFFF; }
QPushButton#segItem:disabled { color: #B8BCC5; }
QFrame#heroCard { background: qlineargradient(x1:0, y1:0, x2:1, y2:1,
                   stop:0 #FFFFFF, stop:0.62 #FFFFFF, stop:1 #EAF3FF);
                  border: none; border-radius: 20px; }
QFrame#roadmapNote { background: #EAF2FF; border: none; border-radius: 20px; }
#roadmapItemTitle { font-size: 15px; font-weight: 600; color: #17181C; }
#roadmapBullets { font-size: 11px; color: #8A8D96; line-height: 150%; }
QFrame#card { background: #FFFFFF; border: none; border-radius: 20px; }
QFrame#card QLabel { background: transparent; }
QFrame#tipCard { background: #EAF2FF; border: none; border-radius: 20px; }
#transportLabel, #lanAddressLabel { color: #5A5D66; font-size: 11px; }
#lanStatusLabel { font-size: 11px; font-weight: 600; }
#pageTitle { font-size: 26px; font-weight: 700; color: #111318; }
#pageSubtitle { font-size: 13px; color: #777B85; }
#roadmapLabel { font-size: 12px; color: #777B85; }
#sectionTitle { font-size: 17px; font-weight: 600; color: #17181C; }
#rowTitle { font-size: 14px; font-weight: 500; color: #17181C; }
#rowSub, #screenTimeKeyboardHeatStats, #screenTimePointerHeatStats { font-size: 12px; color: #8A8D96; }
#configDirLabel, #audioStatusLabel, #micStatusLabel { font-size: 11px; color: #8A8D96; }
#valueText { font-size: 12px; font-weight: 600; color: #5A5D66; }
#muted { color: #8A8D96; font-size: 11px; }
#hintText { color: #8A8D96; font-size: 11px; }
#deviceLabel { color: #17181C; font-size: 22px; font-weight: 700; }
#deviceMeta { color: #777B85; font-size: 12px; }
QLabel#tagOk { color: #35C759; font-size: 11px; font-weight: 600; }
QLabel#tagWarn { color: #FF9F0A; font-size: 11px; font-weight: 600; }
QLabel#tagDanger { color: #FF3B30; font-size: 11px; font-weight: 600; }
QLabel#tagAccent { color: #3482FF; font-size: 11px; font-weight: 600; }
QLabel#tagMuted { color: #8A8D96; font-size: 11px; font-weight: 600; }

QPushButton { border: none; background: transparent; color: #5A5D66; font-size: 12px; }
QPushButton#accent, QPushButton#screenTimeBreakSave { background: #3482FF; color: #FFFFFF; border: 1px solid #3482FF;
                     border-radius: 18px; padding: 9px 18px; font-size: 13px;
                     font-weight: 600; }
QPushButton#accent:hover, QPushButton#screenTimeBreakSave:hover { background: #2574F5; }
QPushButton#accent:disabled, QPushButton#screenTimeBreakSave:disabled { background: #B9D3FF; color: #FFFFFF; }
QPushButton#connectButton { background: #3482FF; color: #FFFFFF; border: 1px solid #3482FF;
                            border-radius: 18px; padding: 9px 20px; font-size: 13px;
                            font-weight: 600; }
QPushButton#connectButton:hover { background: #2574F5; }
QPushButton#connectButton:disabled { background: #B9D3FF; color: #FFFFFF; }
QPushButton#connectButton[mode="disconnect"] { background: #FFFFFF; color: #FF3B30;
                            border: 1px solid #FFD5D1; }
QPushButton#connectButton[mode="disconnect"]:hover { background: #FFF0EF; }
QPushButton#connectButton[mode="disconnect"]:disabled { color: #D7A6A2; border-color: #F1DDDB; }
#retryText { color: #8A8D96; font-size: 11px; }
QPushButton#secondary { background: #FFFFFF; color: #3482FF; border: 1px solid #3482FF;
                        border-radius: 18px; padding: 8px 16px; font-size: 13px;
                        font-weight: 600; }
QPushButton#secondary:hover { background: #EAF2FF; }
QPushButton#secondary:disabled { color: #A9C6F5; border-color: #D7E5FA; }
QPushButton#ghost { background: transparent; color: #5A5D66; border-radius: 12px;
                    padding: 8px 10px; font-size: 12px; }
QPushButton#ghost:hover { background: #F1F3F7; color: #17181C; }
QPushButton#dangerGhost { background: transparent; color: #FF3B30; border-radius: 12px;
                          padding: 8px 10px; font-size: 12px; font-weight: 600; }
QPushButton#dangerGhost:hover { background: #FFF0EF; }
QPushButton#danger { background: #FF3B30; color: #FFFFFF; border: 1px solid #FF3B30;
                     border-radius: 18px; padding: 9px 18px; font-size: 13px;
                     font-weight: 600; }
QPushButton#linkTint { background: transparent; color: #3482FF; border-radius: 10px;
                       padding: 6px 8px; font-size: 12px; font-weight: 600; }
QPushButton#linkTint:hover { background: #EAF2FF; }
QPushButton#winbtn, QPushButton#closebtn { background: transparent; border-radius: 7px;
                                           color: #5A5D66; }
QPushButton#winbtn:hover { background: #F1F3F7; }
QPushButton#closebtn:hover { background: #C42B1C; color: #FFFFFF; }
QPushButton#navToggle { background: transparent; border-radius: 8px; color: #5A5D66; }
QPushButton#navToggle:hover { background: #F1F3F7; }
QPushButton#dropZone { background: #F8F9FB; border: 1.5px dashed #D9DCE4;
                       border-radius: 15px; color: #5A5D66; font-size: 13px; }
QPushButton#dropZone:hover { background: #EAF2FF; border-color: #3482FF; color: #3482FF; }
QPushButton#fileSendButton { background: #F8F9FB; border: 1.5px dashed #D9DCE4;
                             border-radius: 15px; color: #3482FF; font-size: 13px;
                             font-weight: 600; }
QPushButton#fileSendButton:hover { background: #EAF2FF; border-color: #3482FF; }
QPushButton#fileSendButton[dragActive="true"] { background: #EAF2FF; border-color: #3482FF; }
QPushButton#fileSendButton:disabled { color: #A9C6F5; border-color: #E3EAF5; }
QPushButton#fileCancelButton { background: transparent; color: #FF3B30; border-radius: 10px;
                               padding: 6px 8px; font-size: 12px; font-weight: 600; }
QPushButton#fileCancelButton:hover { background: #FFF0EF; }
QPushButton#fileCancelButton:disabled { color: #D7A6A2; }
QPushButton#sharedFolderAddButton { background: transparent; color: #3482FF;
                                    border-radius: 10px; padding: 5px 8px;
                                    font-size: 12px; font-weight: 600; }
QPushButton#sharedFolderAddButton:hover { background: #EAF2FF; }
QPushButton#sharedFolderRenameButton, QPushButton#sharedFolderOpenButton,
QPushButton#sharedFolderRefreshButton { background: transparent; color: #5A5D66;
                                        border-radius: 9px; padding: 5px 8px;
                                        font-size: 11px; }
QPushButton#sharedFolderRenameButton:hover, QPushButton#sharedFolderOpenButton:hover,
QPushButton#sharedFolderRefreshButton:hover { background: #F1F3F7; color: #17181C; }
QPushButton#sharedFolderRemoveButton { background: transparent; color: #FF3B30;
                                       border-radius: 9px; padding: 5px 8px;
                                       font-size: 11px; font-weight: 600; }
QPushButton#sharedFolderRemoveButton:hover { background: #FFF0EF; }
QPushButton#fileSaveDirButton { background: transparent; color: #3482FF;
                                border: 1px solid #3482FF; border-radius: 14px;
                                padding: 6px 12px; font-size: 12px; font-weight: 600; }
QPushButton#fileSaveDirButton:hover { background: #EAF2FF; }
#fileSaveDirLabel { font-size: 11px; color: #8A8D96; }
#fileProgressLabel { font-size: 12px; color: #5A5D66; }
#buildLabel { font-size: 11px; color: #8A8D96; }
#clipboardStatusLabel { font-size: 11px; color: #5A5D66; }
#clipboardCurrentLabel { font-size: 12px; color: #17181C; }
QPushButton#clipboardPushNowButton { background: #3482FF; color: #FFFFFF;
                                     border: 1px solid #3482FF; border-radius: 16px;
                                     padding: 8px 16px; font-size: 12px;
                                     font-weight: 600; }
QPushButton#clipboardPushNowButton:hover { background: #2574F5; }
QPushButton#logClearButton, QPushButton#logOpenConfigButton { background: transparent;
                                                              color: #5A5D66;
                                                              border-radius: 9px;
                                                              padding: 5px 8px;
                                                              font-size: 11px; }
QPushButton#logClearButton:hover, QPushButton#logOpenConfigButton:hover { background: #F1F3F7;
                                                                          color: #17181C; }
QPushButton#logCopyDiagButton { background: transparent; color: #3482FF;
                                border: 1px solid #3482FF; border-radius: 13px;
                                padding: 5px 10px; font-size: 11px; font-weight: 600; }
QPushButton#logCopyDiagButton:hover { background: #EAF2FF; }
QPushButton#logChip { background: #F1F3F7; color: #5A5D66; border-radius: 12px;
                      padding: 5px 13px; font-size: 11px; font-weight: 600; }
QPushButton#logChip:hover:!checked { background: #E7E9EE; color: #17181C; }
QPushButton#logChip:checked { background: #DCEAFF; color: #3482FF; }
QFrame#roadmapCard { background: #FFFFFF; border: none; border-radius: 20px; }
QFrame#clipPreview { background: #F6F7FA; border: none; border-radius: 12px; }
#diagSummary { background: #F6F7FA; border-radius: 12px; padding: 12px;
               font-family: "Cascadia Mono", "Consolas"; font-size: 11px;
               color: #5A5D66; }
QFrame#lanStats { background: #F6F7FA; border: none; border-radius: 12px; }

QLineEdit, QSpinBox, QComboBox { background: #F6F7FA; border: 1px solid #ECEDF2;
                                 border-radius: 10px; padding: 8px 10px;
                                 color: #17181C; font-size: 13px;
                                 selection-background-color: #DCEAFF; }
QLineEdit:focus, QSpinBox:focus, QComboBox:focus { border-color: #3482FF; }
QComboBox::drop-down { border: none; width: 30px; }
QComboBox::down-arrow { image: url(:/ui/icons/chevron-down-ui.svg); width: 12px; height: 12px; }
QComboBox QAbstractItemView { background: #FFFFFF; border: 1px solid #ECEDF2;
                              border-radius: 10px; selection-background-color: #EAF2FF;
                              selection-color: #3482FF; outline: 0; padding: 4px; }
QSpinBox::up-button, QSpinBox::down-button { width: 18px; border: none; background: transparent; }

QCheckBox { spacing: 10px; color: #17181C; font-size: 13px; }
QCheckBox::indicator { width: 46px; height: 28px; }
QCheckBox::indicator:unchecked { image: url(:/ui/icons/switch-off.svg); }
QCheckBox::indicator:checked { image: url(:/ui/icons/switch-on.svg); }
QCheckBox::indicator:disabled { opacity: 0.45; }

QSlider::groove:horizontal { height: 4px; background: #E9EBF0; border-radius: 2px; }
QSlider::sub-page:horizontal { background: #3482FF; border-radius: 2px; }
QSlider::add-page:horizontal { background: #E9EBF0; border-radius: 2px; }
QSlider::handle:horizontal { width: 18px; height: 18px; margin: -7px 0;
                             border-radius: 9px; background: #FFFFFF;
                             border: 2px solid #3482FF; }

QProgressBar { background: #E9EBF0; border: none; border-radius: 4px; height: 7px;
               text-align: center; color: transparent; }
QProgressBar::chunk { background: #3482FF; border-radius: 4px; }

QTableWidget { background: transparent; border: none; gridline-color: transparent;
               outline: 0; color: #17181C; font-size: 12px;
               selection-background-color: #EAF2FF; selection-color: #17181C; }
QTableWidget::item { border-bottom: 1px solid #F1F2F6; padding: 6px 4px; }
QTableWidget#logTable { font-family: "Cascadia Mono", "Consolas"; font-size: 11px; }
QTableWidget#logTable::item { border: none; padding: 3px 0; }
QHeaderView { background: transparent; border: none; }
QHeaderView::section { background: transparent; border: none;
                       border-bottom: 1px solid #ECEDF2; padding: 7px 4px;
                       color: #8A8D96; font-size: 11px; font-weight: 600; }
QTableCornerButton::section { background: transparent; border: none; }

QTextEdit#logText { background: #1C1E23; color: #D7DAE0; border: none;
                         border-radius: 14px; padding: 12px;
                         font-family: "Cascadia Mono", "Consolas"; font-size: 11px;
                         selection-background-color: #334A70; }
QListWidget#lanPairedList { background: transparent; border: none; outline: 0;
                            color: #17181C; font-size: 12px; }
QListWidget#lanPairedList::item { padding: 5px 8px; border-radius: 8px; }
QListWidget#lanPairedList::item:selected { background: #EAF2FF; color: #3482FF; }
QScrollArea { background: transparent; border: none; }
QScrollArea > QWidget > QWidget { background: transparent; }
QScrollBar:vertical { width: 10px; background: transparent; margin: 2px; }
QScrollBar::handle:vertical { background: #D6D9E0; border-radius: 5px; min-height: 30px; }
QScrollBar::handle:vertical:hover { background: #C2C6CF; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
QToolTip { background: #1C1E23; color: #FFFFFF; border: none; padding: 5px 8px;
           border-radius: 6px; }
QFrame#rowDivider { background: #F1F2F6; border: none; }
QFrame#tileCard { background: #FFFFFF; border: 1px solid #ECEDF2; border-radius: 16px; }
QListWidget#tileBoardList { background: transparent; border: none; outline: 0;
                           font-size: 12px; color: #5A5D66; }
QListWidget#tileBoardList::item { padding: 8px 6px; border-radius: 8px; }
QListWidget#tileBoardList::item:selected { background: #EAF2FF; color: #3482FF; font-weight: 600; }
QToolButton#tileAddButton, QPushButton#tileAddGroup, QPushButton#tileSaveButton {
    background: #3482FF; color: #FFFFFF; border: none; border-radius: 8px;
    padding: 7px 12px; font-size: 12px; font-weight: 600; }
QPushButton#tileSaveButton { background: #35C759; }
QPushButton#tileNewBoard, QPushButton#tileBoardAction { background: #F1F3F7; color: #5A5D66;
    border: none; border-radius: 8px; padding: 6px 8px; font-size: 12px; }
QLabel#tileGroupTitle { color: #5A5D66; font-size: 12px; font-weight: 600; }
QWidget#tileCanvas { background: transparent; }
)";

const char kQssChat[] = R"(
QListWidget#chatConversations { background: transparent; border: none;
                                outline: 0; padding: 6px; }
QListWidget#chatConversations::item { border: none; border-radius: 14px; margin: 2px 4px; }
QListWidget#chatConversations::item:selected { background: #EAF2FF; }
QListWidget#chatConversations::item:hover:!selected { background: #F1F3F7; }
#convAvatar { background: #EAF2FF; color: #3482FF; border-radius: 20px;
              font-size: 15px; font-weight: 700; }
QFrame#card QLabel#convAvatar { background: #EAF2FF; color: #3482FF; }
QFrame#card QLabel#convBadge { background: #FF3B30; color: #FFFFFF; }
#convName { font-size: 13px; font-weight: 600; color: #17181C; }
#convPreview { font-size: 11px; color: #8A8D96; }
#convTime { font-size: 10px; color: #8A8D96; }
#convBadge { background: #FF3B30; color: #FFFFFF; border-radius: 8px;
             font-size: 10px; font-weight: 600; padding: 1px 6px; }
#chatPeerName { font-size: 18px; font-weight: 700; color: #17181C; }
#chatPeerMeta { font-size: 11px; color: #8A8D96; }
#chatPlaceholder { font-size: 13px; color: #8A8D96; }
#chatEmpty { font-size: 12px; color: #8A8D96; }
QTabWidget#chatTabs::pane { border: none; background: transparent; }
QTabWidget#chatTabs QTabBar::tab { background: transparent; color: #8A8D96;
                                   padding: 7px 14px; border: none;
                                   border-bottom: 2px solid transparent; font-size: 12px; }
QTabWidget#chatTabs QTabBar::tab:selected { color: #3482FF; font-weight: 600;
                                            border-bottom: 2px solid #3482FF; }
QFrame#chatBubbleIn { background: #F1F3F7; border-radius: 14px; }
QFrame#chatBubbleOut { background: #3482FF; border-radius: 14px; }
QFrame#chatBubbleFile { background: #FFFFFF; border: 1px solid #ECEDF2;
                        border-radius: 14px; }
QLabel#bubbleTextIn { color: #17181C; font-size: 13px; background: transparent; }
QLabel#bubbleTextOut { color: #FFFFFF; font-size: 13px; background: transparent; }
QLabel#bubbleTextFile { color: #17181C; font-size: 12px; background: transparent; }
QPushButton#chatOpenFile { color: #3482FF; font-size: 11px; text-align: left; padding: 0; }
QLabel#chatMetaIn, QLabel#chatMetaOut { font-size: 10px; color: #8A8D96; padding: 2px 4px; }
QPlainTextEdit#chatInput { background: #F4F5F8; border: none; border-radius: 14px;
                           padding: 9px 12px; color: #17181C; font-size: 13px;
                           selection-background-color: #DCEAFF; }
QPushButton#chatSend { background: #3482FF; color: #FFFFFF; border: 1px solid #3482FF;
                       border-radius: 18px; padding: 8px 20px; font-weight: 600; }
QPushButton#chatSend:hover { background: #2F75E6; }
QPushButton#chatSend:disabled { background: #D9DCE4; border-color: #D9DCE4; color: #FFFFFF; }
QPushButton#chatAttach { background: #F4F5F8; color: #5A5D66;
                       border: 1px solid #ECEDF2; border-radius: 18px;
                       padding: 8px 14px; font-weight: 600; }
QPushButton#chatAttach:hover { background: #EAF2FF; color: #3482FF; }
QPushButton#chatAttach[pressed="true"] { background: #DCEAFF; }

/* ---- 0.46.0 messages workspace ---- */
QFrame#msgWorkspace { border-radius: 20px; }
QWidget#msgLeft, QWidget#msgRight { background: #F6F7FA; }
QWidget#msgLeft { border-top-left-radius: 20px; border-bottom-left-radius: 20px;
                  border-right: 1px solid #ECEDF2; }
QWidget#msgRight { border-left: 1px solid #ECEDF2; }
#msgTitle { font-size: 19px; font-weight: 700; color: #17181C; }
#msgUnreadPill { background: #EAF2FF; color: #3482FF; border-radius: 9px;
                 padding: 2px 8px; font-size: 10px; font-weight: 600; }
QLineEdit#msgSearch { background: #F6F7FA; border: 1px solid #ECEDF2; border-radius: 10px;
                      padding: 7px 10px; color: #17181C; font-size: 12px; }
QLineEdit#msgSearch:focus { border-color: #3482FF; }
QPushButton#msgFilter { background: #F1F3F7; color: #5A5D66; border: none;
                        border-radius: 11px; padding: 5px 11px; font-size: 11px; }
QPushButton#msgFilter:hover { color: #17181C; }
QPushButton#msgFilter:checked { background: #EAF2FF; color: #3482FF; font-weight: 600; }
QListWidget#chatConversations { padding: 2px; }
#convOnlineTag { background: #EAF2FF; color: #35C759; border-radius: 7px;
                 padding: 1px 5px; font-size: 9px; font-weight: 600; }
QLabel#convPreview[unread="true"] { color: #17181C; font-weight: 600; }
#msgLeftNote { font-size: 10px; color: #8A8D96; }
#msgConvEmpty { background: transparent; }
#msgEmptyIcon { background: #EAF2FF; border-radius: 14px; }
#msgEmptyTitle { font-size: 14px; font-weight: 600; color: #17181C; }
#msgEmptySub { font-size: 11px; color: #8A8D96; line-height: 1.5; }
#msgBigEmptyIcon { background: #EAF2FF; border-radius: 22px; }
#msgChatHead { background: transparent; border-bottom: 1px solid #ECEDF2; }
#msgPeerAvatar { background: #EAF2FF; border-radius: 19px; }
QPushButton#msgHeadButton, QPushButton#chatSearchButton, QPushButton#chatFilesToggle,
QPushButton#chatMoreButton, QPushButton#chatDetailCollapse {
    background: transparent; border: none; border-radius: 9px; padding: 0; }
QPushButton#msgHeadButton:hover, QPushButton#chatSearchButton:hover,
QPushButton#chatFilesToggle:hover, QPushButton#chatMoreButton:hover,
QPushButton#chatDetailCollapse:hover { background: #F1F3F7; }
QPushButton#chatFilesToggle:checked { background: #EAF2FF; }
QPushButton#msgHeadButton:disabled, QPushButton#chatSearchButton:disabled,
QPushButton#chatMoreButton:disabled { background: transparent; }
#msgHeadBadge { background: #3482FF; color: #FFFFFF; border-radius: 7px;
                padding: 1px 5px; font-size: 9px; font-weight: 700; }
QPushButton#chatFilesTab, QPushButton#chatInfoTab { background: transparent; color: #5A5D66;
    border: none; border-bottom: 2px solid transparent; padding: 12px 7px 11px; font-size: 12px; }
QPushButton#chatFilesTab:checked, QPushButton#chatInfoTab:checked { color: #17181C;
    font-weight: 600; border-bottom: 2px solid #3482FF; }
QWidget#msgDetailHead { background: #F6F7FA; border-bottom: 1px solid #ECEDF2; }
QListWidget#chatFilesList { background: transparent; border: none; outline: 0; }
QListWidget#chatFilesList::item { border: none; border-radius: 9px; margin: 1px 0;
                                  background: transparent; }
QListWidget#chatFilesList::item:hover { background: #F6F7FA; }
QPushButton#msgFileChip { background: #F1F3F7; color: #5A5D66; border: none;
                          border-radius: 9px; padding: 4px 9px; font-size: 10px; }
QPushButton#msgFileChip:checked { background: #EAF2FF; color: #3482FF; font-weight: 600; }
#chatFileThumb { background: #EAF2FF; border-radius: 10px; }
#chatFileName { font-size: 11px; font-weight: 600; color: #17181C; }
#chatFileSub2 { font-size: 9px; color: #8A8D96; }
#chatFileOkMark { color: #35C759; font-size: 12px; font-weight: 700; }
#chatFileFailMark { color: #FF3B30; font-size: 12px; font-weight: 700; }
#msgDetailFoot, #msgDetailNote { font-size: 9px; color: #8A8D96; }
QWidget#chatInfoRow { border-bottom: 1px solid #ECEDF2; }
#chatInfoKey { font-size: 10px; color: #8A8D96; }
#chatInfoValue { font-size: 10px; color: #17181C; }
#chatDayDivider { background: #F1F3F7; color: #8A8D96; border-radius: 10px;
                  padding: 3px 10px; font-size: 10px; }
#chatUnreadText { color: #3482FF; font-size: 10px; font-weight: 600; }
#chatUnreadLine { background: #EAF2FF; }
#chatScrollPill { background: #F6F7FA; border: 1px solid #ECEDF2; border-radius: 16px; }
#chatScrollPill:hover { background: #EAF2FF; border-color: #3482FF; }
#chatBubbleFile { background: #FFFFFF; border: 1px solid #ECEDF2; border-radius: 14px; }
#chatFileImage { border-radius: 8px; }
#chatFileIcon { background: #EAF2FF; border-radius: 11px; }
#bubbleFileName { font-size: 12px; font-weight: 600; color: #17181C; }
#chatFileCaption { font-size: 11px; color: #5A5D66; }
#chatFileSub, #chatFileState { font-size: 10px; color: #8A8D96; }
#chatFileFailed { font-size: 10px; color: #FF3B30; }
QProgressBar#chatProgress { background: #F1F3F7; border: none; border-radius: 2px; }
QProgressBar#chatProgress::chunk { background: #3482FF; border-radius: 2px; }
QPushButton#chatActionLink { color: #3482FF; font-size: 11px; font-weight: 600; padding: 0; }
QPushButton#chatActionDanger { color: #FF3B30; font-size: 11px; font-weight: 600; padding: 0; }
QPushButton#chatRetryText { color: #FF3B30; font-size: 10px; font-weight: 600; padding: 0; }
QWidget#chatToolbar { background: #F6F7FA; border: 1px solid #ECEDF2; border-radius: 7px; }
QPushButton#chatToolButton { background: transparent; border: none; border-radius: 5px; padding: 0; }
QPushButton#chatToolButton:hover { background: #EAF2FF; }
#msgComposer { background: transparent; border-top: 1px solid #ECEDF2; }
#chatAttachStrip { background: #F4F5F8; border-radius: 10px; }
#chatAttachName { font-size: 11px; font-weight: 600; color: #17181C; }
#chatAttachSize { font-size: 9px; color: #8A8D96; }
QPushButton#chatAttachRemove { background: transparent; border: none; border-radius: 6px; }
QPushButton#chatAttachRemove:hover { background: #F6F7FA; }
#chatComposerBox { background: #F4F5F8; border: 1px solid #ECEDF2; border-radius: 14px; }
#chatComposerBox QPlainTextEdit#chatInput { background: transparent; border: none;
                                            padding: 0; font-size: 13px; color: #17181C; }
QPushButton#chatClipboard { color: #8A8D96; font-size: 11px; padding: 4px 7px; }
#chatComposerHint { font-size: 9px; color: #8A8D96; }
#chatOfflineBanner { background: rgba(255, 159, 10, 0.16); border-radius: 10px; }
#chatOfflineText { font-size: 11px; color: #FF9F0A; }
QPushButton#chatReconnect { color: #3482FF; font-size: 11px; font-weight: 600; padding: 0; }
#chatDropOverlay { background: rgba(52, 130, 255, 0.10); border: 2px dashed #3482FF;
                   border-radius: 16px; }
#chatDropTitle { font-size: 14px; font-weight: 600; color: #17181C; }
#chatDropSub { font-size: 11px; color: #5A5D66; }
)";

const char kQssScreenTime[] = R"(
#screenTimeValue { font-size: 30px; font-weight: 700; color: #17181C; }
#screenTimeGoal { font-size: 12px; color: #5A5D66; }
#screenTimeMeta { font-size: 12px; color: #8A8D96; }
#screenTimeLegend { font-size: 11px; color: #8A8D96; }
#rankName { font-size: 13px; font-weight: 600; color: #17181C; }
#rankMeta { font-size: 11px; color: #8A8D96; }
#rankDuration { font-size: 12px; font-weight: 600; color: #5A5D66; }
#rankPercent { font-size: 11px; color: #8A8D96; }
#limitName { font-size: 13px; font-weight: 600; color: #17181C; }
#limitMeta { font-size: 11px; color: #8A8D96; }
#screenTimeEmpty { font-size: 12px; color: #8A8D96; padding: 18px 8px; }
#screenTimeInputKey, #screenTimeInputClick, #screenTimeInputWheel, #screenTimeInputMove {
    font-size: 22px; font-weight: 700; color: #17181C;
}
#inputLabel { font-size: 11px; color: #8A8D96; }
#privacyNote { background: #F6F7FA; border-radius: 12px; padding: 10px;
               color: #8A8D96; font-size: 11px; }
QListWidget#screenTimeLimitList { background: transparent; border: none; outline: 0;
                                 color: #17181C; font-size: 13px; }
QListWidget#screenTimeLimitList::item { padding: 6px 8px; border-radius: 10px; }
QListWidget#screenTimeLimitList::item:selected { background: #EAF2FF; color: #3482FF; }
QPushButton#screenTimeSettingsButton, QPushButton#screenTimeAddLimitButton {
    background: #FFFFFF; color: #3482FF; border: 1px solid #3482FF;
    border-radius: 18px; padding: 8px 16px; font-size: 13px; font-weight: 600;
}
QPushButton#screenTimeSettingsButton:hover, QPushButton#screenTimeAddLimitButton:hover {
    background: #EAF2FF;
}
QPushButton#screenTimeLimitBrowse { background: transparent; color: #3482FF;
    border-radius: 10px; padding: 6px 8px; font-size: 12px; font-weight: 600; }
QPushButton#screenTimeLimitBrowse:hover { background: #EAF2FF; }
QPushButton#screenTimeAppDetailButton { background: transparent; color: #3482FF;
    border-radius: 10px; padding: 6px 8px; font-size: 12px; font-weight: 600; }
QPushButton#screenTimeAppDetailButton:hover { background: #EAF2FF; }
QDialog { background: #F3F4F7; }
QDialog QLabel { color: #17181C; }
)";

QString themeQss(bool dark) {
    QString qss = QString::fromUtf8(kQss) + QString::fromUtf8(kQssChat) +
                  QString::fromUtf8(kQssScreenTime);
    if (!dark) return qss;
    // Targeted replacements avoid turning white button text or the slider knob dark.
    const std::pair<const char*, const char*> map[] = {
        {"#titlebar { background: #FFFFFF;", "#titlebar { background: #1D1F24;"},
        {"QFrame#card { background: #FFFFFF;", "QFrame#card { background: #1D1F24;"},
        {"QFrame#tileCard { background: #FFFFFF;", "QFrame#tileCard { background: #1D1F24;"},
        {"QFrame#chatBubbleFile { background: #FFFFFF;", "QFrame#chatBubbleFile { background: #1F2126;"},
        {"QPushButton#secondary { background: #FFFFFF;", "QPushButton#secondary { background: #1D1F24;"},
        {"QFrame#roadmapCard { background: #FFFFFF;", "QFrame#roadmapCard { background: #1D1F24;"},
        {"QComboBox QAbstractItemView { background: #FFFFFF;", "QComboBox QAbstractItemView { background: #1D1F24;"},
        {"#F3F4F7", "#101114"},
        {"#FAFBFD", "#15161A"},
        {"#F4F5F8", "#26282E"},
        {"#F6F7FA", "#26282E"},
        {"#F8F9FB", "#1F2126"},
        {"#F1F3F7", "#26282E"},
        {"#E7E9EE", "#33363D"},
        {"#EAF3FF", "#172A46"},
        {"stop:0 #FFFFFF", "stop:0 #1D1F24"},
        {"stop:0.62 #FFFFFF", "stop:0.62 #1D1F24"},
        {"#F1F2F6", "#2A2C31"},
        {"#ECEDF2", "#2A2C31"},
        {"#E9EBF0", "#33363D"},
        {"#E3EAF5", "#334A70"},
        {"#D9DCE4", "#3A3D45"},
        {"#D6D9E0", "#3A3D45"},
        {"#C2C6CF", "#4A4D56"},
        {"#DCEAFF", "rgba(52, 130, 255, 0.25)"},
        {"#EAF2FF", "rgba(52, 130, 255, 0.18)"},
        {"#111318", "#F2F3F5"},
        {"#17181C", "#ECEDF0"},
        {"#5A5D66", "#A8ACB6"},
        {"#777B85", "#9A9DA6"},
        {"#8A8D96", "#9A9DA6"},
        {"#A9C6F5", "#6F87A8"},
        {"#B9D3FF", "#2F4A78"},
        {"#D7E5FA", "#334A70"},
        {"#D7A6A2", "#7A5A57"},
        {"#FFF0EF", "rgba(255, 59, 48, 0.12)"},
        {"#1C1E23", "#0D0E11"},
        {"url(:/ui/icons/switch-off.svg)", "url(:/ui/icons/switch-off-dark.svg)"},
    };
    for (const auto& [from, to] : map) {
        qss.replace(QString::fromLatin1(from), QString::fromLatin1(to));
    }
    return qss;
}


short signed_low(LPARAM v) { return static_cast<short>(LOWORD(v)); }
short signed_high(LPARAM v) { return static_cast<short>(HIWORD(v)); }

}  // namespace

GateWindow::GateWindow(st::host::AppController* controller, QWidget* parent)
    : QWidget(parent), controller_(controller) {
    setObjectName("gateRoot");
    setWindowTitle(controller_ != nullptr ? QStringLiteral("SimpleTouch Agent")
                                          : QStringLiteral("SimpleTouch Agent — Phase-0 Gate"));
    setWindowIcon(style()->standardIcon(QStyle::SP_ComputerIcon));
    resize(1280, 820);
    setMinimumSize(980, 640);
    QSettings ui_settings(QSettings::IniFormat, QSettings::UserScope,
                          QStringLiteral("SimpleTouch"), QStringLiteral("AgentUi"));
    darkTheme_ = ui_settings.value(QStringLiteral("dark"), false).toBool();
    setStyleSheet(themeQss(darkTheme_));
    buildUi();
    // 布局完成后才拿到 nav viewport 宽度；否则角标会贴到行首
    QTimer::singleShot(0, this, [this]() { updateNavMessageBadge(); });
    QTimer::singleShot(120, this, [this]() { updateNavMessageBadge(); });
    if (screenTimePage_ != nullptr) screenTimePage_->setDarkTheme(darkTheme_);
    if (controller_ != nullptr) {
        wireController();
        appendLog(QStringLiteral("Agent 启动"), QStringLiteral("OK"));
    } else {
        appendLog(QStringLiteral("Gate 启动"), QStringLiteral("OK"));
    }
}

int GateWindow::currentPage() const {
    return nav_ != nullptr ? nav_->currentRow() : 0;
}

void GateWindow::closeEvent(QCloseEvent* event) {
    // Let the shell apply its policy (background vs quit). Accept the event so Qt can
    // still tear the window down during application shutdown; background mode hides
    // the window immediately and destroys it on the next event-loop turn.
    emit closeRequested();
    QWidget::closeEvent(event);
}

bool GateWindow::nativeEvent(const QByteArray& eventType, void* message, qintptr* result) {
    if (eventType != "windows_generic_MSG") return QWidget::nativeEvent(eventType, message, result);
    auto* msg = static_cast<MSG*>(message);
    switch (msg->message) {
        case WM_NCCALCSIZE: {
            if (msg->wParam != TRUE) break;
            auto* rc = reinterpret_cast<RECT*>(msg->lParam);
            if (IsZoomed(msg->hwnd)) {
                const int fx = GetSystemMetrics(SM_CXFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
                const int fy = GetSystemMetrics(SM_CYFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
                rc->left += fx;
                rc->top += fy;
                rc->right -= fx;
                rc->bottom -= fy;
            }
            *result = 0;
            return true;
        }
        case WM_NCHITTEST: {
            RECT rc{};
            GetWindowRect(msg->hwnd, &rc);
            const int gx = signed_low(msg->lParam) - rc.left;
            const int gy = signed_high(msg->lParam) - rc.top;
            const int w = static_cast<int>(rc.right - rc.left);
            const int h = static_cast<int>(rc.bottom - rc.top);
            const qreal dpr = devicePixelRatioF() > 0.0 ? devicePixelRatioF() : 1.0;
            const int border = static_cast<int>(kResizeBorder * dpr);
            if (!IsZoomed(msg->hwnd)) {
                if (gx <= border && gy <= border) { *result = HTTOPLEFT; return true; }
                if (gx >= w - border && gy <= border) { *result = HTTOPRIGHT; return true; }
                if (gx <= border && gy >= h - border) { *result = HTBOTTOMLEFT; return true; }
                if (gx >= w - border && gy >= h - border) { *result = HTBOTTOMRIGHT; return true; }
                if (gx <= border) { *result = HTLEFT; return true; }
                if (gx >= w - border) { *result = HTRIGHT; return true; }
                if (gy <= border) { *result = HTTOP; return true; }
                if (gy >= h - border) { *result = HTBOTTOM; return true; }
            }
            const int title_h = static_cast<int>(kTitleHeight * dpr);
            if (gy >= 0 && gy < title_h) {
                // Any interactive title-bar child (theme/window/collapse buttons) must be
                // HTCLIENT, otherwise Windows treats the click as a caption drag and the
                // control never receives it. Empty brand/status areas stay draggable.
                const QPoint logical(static_cast<int>(gx / dpr),
                                     static_cast<int>(gy / dpr));
                QWidget* child = childAt(logical);
                if (qobject_cast<QPushButton*>(child) != nullptr) {
                    *result = HTCLIENT;
                } else {
                    *result = HTCAPTION;
                }
                return true;
            }
            *result = HTCLIENT;
            return true;
        }
        default:
            break;
    }
    return QWidget::nativeEvent(eventType, message, result);
}

void GateWindow::buildUi() {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto* titlebar = new QWidget(this);
    titlebar->setObjectName("titlebar");
    titlebar->setFixedHeight(kTitleHeight);
    auto* title_layout = new QHBoxLayout(titlebar);
    title_layout->setContentsMargins(10, 0, 6, 0);
    title_layout->setSpacing(8);

    collapseButton_ = new QPushButton(titlebar);
    collapseButton_->setObjectName("navToggle");
    collapseButton_->setAccessibleName(QStringLiteral("折叠导航"));
    collapseButton_->setToolTip(QStringLiteral("折叠/展开导航"));
    collapseButton_->setCursor(Qt::PointingHandCursor);
    collapseButton_->setFixedSize(32, 32);
    collapseButton_->setIcon(tintedIcon(QStringLiteral("menu"), QColor("#5A5D66")));
    collapseButton_->setIconSize(QSize(17, 17));
    connect(collapseButton_, &QPushButton::clicked, this, &GateWindow::toggleRail);
    title_layout->addWidget(collapseButton_);

    auto* logo = new QLabel(titlebar);
    logo->setObjectName("logoBox");
    logo->setFixedSize(28, 28);
    logo->setPixmap(tintedPixmap(QStringLiteral("touch"), QColor("#FFFFFF"), 17));
    logo->setAlignment(Qt::AlignCenter);
    title_layout->addWidget(logo);

    auto* app_title = new QLabel(QStringLiteral("SimpleTouch Agent"), titlebar);
    app_title->setObjectName("appTitle");
    app_title->setAccessibleName(QStringLiteral("SimpleTouch Agent"));
    title_layout->addWidget(app_title);

    auto* version = new QLabel(QStringLiteral("v%1").arg(QStringLiteral(ST_APP_VERSION)),
                               titlebar);
    version->setObjectName("appVersion");
    title_layout->addWidget(version);
    title_layout->addStretch();

    titleStatusLabel_ = new QLabel(QStringLiteral("● 未连接"), titlebar);
    titleStatusLabel_->setObjectName("titleStatusOff");
    titleStatusLabel_->setAccessibleName(QStringLiteral("连接状态: 未连接"));
    title_layout->addWidget(titleStatusLabel_);
    themeButton_ = new QPushButton(titlebar);
    themeButton_->setObjectName(QStringLiteral("navToggle"));
    themeButton_->setFixedSize(30, 30);
    themeButton_->setIcon(tintedIcon(darkTheme_ ? QStringLiteral("sun")
                                               : QStringLiteral("moon"),
                                     QColor(darkTheme_ ? QStringLiteral("#E8E9ED")
                                                       : QStringLiteral("#5A5D66"))));
    themeButton_->setIconSize(QSize(16, 16));
    themeButton_->setToolTip(darkTheme_ ? QStringLiteral("切换浅色主题")
                                        : QStringLiteral("切换深色主题"));
    themeButton_->setAccessibleName(themeButton_->toolTip());
    themeButton_->setCursor(Qt::PointingHandCursor);
    connect(themeButton_, &QPushButton::clicked, this, &GateWindow::toggleTheme);
    title_layout->addWidget(themeButton_);

    auto* title_sep = new QFrame(titlebar);
    title_sep->setObjectName(QStringLiteral("titleBarSep"));
    title_sep->setFixedSize(1, 16);
    title_layout->addSpacing(4);
    title_layout->addWidget(title_sep);
    title_layout->addSpacing(4);

    const QString names[3] = {QStringLiteral("minButton"), QStringLiteral("maxButton"),
                              QStringLiteral("closeButton")};
    const QString icons[3] = {QStringLiteral("minus"), QStringLiteral("maximize"),
                              QStringLiteral("close")};
    const QString accessible[3] = {QStringLiteral("最小化"), QStringLiteral("最大化"),
                                   QStringLiteral("关闭")};
    QPushButton** buttons[3] = {&minButton_, &maxButton_, &closeButton_};
    for (int i = 0; i < 3; ++i) {
        auto* button = new QPushButton(titlebar);
        button->setObjectName(i == 2 ? QStringLiteral("closebtn") : QStringLiteral("winbtn"));
        button->setAccessibleName(accessible[i]);
        button->setProperty("automationId", names[i]);
        button->setFixedSize(kWinBtnWidth, 32);
        button->setIconSize(QSize(15, 15));
        button->setProperty("iconName", icons[i]);
        button->setCursor(Qt::PointingHandCursor);
        *buttons[i] = button;
        if (i == 0) connect(button, &QPushButton::clicked, this, &QWidget::showMinimized);
        if (i == 1) {
            connect(button, &QPushButton::clicked, this, [this]() {
                setWindowState(windowState() ^ Qt::WindowMaximized);
            });
        }
        if (i == 2) connect(button, &QPushButton::clicked, this, &QWidget::close);
        title_layout->addWidget(button);
    }
    refreshWindowIcons();
    root->addWidget(titlebar);

    auto* body = new QHBoxLayout();
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);

    rail_ = new QWidget(this);
    rail_->setObjectName(QStringLiteral("rail"));
    rail_->setFixedWidth(kRailWidth);
    auto* rail_layout = new QVBoxLayout(rail_);
    rail_layout->setContentsMargins(0, 0, 0, 0);
    rail_layout->setSpacing(0);

    railGroupLabel_ = new QLabel(QStringLiteral("功能页"), rail_);
    railGroupLabel_->setObjectName(QStringLiteral("railGroup"));
    railGroupLabel_->setAccessibleName(QStringLiteral("功能页导航分组"));
    rail_layout->addWidget(railGroupLabel_);

    nav_ = new QListWidget(rail_);
    nav_->setObjectName(QStringLiteral("navList"));
    nav_->setAccessibleName(QStringLiteral("页面导航"));
    nav_->setFrameShape(QFrame::NoFrame);
    nav_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    nav_->setSelectionMode(QAbstractItemView::SingleSelection);
    nav_->setIconSize(QSize(18, 18));
    nav_->setSpacing(0);
    const QStringList labels = {QStringLiteral("连接"), QStringLiteral("设置"),
                                QStringLiteral("消息"), QStringLiteral("共享"),
                                QStringLiteral("剪贴板"), QStringLiteral("磁贴"),
                                QStringLiteral("时间"), QStringLiteral("日志"),
                                QStringLiteral("后续功能")};
    const QStringList iconNames = {QStringLiteral("link"), QStringLiteral("settings"),
                                   QStringLiteral("note"), QStringLiteral("folder-open"),
                                   QStringLiteral("clipboard"), QStringLiteral("grid"),
                                   QStringLiteral("clock"), QStringLiteral("terminal"),
                                   QStringLiteral("bolt")};
    const QColor iconColors[9] = {QColor("#3482FF"), QColor("#8A8D96"), QColor("#00C2B2"),
                                  QColor("#FF9F0A"), QColor("#35C759"), QColor("#3482FF"),
                                  QColor("#00C2B2"), QColor("#A66BFF"), QColor("#00C2B2")};
    for (int i = 0; i < labels.size(); ++i) {
        auto* item = new QListWidgetItem(labels[i], nav_);
        item->setSizeHint(QSize(0, 44));
        item->setIcon(tintedIcon(iconNames[i], iconColors[i]));
        item->setData(Qt::AccessibleTextRole, labels[i]);
        item->setData(Qt::UserRole + 1, labels[i]);
        item->setToolTip(labels[i]);
    }
    nav_->setCurrentRow(0);
    navMessageBadge_ = new QLabel(nav_->viewport());
    navMessageBadge_->setObjectName(QStringLiteral("navMessageBadge"));
    navMessageBadge_->setAlignment(Qt::AlignCenter);
    navMessageBadge_->setFixedHeight(16);
    navMessageBadge_->setMinimumWidth(18);
    navMessageBadge_->setAttribute(Qt::WA_TransparentForMouseEvents);
    navMessageBadge_->hide();
    rail_layout->addWidget(nav_, 1);

    body->addWidget(rail_);

    stack_ = new QStackedWidget(this);
    stack_->setObjectName(QStringLiteral("pageStack"));

    // 0: Connection
    {
        connectionPage_ = new ConnectionPage(
            controller_ != nullptr ? controller_->connectionController() : nullptr,
            [this](const QString& event, const QString& result) {
                appendLog(event, result);
            },
            [this](const QString& title, const QString& body) {
                emit notificationRequested(title, body);
            },
            [this](int index) {
                if (nav_ != nullptr) nav_->setCurrentRow(index);
            },
            [this]() { refreshLanUi(); },
            this);
        stack_->addWidget(connectionPage_);
    }

    // 1: Settings
    {
        settingsPage_ = new SettingsPage(
            controller_ != nullptr ? controller_->settingsController() : nullptr,
            [this](const QString& event, const QString& result) {
                appendLog(event, result);
            },
            [this]() { refreshLanUi(); },
            this);
        stack_->addWidget(settingsPage_);
    }

    // 2: Messages
    {
        chatPage_ = new ChatPage(
            controller_ != nullptr ? controller_->chatController() : nullptr,
            [this](const QString& event, const QString& result) {
                appendLog(event, result);
            },
            [this](const QString& title, const QString& body) {
                emit notificationRequested(title, body);
            },
            [this]() {
                if (nav_ != nullptr) nav_->setCurrentRow(0);
            },
            [this]() {
                if (controller_ != nullptr) {
                    controller_->fileTransferController()->cancelFileTransfer();
                }
            },
            this);
        stack_->addWidget(chatPage_);
    }

    // 2: Files
    {
        sharedPage_ = new SharedPage(
            controller_ != nullptr ? controller_->sharedFilesController() : nullptr, this);
        stack_->addWidget(sharedPage_);
    }

    // 3: Clipboard
    {
        clipboardPage_ = new ClipboardPage(
            controller_ != nullptr ? controller_->clipboardController() : nullptr,
            [this](const QString& event, const QString& result) {
                appendLog(event, result);
            },
            this);
        stack_->addWidget(clipboardPage_);
    }

    // 5: Tiles (0.42.0)
    {
        tilePage_ = new TileEditorPage(
            controller_ != nullptr ? controller_->tileController() : nullptr, this);
        stack_->addWidget(tilePage_);
    }

    // 6: Screen time (0.44.0, PC-only)
    {
        screenTimePage_ = new ScreenTimePage(
            controller_ != nullptr ? controller_->screenTimeController() : nullptr, this);
        stack_->addWidget(screenTimePage_);
    }

    // 7: Logs
    {
        LogsPageDeps deps;
        if (controller_ != nullptr) {
            auto* connection = controller_->connectionController();
            deps.config_dir = controller_->configDir();
            deps.link_connected =
                connection->linkState() == st::host::LinkState::Connected;
            deps.diagnostic_summary = [this]() { return controller_->diagnosticSummary(); };
            deps.open_config_folder = [this]() { controller_->openConfigFolder(); };
        }
        logsPage_ = new LogsPage(deps, this);
        stack_->addWidget(logsPage_);
    }

    // 8: Roadmap
    {
        auto* page = makePage(QStringLiteral("后续功能"), QStringLiteral("0.42.0 之后的候选能力与 GA 前必须闭合的工程项。"), 8, this);
        auto* layout = qobject_cast<QVBoxLayout*>(page->layout());
        auto* label = new QLabel(
            QStringLiteral("0.40.0 已交付消息中心（协议 v2.0）；以下为后续候选，"
                           "优先级以项目计划为准。"),
            page);
        label->setObjectName(QStringLiteral("roadmapLabel"));
        label->setAccessibleName(QStringLiteral("后续功能说明"));
        label->setWordWrap(true);
        label->setProperty("hint", true);
        layout->addWidget(label);

        struct RoadmapItem {
            const char* icon;
            const char* color;
            const char* title;
            const char* tag;
            const char* tone;
            const char* desc;
            const char* bullets;
            const char* footer;
        };
        const RoadmapItem items[6] = {
            {"shield", "#FF3B30", "PC Qt GA 闭环", "阻断项", "tagDanger",
             "发布门禁还差四项，完成前不宣称 GA。",
             "QtBluetooth 重连原生句柄增长|8h 浸泡 / 24h fuzz|Authenticode 签名|Win11 干净机冒烟",
             "m7-report §3"},
            {"gamepad", "#FF9F0A", "HID 降级模式", "可选", "tagWarn",
             "无 Agent 的 PC 上提供基础键鼠，演示/借用机器场景。",
             "BluetoothHidDevice 复合描述符|复用触摸板手势层|与 RFCOMM 会话互斥",
             "计划 §8.2"},
            {"file-plus", "#3482FF", "诊断包导出", "候选", "tagAccent",
             "把配置、版本与最近日志打成 ZIP，方便远程排障。",
             "日志落盘（滚动上限）|配置快照脱敏|一键生成诊断 ZIP",
             "M6 遗留"},
            {"note", "#A66BFF", "消息中心后续", "候选", "tagMuted",
             "0.40.0 已上线文本/附件/未读；继续补齐长历史体验。",
             "反向分页加载更早消息|通知点击直达会话|已读回执（可选）",
             "0.40 后续"},
            {"clock", "#35C759", "历史持久化", "候选", "tagMuted",
             "消息已落 SQLite；剪贴板与运行日志仍仅进程内。",
             "剪贴板历史 JSON 落盘|日志滚动落盘|历史检索/清空",
             "M6 遗留"},
            {"router", "#00C2B2", "安全与网络加固", "候选", "tagMuted",
             "LAN 为明文 TCP；令牌与防火墙仍需补齐。",
             "令牌 DPAPI 封装|防火墙规则添加/移除|端口冲突检测",
             "M3 遗留"},
        };
        auto* grid = new QWidget(page);
        auto* grid_layout = new QGridLayout(grid);
        grid_layout->setContentsMargins(0, 0, 0, 0);
        grid_layout->setHorizontalSpacing(16);
        grid_layout->setVerticalSpacing(16);
        for (int i = 0; i < 6; ++i) {
            const auto& item = items[i];
            auto* card = makeCard(grid);
            auto* card_layout = new QVBoxLayout(card);
            card_layout->setContentsMargins(17, 17, 17, 15);
            card_layout->setSpacing(7);
            auto* top = new QHBoxLayout();
            top->setSpacing(8);
            top->addWidget(iconLabel(QString::fromLatin1(item.icon),
                                     QColor(QString::fromLatin1(item.color)), 24));
            top->addStretch();
            top->addWidget(makeTag(QString::fromUtf8(item.tag), item.tone));
            card_layout->addLayout(top);
            auto* title = new QLabel(QString::fromUtf8(item.title), card);
            title->setObjectName(QStringLiteral("roadmapItemTitle"));
            card_layout->addWidget(title);
            auto* desc = new QLabel(QString::fromUtf8(item.desc), card);
            desc->setObjectName(QStringLiteral("rowSub"));
            desc->setWordWrap(true);
            desc->setMinimumHeight(36);
            card_layout->addWidget(desc);
            const QStringList bullet_lines =
                QString::fromUtf8(item.bullets).split(QLatin1Char('|'));
            QString bullets_text;
            for (const auto& line : bullet_lines) {
                if (!bullets_text.isEmpty()) bullets_text += QLatin1Char('\n');
                bullets_text += QStringLiteral("•  ") + line;
            }
            auto* bullets = new QLabel(bullets_text, card);
            bullets->setObjectName(QStringLiteral("roadmapBullets"));
            bullets->setWordWrap(true);
            card_layout->addWidget(bullets);
            auto* foot = new QWidget(card);
            auto* foot_layout = new QHBoxLayout(foot);
            foot_layout->setContentsMargins(0, 8, 0, 0);
            auto* source = new QLabel(QString::fromUtf8(item.footer), foot);
            source->setObjectName(QStringLiteral("hintText"));
            foot_layout->addWidget(source, 1);
            auto* detail = new QLabel(QStringLiteral("详情 →"), foot);
            detail->setObjectName(QStringLiteral("tagAccent"));
            foot_layout->addWidget(detail);
            card_layout->addWidget(foot);
            card_layout->addStretch(1);
            grid_layout->addWidget(card, i / 3, i % 3);
        }
        layout->addWidget(grid);

        auto* scope_note = new QFrame(page);
        scope_note->setObjectName(QStringLiteral("roadmapNote"));
        auto* scope_note_layout = new QHBoxLayout(scope_note);
        scope_note_layout->setContentsMargins(15, 14, 15, 14);
        scope_note_layout->setSpacing(11);
        scope_note_layout->addWidget(iconLabel(QStringLiteral("info"),
                                         QColor(QStringLiteral("#3482FF")), 18),
                               0, Qt::AlignTop);
        auto* scope_note_text = new QVBoxLayout();
        scope_note_text->setSpacing(3);
        auto* scope_note_title = new QLabel(QStringLiteral("范围说明"), scope_note);
        scope_note_title->setObjectName(QStringLiteral("rowTitle"));
        scope_note_text->addWidget(scope_note_title);
        auto* scope_note_body = new QLabel(
            QStringLiteral("本页展示后续候选在 MIUI 视觉体系下的卡片化表达；"
                           "实际实现与优先级以项目计划为准。"),
            scope_note);
        scope_note_body->setObjectName(QStringLiteral("rowSub"));
        scope_note_body->setWordWrap(true);
        scope_note_text->addWidget(scope_note_body);
        scope_note_layout->addLayout(scope_note_text, 1);
        layout->addWidget(scope_note);
        layout->addStretch(1);
        stack_->addWidget(page);
    }

    body->addWidget(stack_, 1);
    root->addLayout(body, 1);

    auto show_page = [this](int row) {
        if (row < 0 || row >= stack_->count()) return;
        stack_->setCurrentIndex(row);
        if (controller_ == nullptr) return;
        // 页面顺序：0 连接 / 1 设置 / 2 消息 / 3 共享 / 4 剪贴板 /
        // 5 磁贴 / 6 时间 / 7 日志 / 8 后续
        if (row == 2 && chatPage_ != nullptr) chatPage_->refresh();
        if (row == 3 && sharedPage_ != nullptr) sharedPage_->refresh();
        if (row == 4 && clipboardPage_ != nullptr) {
            clipboardPage_->requestSnapshot();
            clipboardPage_->refresh();
        }
        if (row == 5 && tilePage_ != nullptr) tilePage_->refresh();
        if (row == 6 && screenTimePage_ != nullptr) screenTimePage_->refresh();
    };
    connect(nav_, &QListWidget::currentRowChanged, this, show_page);
    // UIA SelectionItemPattern.Select changes the selection but not always the current row;
    // keep the stack in sync with selection as well.
    connect(nav_, &QListWidget::itemSelectionChanged, this, [this, show_page]() {
        const auto selected = nav_->selectedItems();
        if (!selected.isEmpty()) show_page(nav_->row(selected.first()));
    });

    std::printf("gate: stack count=%d\n", stack_->count());
    for (int i = 0; i < stack_->count(); ++i) {
        auto* page = stack_->widget(i);
        std::printf("gate: page %d name='%s' visible=%d\n", i,
                    page->objectName().toUtf8().constData(), page->isVisible() ? 1 : 0);
    }
    std::fflush(stdout);
}

void GateWindow::startConnection() {
    if (connectionPage_ != nullptr) {
        connectionPage_->start();
        return;
    }
    if (controller_ == nullptr) return;
    auto* connection = controller_->connectionController();
    const auto target = connection->target();
    connection->startLink(target.device_name, target.address, target.reconnect_retries);
}

void GateWindow::stopConnection() {
    if (connectionPage_ != nullptr) {
        connectionPage_->stop();
        return;
    }
    if (controller_ == nullptr) return;
    controller_->connectionController()->stopLink();
}

void GateWindow::showPage(int index) {
    if (nav_ != nullptr && index >= 0 && index < nav_->count()) {
        nav_->setCurrentRow(index);
    }
    if (index == 2 && chatPage_ != nullptr) chatPage_->refresh();
    if (index == 4 && clipboardPage_ != nullptr) {
        clipboardPage_->requestSnapshot();
        clipboardPage_->refresh();
    }
    if (index == 5 && tilePage_ != nullptr) tilePage_->refresh();
    if (index == 6 && screenTimePage_ != nullptr) screenTimePage_->refresh();
    updateNavMessageBadge();
    QTimer::singleShot(0, this, [this]() { updateNavMessageBadge(); });
}

void GateWindow::focusChat(const QString& peer_key) {
    if (nav_ != nullptr) nav_->setCurrentRow(2);
    if (chatPage_ != nullptr) {
        chatPage_->refresh();
        chatPage_->focusConversation(peer_key);
    }
}

void GateWindow::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    updateNavMessageBadge();
}

void GateWindow::updateNavMessageBadge() {
    if (nav_ == nullptr || navMessageBadge_ == nullptr || controller_ == nullptr) return;
    auto* chat = controller_->chatController();
    if (chat == nullptr) {
        navMessageBadge_->hide();
        return;
    }
    int total = 0;
    for (const auto& conversation : chat->conversations()) total += conversation.unread_count;
    if (total <= 0) {
        navMessageBadge_->hide();
        return;
    }
    navMessageBadge_->setText(total > 99 ? QStringLiteral("99+") : QString::number(total));
    navMessageBadge_->adjustSize();
    navMessageBadge_->setFixedHeight(16);
    auto* item = nav_->item(2);
    if (item == nullptr) {
        navMessageBadge_->hide();
        return;
    }
    const QRect rect = nav_->visualItemRect(item);
    if (!rect.isValid()) {
        navMessageBadge_->hide();
        return;
    }
    const int width = std::max(18, navMessageBadge_->sizeHint().width());
    navMessageBadge_->setFixedWidth(width);
    navMessageBadge_->move(std::max(rect.left(), nav_->viewport()->width() - width - 12),
                           rect.center().y() - 8);
    navMessageBadge_->show();
    navMessageBadge_->raise();
}

void GateWindow::setDarkTheme(bool dark) {
    darkTheme_ = dark;
    applyTheme();
}

void GateWindow::wireController() {
    auto* connection = controller_->connectionController();
    connect(connection, &st::host::ConnectionController::stateChanged, this,
            [this](const QString& status) {
                appendLog(QStringLiteral("状态"), status);
                refreshControllerState();
                if (sharedPage_ != nullptr) sharedPage_->refresh();
            });
    connect(connection, &st::host::ConnectionController::linkEnded, this,
            [this](const QString& reason) {
                appendLog(QStringLiteral("断开"), reason);
            });
    connect(connection, &st::host::ConnectionController::errorOccurred, this,
            [this](const QString& message) {
                appendLog(QStringLiteral("错误"), message);
            });
    connect(controller_, &st::host::AppController::logLine, this,
            [this](const QString& line) { appendLogLine(line); });
    connect(controller_, &st::host::AppController::clipboardReady, this,
            [this](bool ok, const QString& error) {
                const QString text = ok ? QStringLiteral("剪贴板: 就绪")
                                        : QStringLiteral("剪贴板: 不可用 (%1)").arg(error);
                appendLog(QStringLiteral("剪贴板"), text);
            });
    connect(connection, &st::host::ConnectionController::lanStatusChanged, this,
            [this]() { refreshLanUi(); });
    connect(connection, &st::host::ConnectionController::lanDevicesChanged, this,
            [this]() { refreshLanUi(); });
    connect(connection, &st::host::ConnectionController::transportChanged, this,
            [this](const QString& transport) {
                const QString display = transport == QStringLiteral("lan")
                                            ? QStringLiteral("局域网 TCP")
                                            : (transport == QStringLiteral("bt")
                                                   ? QStringLiteral("蓝牙 RFCOMM")
                                                   : transport);
                refreshLanUi();
                appendLog(QStringLiteral("传输"), display.isEmpty() ? QStringLiteral("无")
                                                                     : display);
                refreshControllerState();
                if (sharedPage_ != nullptr) sharedPage_->refresh();
            });
        refreshControllerState();
    if (auto* chat = controller_->chatController()) {
        connect(chat, &st::host::ChatController::conversationsChanged, this,
                [this]() { updateNavMessageBadge(); });
        connect(chat, &st::host::ChatController::messagesChanged, this,
                [this](const QString&) { updateNavMessageBadge(); });
    }
    refreshLanUi();
    if (sharedPage_ != nullptr) sharedPage_->refresh();
    if (clipboardPage_ != nullptr) clipboardPage_->refresh();
}

void GateWindow::refreshControllerState() {
    if (controller_ == nullptr) return;
    auto* connection = controller_->connectionController();
    const auto state = connection->linkState();
    const bool connected = state == st::host::LinkState::Connected;
    const QString transport = connection->activeTransport() == QStringLiteral("lan")
                                  ? QStringLiteral("局域网 TCP")
                                  : (connection->activeTransport() == QStringLiteral("bt")
                                         ? QStringLiteral("蓝牙 RFCOMM")
                                         : QString());
    QString state_text = QStringLiteral("未连接");
    if (state == st::host::LinkState::Connecting) state_text = QStringLiteral("连接中");
    if (state == st::host::LinkState::Reconnecting) state_text = QStringLiteral("重连中");
    if (connected) state_text = QStringLiteral("已连接");

    if (titleStatusLabel_ != nullptr) {
        titleStatusLabel_->setText(
            connected && !transport.isEmpty()
                ? QStringLiteral("● 已连接 · %1").arg(transport)
                : QStringLiteral("● %1").arg(state_text));
        titleStatusLabel_->setAccessibleName(QStringLiteral("连接状态: ") + state_text);
        titleStatusLabel_->setObjectName(connected ? QStringLiteral("titleStatus")
                                                   : QStringLiteral("titleStatusOff"));
        titleStatusLabel_->style()->unpolish(titleStatusLabel_);
        titleStatusLabel_->style()->polish(titleStatusLabel_);
    }
    if (connectionPage_ != nullptr) connectionPage_->refreshState();
    if (chatPage_ != nullptr) {
        chatPage_->setLinkReady(!connection->activeTransport().isEmpty());
        chatPage_->setTransportLabel(transport);
        if (nav_ != nullptr && nav_->currentRow() == 2) {
            // 建链时 ChatSessionBridge 会 ensureConversation；页面已在消息页时需主动重查
            chatPage_->refresh();
            QTimer::singleShot(250, chatPage_, [this]() { chatPage_->refresh(); });
        }
    }
    updateNavMessageBadge();
}

void GateWindow::refreshLanUi() {
    if (controller_ == nullptr) return;
    if (settingsPage_ != nullptr) settingsPage_->refreshLan();
    if (connectionPage_ != nullptr) connectionPage_->refreshLan();
}

void GateWindow::appendLogLine(const QString& line) {
    if (logsPage_ != nullptr) logsPage_->appendLogLine(line);
}

void GateWindow::toggleTheme() {
    darkTheme_ = !darkTheme_;
    applyTheme();
}

void GateWindow::refreshWindowIcons() {
    const QColor normal = darkTheme_ ? QColor(QStringLiteral("#A8ACB6"))
                                     : QColor(QStringLiteral("#5A5D66"));
    const QColor active = darkTheme_ ? QColor(QStringLiteral("#ECEDF0"))
                                     : QColor(QStringLiteral("#17181C"));
    auto apply = [&](QPushButton* button, bool close) {
        if (button == nullptr) return;
        const QString name = button->property("iconName").toString();
        QIcon icon;
        icon.addPixmap(tintedPixmap(name, normal, 30), QIcon::Normal);
        icon.addPixmap(tintedPixmap(name, close ? QColor(Qt::white) : active, 30),
                       QIcon::Active);
        button->setIcon(icon);
    };
    apply(minButton_, false);
    apply(maxButton_, false);
    apply(closeButton_, true);
}

void GateWindow::applyTheme() {
    setStyleSheet(themeQss(darkTheme_));
    refreshWindowIcons();
    if (screenTimePage_ != nullptr) screenTimePage_->setDarkTheme(darkTheme_);
    if (connectionPage_ != nullptr) connectionPage_->setDarkTheme(darkTheme_);
    if (themeButton_ != nullptr) {
        themeButton_->setIcon(tintedIcon(darkTheme_ ? QStringLiteral("sun")
                                                   : QStringLiteral("moon"),
                                         QColor(darkTheme_ ? QStringLiteral("#E8E9ED")
                                                           : QStringLiteral("#5A5D66"))));
        themeButton_->setToolTip(darkTheme_ ? QStringLiteral("切换浅色主题")
                                            : QStringLiteral("切换深色主题"));
        themeButton_->setAccessibleName(themeButton_->toolTip());
    }
    QSettings ui_settings(QSettings::IniFormat, QSettings::UserScope,
                          QStringLiteral("SimpleTouch"), QStringLiteral("AgentUi"));
    ui_settings.setValue(QStringLiteral("dark"), darkTheme_);
}

void GateWindow::toggleRail() {
    railCollapsed_ = !railCollapsed_;
    if (rail_ != nullptr) rail_->setFixedWidth(railCollapsed_ ? kRailCollapsedWidth : kRailWidth);
    if (railGroupLabel_ != nullptr) railGroupLabel_->setVisible(!railCollapsed_);
    if (nav_ != nullptr) {
        nav_->setIconSize(railCollapsed_ ? QSize(21, 21) : QSize(18, 18));
        for (int i = 0; i < nav_->count(); ++i) {
            auto* item = nav_->item(i);
            const QString label = item->data(Qt::UserRole + 1).toString();
            item->setText(railCollapsed_ ? QString() : label);
            item->setData(Qt::AccessibleTextRole, label);
        }
    }
}

void GateWindow::appendLog(const QString& event, const QString& result) {
    if (connectionPage_ != nullptr) connectionPage_->appendActivity(event, result);
}

}  // namespace st::ui
#include "gate_window.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFontMetrics>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QGridLayout>
#include <QHeaderView>
#include <QHBoxLayout>
#include <QIcon>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QTextDocument>
#include <QTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStyle>
#include <QSvgRenderer>
#include <QTableWidget>
#include <QScrollBar>
#include <QTabWidget>
#include <QTimer>
#include <QDesktopServices>
#include <QUrl>
#include <QVBoxLayout>

#include <cstdio>
#include <algorithm>
#include <functional>
#include <utility>

#include "st/host/app_controller.h"
#include "st/host/chat/chat_controller.h"
#include "screen_time_page.h"
#include "tile_editor_page.h"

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

QString logLineHtml(const QString& line) {
    QString escaped = line.toHtmlEscaped();
    escaped.replace(QStringLiteral("[INFO]"),
                    QStringLiteral("<span style='color:#5FA8FF;'>[INFO]</span>"));
    escaped.replace(QStringLiteral("[WARN]"),
                    QStringLiteral("<span style='color:#FF9F0A;'>[WARN]</span>"));
    escaped.replace(QStringLiteral("[ERROR]"),
                    QStringLiteral("<span style='color:#FF3B30;'>[ERROR]</span>"));
    return escaped;
}

class FileDropButton : public QPushButton {
public:
    explicit FileDropButton(const QString& text, QWidget* parent = nullptr)
        : QPushButton(text, parent) {
        setAcceptDrops(true);
    }

    std::function<void(const QString&)> on_file_dropped;

protected:
    void dragEnterEvent(QDragEnterEvent* event) override {
        if (localFile(event->mimeData()) != nullptr) {
            event->acceptProposedAction();
            setDragActive(true);
            return;
        }
        QPushButton::dragEnterEvent(event);
    }

    void dragLeaveEvent(QDragLeaveEvent* event) override {
        setDragActive(false);
        QPushButton::dragLeaveEvent(event);
    }

    void dropEvent(QDropEvent* event) override {
        setDragActive(false);
        const QString* path = localFile(event->mimeData());
        if (path != nullptr && on_file_dropped) {
            on_file_dropped(*path);
            event->acceptProposedAction();
            return;
        }
        QPushButton::dropEvent(event);
    }

private:
    static const QString* localFile(const QMimeData* data) {
        static QString path;
        if (data == nullptr || !data->hasUrls()) return nullptr;
        for (const QUrl& url : data->urls()) {
            if (url.isLocalFile() && QFileInfo::exists(url.toLocalFile())) {
                path = url.toLocalFile();
                return &path;
            }
        }
        return nullptr;
    }

    void setDragActive(bool active) {
        if (property("dragActive").toBool() == active) return;
        setProperty("dragActive", active);
        style()->unpolish(this);
        style()->polish(this);
    }
};

class ChatInput : public QPlainTextEdit {
public:
    explicit ChatInput(QWidget* parent = nullptr) : QPlainTextEdit(parent) {}

    std::function<void(const QString&)> on_file_dropped;

protected:
    void insertFromMimeData(const QMimeData* source) override {
        if (source != nullptr && source->hasUrls()) {
            for (const QUrl& url : source->urls()) {
                if (url.isLocalFile() && QFileInfo::exists(url.toLocalFile())) {
                    if (on_file_dropped) on_file_dropped(url.toLocalFile());
                    return;
                }
            }
        }
        QPlainTextEdit::insertFromMimeData(source);
    }
};

short signed_low(LPARAM v) { return static_cast<short>(LOWORD(v)); }
short signed_high(LPARAM v) { return static_cast<short>(HIWORD(v)); }

QString format_size(qint64 bytes) {
    if (bytes >= 1024LL * 1024LL * 1024LL) {
        return QStringLiteral("%1 GB").arg(
            static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
    }
    if (bytes >= 1024LL * 1024LL) {
        return QStringLiteral("%1 MB").arg(static_cast<double>(bytes) / (1024.0 * 1024.0),
                                           0, 'f', 2);
    }
    if (bytes >= 1024) {
        return QStringLiteral("%1 KB").arg(static_cast<double>(bytes) / 1024.0, 0, 'f', 1);
    }
    return QStringLiteral("%1 B").arg(bytes);
}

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

QLabel* iconLabel(const QString& name, const QColor& color, int size = 20) {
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

QLabel* makeTag(const QString& text, const char* tone = "tagMuted") {
    auto* label = new QLabel(text);
    label->setObjectName(QString::fromLatin1(tone));
    label->setAccessibleName(text);
    return label;
}

QWidget* makeCardSection(QWidget* parent, const QString& title, QWidget* trailing = nullptr) {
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

QWidget* makeGroupHeader(QWidget* parent, const QString& title,
                         QWidget* trailing = nullptr) {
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

QWidget* makePage(const QString& title, const QString& subtitle, int index,
                  GateWindow* owner, bool with_header = true) {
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

QWidget* pageHeaderActions(QWidget* page) {
    return page != nullptr ? page->findChild<QWidget*>(QStringLiteral("pageHeaderActions"))
                           : nullptr;
}

void clearLayout(QLayout* layout) {
    if (layout == nullptr) return;
    while (QLayoutItem* item = layout->takeAt(0)) {
        if (QWidget* widget = item->widget()) widget->deleteLater();
        delete item;
    }
}

QString chatTransferText(st::domain::TransferState state) {
    using st::domain::TransferState;
    switch (state) {
        case TransferState::Queued: return QStringLiteral("排队中");
        case TransferState::Sending: return QStringLiteral("发送中");
        case TransferState::WaitAccept: return QStringLiteral("等待接收");
        case TransferState::Receiving: return QStringLiteral("接收中");
        case TransferState::Completed: return QStringLiteral("已完成");
        case TransferState::Failed: return QStringLiteral("失败");
        case TransferState::Cancelled: return QStringLiteral("已取消");
        case TransferState::None: break;
    }
    return QString();
}

QString chatDeliveryText(st::domain::DeliveryState state) {
    using st::domain::DeliveryState;
    switch (state) {
        case DeliveryState::Sent: return QStringLiteral("已发送");
        case DeliveryState::Delivered: return QStringLiteral("已送达");
        case DeliveryState::Failed: return QStringLiteral("发送失败");
    }
    return QString();
}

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
    if (screenTimePage_ != nullptr) screenTimePage_->setDarkTheme(darkTheme_);
    buildTray();
    if (controller_ != nullptr) {
        wireController();
        appendLog(QStringLiteral("Agent 启动"), QStringLiteral("OK"));
    } else {
        appendLog(QStringLiteral("Gate 启动"), QStringLiteral("OK"));
    }
}

bool GateWindow::trayAvailable() const {
    return QSystemTrayIcon::isSystemTrayAvailable();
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
        if (i == 2) connect(button, &QPushButton::clicked, qApp, &QCoreApplication::quit);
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
    rail_layout->addWidget(nav_, 1);

    body->addWidget(rail_);

    stack_ = new QStackedWidget(this);
    stack_->setObjectName(QStringLiteral("pageStack"));

    // 0: Connection
    {
        auto* page = makePage(QStringLiteral("连接"),
                              QStringLiteral("蓝牙 RFCOMM 与局域网 TCP 双通道；自动模式优先局域网，断线自动回退。"),
                              0, this);
        auto* layout = qobject_cast<QVBoxLayout*>(page->layout());
        auto* scroll = new QScrollArea(page);
        scroll->setObjectName(QStringLiteral("connectionScroll"));
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        auto* content = new QWidget(scroll);
        auto* column_layout = new QHBoxLayout(content);
        column_layout->setContentsMargins(0, 0, 0, 0);
        column_layout->setSpacing(18);

        auto* left = new QWidget(content);
        auto* left_layout = new QVBoxLayout(left);
        left_layout->setContentsMargins(0, 0, 0, 0);
        left_layout->setSpacing(18);
        auto* right = new QWidget(content);
        auto* right_layout = new QVBoxLayout(right);
        right_layout->setContentsMargins(0, 0, 0, 0);
        right_layout->setSpacing(18);

        // 状态主卡
        auto* hero = makeCard(page);
        hero->setObjectName(QStringLiteral("heroCard"));
        auto* hero_layout = new QVBoxLayout(hero);
        hero_layout->setContentsMargins(18, 18, 18, 18);
        hero_layout->setSpacing(14);

        auto* hero_top = new QHBoxLayout();
        hero_top->setSpacing(14);
        auto* hero_icon = iconLabel(QStringLiteral("tablet"), QColor(QStringLiteral("#3482FF")), 48);
        hero_top->addWidget(hero_icon, 0, Qt::AlignVCenter);
        auto* hero_text = new QVBoxLayout();
        hero_text->setSpacing(2);
        // 0.41.x：状态行（"● 已连接"）退役，连接状态统一由 deviceLabel_ 表达
        // （未连=等待连接/连接中/重连中，连接成功=设备名）
        deviceLabel_ = new QLabel(QStringLiteral("等待连接"), hero);
        deviceLabel_->setObjectName(QStringLiteral("deviceLabel"));
        deviceLabel_->setAccessibleName(QStringLiteral("设备: 等待连接"));
        // 设备名可能较长：可换行并允许收缩，避免长文案把左列撑宽挤掉右列
        deviceLabel_->setWordWrap(true);
        deviceLabel_->setMinimumWidth(0);
        hero_text->addWidget(deviceLabel_);
        deviceMetaLabel_ = new QLabel(
            controller_ != nullptr ? QStringLiteral("选择已配对设备后启动连接")
                                   : QStringLiteral("Phase-0 Gate 模式"),
            hero);
        deviceMetaLabel_->setObjectName(QStringLiteral("deviceMeta"));
        deviceMetaLabel_->setWordWrap(true);
        hero_text->addWidget(deviceMetaLabel_);
        hero_top->addLayout(hero_text, 1);
        connectButton_ = new QPushButton(QStringLiteral("启动连接"), hero);
        connectButton_->setObjectName(QStringLiteral("connectButton"));
        connectButton_->setAccessibleName(QStringLiteral("启动连接"));
        connectButton_->setCursor(Qt::PointingHandCursor);
        connectButton_->setMinimumWidth(104);
        hero_top->addWidget(connectButton_, 0, Qt::AlignVCenter | Qt::AlignRight);
        hero_layout->addLayout(hero_top);

        // 底部右侧：下一次退避重连的剩余时间（无待重试时留空）
        auto* hero_footer = new QHBoxLayout();
        hero_footer->setSpacing(8);
        retryLabel_ = new QLabel(QString(), hero);
        retryLabel_->setObjectName(QStringLiteral("retryText"));
        retryLabel_->setVisible(false); // 空标签不再占位，保证正文在卡内垂直居中
        retryLabel_->setAccessibleName(QStringLiteral("重试倒计时"));
        retryLabel_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        hero_footer->addStretch();
        hero_footer->addWidget(retryLabel_);
        hero_layout->addLayout(hero_footer);
        retryTimer_ = new QTimer(this);
        retryTimer_->setInterval(1000);
        connect(retryTimer_, &QTimer::timeout, this, &GateWindow::updateRetryCountdown);
        connect(connectButton_, &QPushButton::clicked, this, &GateWindow::onConnectClicked);
        left_layout->addWidget(hero);

        // 目标设备
        auto* target = makeCard(page);
        auto* target_layout = new QVBoxLayout(target);
        target_layout->setContentsMargins(0, 0, 0, 10);
        target_layout->setSpacing(0);
        target_layout->addWidget(
            makeCardSection(target, QStringLiteral("目标设备"),
                            makeTag(QStringLiteral("已配对"), "tagAccent")));
        if (controller_ != nullptr) {
            auto* form = new QWidget(target);
            auto* grid = new QGridLayout(form);
            grid->setContentsMargins(18, 0, 18, 4);
            grid->setHorizontalSpacing(16);
            grid->setVerticalSpacing(14);
            auto make_field = [form](const QString& label, QWidget* field,
                                     const QString& optional = QString()) -> QWidget* {
                auto* box = new QWidget(form);
                auto* v = new QVBoxLayout(box);
                v->setContentsMargins(0, 0, 0, 0);
                v->setSpacing(6);
                auto* head = new QHBoxLayout();
                head->setSpacing(4);
                auto* caption = new QLabel(label, box);
                caption->setObjectName(QStringLiteral("rowSub"));
                head->addWidget(caption);
                if (!optional.isEmpty()) {
                    auto* opt = new QLabel(optional, box);
                    opt->setObjectName(QStringLiteral("muted"));
                    head->addWidget(opt);
                }
                head->addStretch();
                v->addLayout(head);
                v->addWidget(field);
                return box;
            };

            deviceEdit_ = new QLineEdit(controller_->settings().device_name, form);
            deviceEdit_->setObjectName(QStringLiteral("deviceEdit"));
            deviceEdit_->setAccessibleName(QStringLiteral("目标设备"));
            deviceEdit_->setPlaceholderText(QStringLiteral("已配对蓝牙设备名"));
            addressEdit_ = new QLineEdit(controller_->settings().address, form);
            addressEdit_->setObjectName(QStringLiteral("addressEdit"));
            addressEdit_->setAccessibleName(QStringLiteral("蓝牙地址"));
            addressEdit_->setPlaceholderText(QStringLiteral("留空 = 按名称发现（可填 AA:BB:…）"));
            targetModeSeg_ = makeSegmented(
                form,
                {{QStringLiteral("自动"), QStringLiteral("auto")},
                 {QStringLiteral("仅蓝牙"), QStringLiteral("bt")},
                 {QStringLiteral("仅局域网"), QStringLiteral("lan")}},
                controller_->connectionMode(), QStringLiteral("targetModeSeg"),
                QStringLiteral("连接方式"),
                [this](const QString& mode) {
                    controller_->setConnectionMode(mode);
                    appendLog(QStringLiteral("连接方式"),
                              QStringLiteral("%1（下次启动生效）").arg(mode));
                    refreshLanUi();
                });
            reconnectSpin_ = new QSpinBox(form);
            reconnectSpin_->setObjectName(QStringLiteral("reconnectSpin"));
            reconnectSpin_->setAccessibleName(QStringLiteral("断线重连次数"));
            reconnectSpin_->setRange(0, 1000);
            reconnectSpin_->setValue(controller_->settings().reconnect_retries);
            reconnectSpin_->setSuffix(QStringLiteral(" 次"));
            grid->addWidget(make_field(QStringLiteral("设备名称"), deviceEdit_), 0, 0);
            grid->addWidget(make_field(QStringLiteral("蓝牙地址"), addressEdit_,
                                       QStringLiteral("可选")),
                            0, 1);
            grid->addWidget(make_field(QStringLiteral("连接方式"), targetModeSeg_), 1, 0);
            grid->addWidget(make_field(QStringLiteral("断线重连"), reconnectSpin_), 1, 1);
            target_layout->addWidget(form);

            auto* foot = new QWidget(target);
            auto* foot_layout = new QHBoxLayout(foot);
            foot_layout->setContentsMargins(18, 10, 18, 4);
            foot_layout->setSpacing(12);
            auto* hint = new QLabel(
                QStringLiteral("参数保存于 %LOCALAPPDATA%\\SimpleTouch\\Agent"), foot);
            hint->setObjectName(QStringLiteral("hintText"));
            foot_layout->addWidget(hint, 1);
            auto* save = new QPushButton(QStringLiteral("保存参数"), foot);
            save->setObjectName(QStringLiteral("secondary"));
            save->setAccessibleName(QStringLiteral("保存连接参数"));
            save->setCursor(Qt::PointingHandCursor);
            foot_layout->addWidget(save);
            connect(save, &QPushButton::clicked, this, [this]() {
                controller_->saveConnectionTarget(
                    deviceEdit_->text(), addressEdit_->text(), reconnectSpin_->value());
                appendLog(QStringLiteral("保存参数"), QStringLiteral("OK"));
            });
            target_layout->addWidget(foot);
        } else {
            auto* form = new QWidget(target);
            auto* form_layout = new QVBoxLayout(form);
            form_layout->setContentsMargins(18, 0, 18, 6);
            form_layout->setSpacing(8);
            auto* transport = new QComboBox(form);
            transport->setObjectName(QStringLiteral("transportCombo"));
            transport->setAccessibleName(QStringLiteral("连接方式"));
            transport->addItems({QStringLiteral("自动（优先局域网）"),
                                 QStringLiteral("仅蓝牙"), QStringLiteral("仅局域网")});
            form_layout->addWidget(transport);
            auto* lan = new QCheckBox(QStringLiteral("启用局域网直连"), form);
            lan->setObjectName(QStringLiteral("lanCheck"));
            lan->setAccessibleName(QStringLiteral("启用局域网直连"));
            lan->setChecked(true);
            form_layout->addWidget(lan);
            target_layout->addWidget(form);
        }
        left_layout->addWidget(target);

        // 最近活动
        auto* activity = makeCard(page);
        auto* activity_layout = new QVBoxLayout(activity);
        activity_layout->setContentsMargins(0, 0, 0, 12);
        activity_layout->setSpacing(0);
        auto* view_all = new QPushButton(QStringLiteral("查看全部"), activity);
        view_all->setObjectName(QStringLiteral("linkTint"));
        view_all->setAccessibleName(QStringLiteral("查看全部日志"));
        view_all->setCursor(Qt::PointingHandCursor);
        connect(view_all, &QPushButton::clicked, this, [this]() { nav_->setCurrentRow(5); });
        activity_layout->addWidget(makeCardSection(activity, QStringLiteral("最近活动"),
                                                    view_all));
        logTable_ = new QTableWidget(0, 3, activity);
        logTable_->setObjectName(QStringLiteral("logTable"));
        logTable_->setAccessibleName(QStringLiteral("运行日志"));
        logTable_->setHorizontalHeaderLabels({QStringLiteral("时间"), QStringLiteral("事件"),
                                              QStringLiteral("结果")});
        logTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
        logTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
        logTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
        logTable_->horizontalHeader()->setVisible(false);
        logTable_->verticalHeader()->setVisible(false);
        logTable_->verticalHeader()->setDefaultSectionSize(28);
        logTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        logTable_->setSelectionMode(QAbstractItemView::SingleSelection);
        logTable_->setMinimumHeight(200);
        logTable_->setShowGrid(false);
        // QTableWidget 的 contentsMargins 会被滚动区内部布局忽略，用容器包裹实现 18px 内边距
        {
            auto* log_wrap = new QWidget(activity);
            auto* log_wrap_layout = new QVBoxLayout(log_wrap);
            log_wrap_layout->setContentsMargins(18, 2, 18, 6);
            log_wrap_layout->addWidget(logTable_);
            activity_layout->addWidget(log_wrap);
        }
        left_layout->addWidget(activity);
        left_layout->addStretch(1);

        // 局域网
        auto* lan_card = makeCard(page);
        auto* lan_layout = new QVBoxLayout(lan_card);
        lan_layout->setContentsMargins(0, 0, 0, 14);
        lan_layout->setSpacing(0);
        lanStatusLabel_ = new QLabel(QStringLiteral("未启动"), lan_card);
        lanStatusLabel_->setObjectName(QStringLiteral("lanStatusLabel"));
        lanStatusLabel_->setAccessibleName(QStringLiteral("局域网状态: 未启动"));
        lanStatusLabel_->setWordWrap(true);
        lan_layout->addWidget(makeCardSection(lan_card, QStringLiteral("局域网直连"),
                                              makeTag(QStringLiteral("LAN"), "tagAccent")));
        auto* lan_body = new QWidget(lan_card);
        auto* lan_body_layout = new QVBoxLayout(lan_body);
        lan_body_layout->setContentsMargins(18, 2, 18, 0);
        lan_body_layout->setSpacing(9);
        lan_body_layout->addWidget(lanStatusLabel_);
        auto* lan_addr_row = new QHBoxLayout();
        lan_addr_row->setSpacing(10);
        lan_addr_row->addWidget(iconLabel(QStringLiteral("router"),
                                          QColor(QStringLiteral("#3482FF")), 20));
        auto* lan_addr_box = new QVBoxLayout();
        lan_addr_box->setSpacing(2);
        auto* lan_title = new QLabel(QStringLiteral("PC · TCP Server"), lan_body);
        lan_title->setObjectName(QStringLiteral("rowTitle"));
        lan_addr_box->addWidget(lan_title);
        lanAddressLabel_ = new QLabel(QString(), lan_body);
        lanAddressLabel_->setObjectName(QStringLiteral("lanAddressLabel"));
        lanAddressLabel_->setAccessibleName(QStringLiteral("局域网地址"));
        lanAddressLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
        lanAddressLabel_->setWordWrap(true);
        lan_addr_box->addWidget(lanAddressLabel_);
        lan_addr_row->addLayout(lan_addr_box, 1);
        lan_body_layout->addLayout(lan_addr_row);
        transportLabel_ = new QLabel(QStringLiteral("传输: 未连接"), lan_body);
        transportLabel_->setObjectName(QStringLiteral("transportLabel"));
        transportLabel_->setAccessibleName(QStringLiteral("当前传输"));
        lan_body_layout->addWidget(transportLabel_);

        auto* stats = new QFrame(lan_body);
        stats->setObjectName(QStringLiteral("lanStats"));
        auto* stats_layout = new QHBoxLayout(stats);
        stats_layout->setContentsMargins(12, 10, 12, 10);
        stats_layout->setSpacing(12);
        auto add_stat = [stats, stats_layout](const QString& caption, QLabel** value_out,
                                              const QString& value) {
            auto* box = new QVBoxLayout();
            box->setSpacing(3);
            auto* cap = new QLabel(caption, stats);
            cap->setObjectName(QStringLiteral("hintText"));
            box->addWidget(cap);
            auto* val = new QLabel(value, stats);
            val->setObjectName(QStringLiteral("valueText"));
            val->setTextInteractionFlags(Qt::TextSelectableByMouse);
            box->addWidget(val);
            *value_out = val;
            stats_layout->addLayout(box, 1);
        };
        add_stat(QStringLiteral("配对码"), &lanPairStatLabel_,
                 controller_ != nullptr ? controller_->lanPairCode() : QStringLiteral("—"));
        auto* discovery = new QLabel(QStringLiteral("UDP 47820"), stats);
        discovery->setObjectName(QStringLiteral("valueText"));
        auto* discovery_box = new QVBoxLayout();
        discovery_box->setSpacing(3);
        auto* discovery_cap = new QLabel(QStringLiteral("发现端口"), stats);
        discovery_cap->setObjectName(QStringLiteral("hintText"));
        discovery_box->addWidget(discovery_cap);
        discovery_box->addWidget(discovery);
        stats_layout->addLayout(discovery_box, 1);
        add_stat(QStringLiteral("已配对"), &lanPairedStatLabel_, QStringLiteral("—"));
        lan_body_layout->addWidget(stats);

        auto* lan_actions = new QHBoxLayout();
        lan_actions->setSpacing(8);
        auto* copy_code = new QPushButton(QStringLiteral("复制配对码"), lan_body);
        copy_code->setObjectName(QStringLiteral("secondary"));
        copy_code->setAccessibleName(QStringLiteral("复制配对码"));
        copy_code->setCursor(Qt::PointingHandCursor);
        auto* manage = new QPushButton(QStringLiteral("管理设备"), lan_body);
        manage->setObjectName(QStringLiteral("ghost"));
        manage->setAccessibleName(QStringLiteral("管理局域网设备"));
        manage->setCursor(Qt::PointingHandCursor);
        lan_actions->addWidget(copy_code);
        lan_actions->addWidget(manage);
        lan_actions->addStretch();
        lan_body_layout->addLayout(lan_actions);
        if (controller_ != nullptr) {
            connect(copy_code, &QPushButton::clicked, this, [this]() {
                QApplication::clipboard()->setText(controller_->lanPairCode());
                appendLog(QStringLiteral("配对码"), QStringLiteral("已复制"));
            });
        }
        connect(manage, &QPushButton::clicked, this, [this]() { nav_->setCurrentRow(1); });

        auto* lan_hint = new QLabel(
            QStringLiteral("UDP 47820 发现 · 配对码与设备簿在「设置」页管理"), lan_body);
        lan_hint->setObjectName(QStringLiteral("hintText"));
        lan_hint->setWordWrap(true);
        lan_body_layout->addWidget(lan_hint);
        lan_layout->addWidget(lan_body);
        right_layout->addWidget(lan_card);

        // 能力概览
        auto* caps = makeCard(page);
        auto* caps_layout = new QVBoxLayout(caps);
        caps_layout->setContentsMargins(0, 0, 0, 8);
        caps_layout->setSpacing(0);
        caps_layout->addWidget(makeCardSection(caps, QStringLiteral("能力概览")));
        auto* bt_status = new QLabel(QStringLiteral("可用"), caps);
        bt_status->setObjectName(QStringLiteral("tagOk"));
        caps_layout->addWidget(makeRow(caps, QStringLiteral("bt"),
                                       QColor(QStringLiteral("#3482FF")),
                                       QStringLiteral("蓝牙 RFCOMM"),
                                       QStringLiteral("SPP 串行端口"), bt_status));
        capLanLabel_ = new QLabel(QStringLiteral("未启动"), caps);
        capLanLabel_->setObjectName(QStringLiteral("rowSub"));
        caps_layout->addWidget(makeDivider(caps));
        caps_layout->addWidget(makeRow(caps, QStringLiteral("wifi"),
                                       QColor(QStringLiteral("#A66BFF")),
                                       QStringLiteral("局域网 TCP"),
                                       QStringLiteral("TCP 47821 · UDP 发现"), capLanLabel_));
        if (controller_ == nullptr) {
            auto* build_label = new QLabel(QStringLiteral("Phase-0 Gate OK"), caps);
            build_label->setObjectName(QStringLiteral("buildLabel"));
            build_label->setAccessibleName(QStringLiteral("Phase-0 Gate OK"));
            caps_layout->addWidget(makeDivider(caps));
            caps_layout->addWidget(makeRow(caps, QStringLiteral("activity"),
                                           QColor(QStringLiteral("#8A8D96")),
                                           QStringLiteral("构建"),
                                           QStringLiteral("Qt Gate 模式"), build_label));
        }
        if (controller_ != nullptr) {
            gamepadLabel_ = new QLabel(
                controller_->gamepadAvailable() ? QStringLiteral("可用")
                                                : QStringLiteral("不可用"),
                caps);
            gamepadLabel_->setObjectName(QStringLiteral("rowSub"));
            gamepadLabel_->setAccessibleName(QStringLiteral("手柄: ") + gamepadLabel_->text());
            caps_layout->addWidget(makeDivider(caps));
            caps_layout->addWidget(makeRow(caps, QStringLiteral("gamepad"),
                                           QColor(QStringLiteral("#FF9F0A")),
                                           QStringLiteral("ViGEm 虚拟手柄"),
                                           QStringLiteral("16 键 + 左摇杆轴"), gamepadLabel_));
            capAudioLabel_ = new QLabel(QStringLiteral("检测中"), caps);
            capAudioLabel_->setObjectName(QStringLiteral("rowSub"));
            caps_layout->addWidget(makeDivider(caps));
            caps_layout->addWidget(makeRow(caps, QStringLiteral("audio"),
                                           QColor(QStringLiteral("#FF5C8A")),
                                           QStringLiteral("AAC 音频 / 麦克风"),
                                           QStringLiteral("MF AAC-LC"), capAudioLabel_));
        }
        right_layout->addWidget(caps);

        // 首次配对提示
        auto* tip = new QFrame(page);
        tip->setObjectName(QStringLiteral("tipCard"));
        auto* tip_shadow = new QGraphicsDropShadowEffect(tip);
        tip_shadow->setBlurRadius(18);
        tip_shadow->setOffset(0, 5);
        tip_shadow->setColor(QColor(52, 130, 255, 22));
        tip->setGraphicsEffect(tip_shadow);
        auto* tip_layout = new QHBoxLayout(tip);
        tip_layout->setContentsMargins(16, 14, 16, 14);
        tip_layout->setSpacing(12);
        tip_layout->addWidget(iconLabel(QStringLiteral("info"),
                                        QColor(QStringLiteral("#3482FF")), 18),
                              0, Qt::AlignTop);
        auto* tip_text = new QVBoxLayout();
        tip_text->setSpacing(3);
        auto* tip_title = new QLabel(QStringLiteral("首次配对要点"), tip);
        tip_title->setObjectName(QStringLiteral("rowTitle"));
        tip_text->addWidget(tip_title);
        auto* tip_body = new QLabel(
            QStringLiteral("自定义 RFCOMM 服务需在手机端监听时配对；由手机发起配对，"
                           "SDP 记录才会进入 Windows 缓存。"),
            tip);
        tip_body->setObjectName(QStringLiteral("rowSub"));
        tip_body->setWordWrap(true);
        tip_text->addWidget(tip_body);
        tip_layout->addLayout(tip_text, 1);
        right_layout->addWidget(tip);
        right_layout->addStretch(1);

        column_layout->addWidget(left, 3);
        column_layout->addWidget(right, 2);
        scroll->setWidget(content);
        layout->addWidget(scroll, 1);
        stack_->addWidget(page);
    }

    // 1: Settings
    {
        auto* page = makePage(QStringLiteral("设置"), QString(), 1, this, false);
        auto* scroll = new QScrollArea(page);
        scroll->setObjectName(QStringLiteral("settingsScroll"));
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        auto* content = new QWidget(scroll);
        auto* columns = new QHBoxLayout(content);
        columns->setContentsMargins(0, 0, 0, 0);
        columns->setSpacing(18);
        auto* left = new QWidget(content);
        auto* left_layout = new QVBoxLayout(left);
        left_layout->setContentsMargins(0, 0, 0, 0);
        left_layout->setSpacing(8);
        auto* right = new QWidget(content);
        auto* right_layout = new QVBoxLayout(right);
        right_layout->setContentsMargins(0, 0, 0, 0);
        right_layout->setSpacing(8);
        columns->addWidget(left, 1);
        columns->addWidget(right, 1);
        scroll->setWidget(content);
        qobject_cast<QVBoxLayout*>(page->layout())->addWidget(scroll, 1);

        // 输入与指针
        left_layout->addWidget(makeGroupHeader(content, QStringLiteral("输入与指针")));
        auto* pointer_card = makeCard(content);
        auto* pointer_layout = new QVBoxLayout(pointer_card);
        pointer_layout->setContentsMargins(0, 8, 0, 14);
        pointer_layout->setSpacing(0);
        auto* sensitivity_row = new QWidget(pointer_card);
        auto* sensitivity_layout = new QVBoxLayout(sensitivity_row);
        sensitivity_layout->setContentsMargins(18, 6, 18, 10);
        sensitivity_layout->setSpacing(8);
        auto* sensitivity_head = new QHBoxLayout();
        sensitivity_head->setSpacing(12);
        sensitivity_head->addWidget(iconLabel(QStringLiteral("gauge"),
                                              QColor(QStringLiteral("#3482FF"))));
        auto* sensitivity_text = new QVBoxLayout();
        sensitivity_text->setSpacing(2);
        auto* sensitivity_title = new QLabel(QStringLiteral("指针灵敏度"), sensitivity_row);
        sensitivity_title->setObjectName(QStringLiteral("rowTitle"));
        sensitivity_text->addWidget(sensitivity_title);
        auto* sensitivity_sub = new QLabel(QStringLiteral("Windows 指针加速开启时建议调低"),
                                           sensitivity_row);
        sensitivity_sub->setObjectName(QStringLiteral("rowSub"));
        sensitivity_text->addWidget(sensitivity_sub);
        sensitivity_head->addLayout(sensitivity_text, 1);
        auto* sensitivity_value = new QLabel(QStringLiteral("1.0×"), sensitivity_row);
        sensitivity_value->setObjectName(QStringLiteral("valueText"));
        sensitivity_head->addWidget(sensitivity_value);
        sensitivity_layout->addLayout(sensitivity_head);
        sensitivity_ = new QSlider(Qt::Horizontal, sensitivity_row);
        sensitivity_->setObjectName(QStringLiteral("sensitivitySlider"));
        sensitivity_->setAccessibleName(QStringLiteral("指针灵敏度"));
        sensitivity_->setRange(10, 300);
        sensitivity_->setValue(controller_ != nullptr
                                   ? static_cast<int>(controller_->settings().move_scale * 100.0)
                                   : 100);
        sensitivity_layout->addWidget(sensitivity_);
        pointer_layout->addWidget(sensitivity_row);
        if (controller_ != nullptr) {
            connect(sensitivity_, &QSlider::valueChanged, this,
                    [this, sensitivity_value](int value) {
                        sensitivity_value->setText(
                            QStringLiteral("%1×").arg(static_cast<double>(value) / 100.0, 0,
                                                      'f', 1));
                        controller_->setMoveScale(static_cast<double>(value) / 100.0);
                    });
        }
        pointer_layout->addWidget(makeDivider(pointer_card));
        auto* phone_hint = makeRow(pointer_card, QStringLiteral("info"),
                                   QColor(QStringLiteral("#8A8D96")),
                                   QStringLiteral("手机端手势参数"),
                                   QStringLiteral("自然滚动 / 滚动阈值 / 音效震动在手机「设置」页调整"),
                                   makeTag(QStringLiteral("手机端"), "tagMuted"));
        pointer_layout->addWidget(phone_hint);
        left_layout->addWidget(pointer_card);
        left_layout->addSpacing(10);

        // 音频
        left_layout->addWidget(makeGroupHeader(
            content, QStringLiteral("音频输出"),
            makeTag(controller_ != nullptr && controller_->audioAvailable()
                        ? QStringLiteral("AAC 可用")
                        : QStringLiteral("AAC 不可用"),
                    controller_ != nullptr && controller_->audioAvailable() ? "tagOk"
                                                                            : "tagWarn")));
        auto* audio_card = makeCard(content);
        auto* audio_layout = new QVBoxLayout(audio_card);
        audio_layout->setContentsMargins(0, 8, 0, 14);
        audio_layout->setSpacing(0);
        auto* audio_status = new QLabel(
            controller_ != nullptr
                ? QStringLiteral("AAC 编码器: %1 · 当前驱动输出: %2")
                      .arg(controller_->audioAvailable() ? QStringLiteral("可用")
                                                         : QStringLiteral("不可用"))
                      .arg(controller_->audioActiveVirtualName().isEmpty()
                               ? QStringLiteral("未接管")
                               : controller_->audioActiveVirtualName())
                : QStringLiteral("Gate 模式"),
            audio_card);
        audio_status->setObjectName(QStringLiteral("audioStatusLabel"));
        audio_status->setAccessibleName(QStringLiteral("音频状态"));
        audio_status->setWordWrap(true);
        audio_status->setContentsMargins(18, 4, 18, 8);
        audio_layout->addWidget(audio_status);

        const QString audio_mode_value =
            controller_ != nullptr ? controller_->audioOutputMode() : QStringLiteral("mirror");
        auto* audio_mode = makeSegmented(
            audio_card,
            {{QStringLiteral("镜像"), QStringLiteral("mirror")},
             {QStringLiteral("驱动"), QStringLiteral("driver")}},
            audio_mode_value, QStringLiteral("audioModeCombo"), QStringLiteral("音频输出模式"),
            controller_ != nullptr
                ? std::function<void(const QString&)>([this](const QString& mode) {
                      controller_->setAudioOutputMode(mode);
                  })
                : std::function<void(const QString&)>());
        audio_layout->addWidget(makeSegmentedRow(
            audio_card, QStringLiteral("audio"), QColor(QStringLiteral("#FF5C8A")),
            QStringLiteral("输出模式"),
            QStringLiteral("镜像：PC 与手机同时出声 · 驱动：手机成为 PC 声卡"),
            audio_mode));
        audio_layout->addWidget(makeDivider(audio_card));

        auto* audio_bitrate = new QComboBox(audio_card);
        audio_bitrate->setObjectName(QStringLiteral("audioBitrateCombo"));
        audio_bitrate->setAccessibleName(QStringLiteral("音频码率"));
        for (const int kbps : {96, 128, 192, 256}) {
            audio_bitrate->addItem(QStringLiteral("%1 kbps").arg(kbps), kbps);
        }
        {
            const QSignalBlocker blocker(audio_bitrate);
            int bitrate_index = controller_ != nullptr
                                    ? audio_bitrate->findData(controller_->audioBitrateKbps())
                                    : 1;
            if (bitrate_index < 0) bitrate_index = 0;
            audio_bitrate->setCurrentIndex(bitrate_index);
        }
        audio_layout->addWidget(
            makeFieldRow(audio_card, QStringLiteral("音频码率"), audio_bitrate));

        auto* virtual_combo = new QComboBox(audio_card);
        virtual_combo->setObjectName(QStringLiteral("audioVirtualCombo"));
        virtual_combo->setAccessibleName(QStringLiteral("虚拟声卡"));
        virtual_combo->addItem(QStringLiteral("自动选择（第一个虚拟声卡）"), QString());
        if (controller_ != nullptr) {
            const auto render_endpoints = controller_->audioRenderEndpoints();
            const QString preferred = controller_->audioVirtualDevice();
            int selected_virtual = 0;
            for (const auto& endpoint : render_endpoints) {
                const QString label =
                    QStringLiteral("%1%2")
                        .arg(endpoint.suspected_virtual ? QStringLiteral("[虚拟] ")
                                                        : QString())
                        .arg(endpoint.display_name);
                virtual_combo->addItem(label, endpoint.id);
                const int index = virtual_combo->count() - 1;
                if (!preferred.isEmpty() &&
                    (endpoint.id.compare(preferred, Qt::CaseInsensitive) == 0 ||
                     endpoint.friendly_name.contains(preferred, Qt::CaseInsensitive) ||
                     endpoint.interface_name.contains(preferred, Qt::CaseInsensitive))) {
                    selected_virtual = index;
                }
            }
            const QSignalBlocker blocker(virtual_combo);
            virtual_combo->setCurrentIndex(selected_virtual);
        }
        audio_layout->addWidget(
            makeFieldRow(audio_card, QStringLiteral("虚拟声卡"), virtual_combo));
        auto* audio_hint = new QLabel(
            QStringLiteral("镜像模式直接采集默认输出；驱动模式切默认输出到虚拟声卡并采集，"
                           "停止音频/断线时自动还原。文件互传期间自动挂起。"),
            audio_card);
        audio_hint->setObjectName(QStringLiteral("hintText"));
        audio_hint->setWordWrap(true);
        audio_hint->setContentsMargins(18, 8, 18, 4);
        audio_layout->addWidget(audio_hint);
        if (controller_ != nullptr) {
            connect(audio_bitrate, qOverload<int>(&QComboBox::currentIndexChanged), this,
                    [this, audio_bitrate](int index) {
                        controller_->setAudioBitrate(audio_bitrate->itemData(index).toInt());
                    });
            connect(virtual_combo, qOverload<int>(&QComboBox::currentIndexChanged), this,
                    [this, virtual_combo](int index) {
                        controller_->setAudioVirtualDevice(
                            virtual_combo->itemData(index).toString());
                    });
        }
        left_layout->addWidget(audio_card);
        left_layout->addSpacing(10);

        // 麦克风
        left_layout->addWidget(makeGroupHeader(content, QStringLiteral("麦克风输入"),
                                               makeTag(QStringLiteral("需 VB-CABLE"),
                                                       "tagWarn")));
        auto* mic_card = makeCard(content);
        auto* mic_layout = new QVBoxLayout(mic_card);
        mic_layout->setContentsMargins(0, 8, 0, 14);
        mic_layout->setSpacing(0);
        auto* mic_status = new QLabel(
            controller_ != nullptr
                ? QStringLiteral("AAC 解码器: %1 · 手机上行渲染: %2")
                      .arg(controller_->micAvailable() ? QStringLiteral("可用")
                                                       : QStringLiteral("不可用"))
                      .arg(controller_->micActiveRenderName().isEmpty()
                               ? QStringLiteral("未激活")
                               : controller_->micActiveRenderName())
                : QStringLiteral("Gate 模式"),
            mic_card);
        mic_status->setObjectName(QStringLiteral("micStatusLabel"));
        mic_status->setAccessibleName(QStringLiteral("麦克风状态"));
        mic_status->setWordWrap(true);
        mic_status->setContentsMargins(18, 4, 18, 8);
        mic_layout->addWidget(mic_status);

        auto* mic_auto = new QCheckBox(mic_card);
        mic_auto->setObjectName(QStringLiteral("micAutoCheck"));
        mic_auto->setAccessibleName(QStringLiteral("自动接管默认录音设备"));
        mic_auto->setChecked(controller_ != nullptr && controller_->micAutoTakeover());
        mic_layout->addWidget(makeRow(
            mic_card, QStringLiteral("mic"), QColor(QStringLiteral("#35C759")),
            QStringLiteral("自动接管默认录音设备"),
            QStringLiteral("会议软件直接收到手机麦克风"), mic_auto));

        auto* mic_render = new QComboBox(mic_card);
        mic_render->setObjectName(QStringLiteral("micRenderCombo"));
        mic_render->setAccessibleName(QStringLiteral("手机麦克风渲染端点"));
        mic_render->addItem(QStringLiteral("自动选择（第一个虚拟声卡）"), QString());
        auto* mic_capture = new QComboBox(mic_card);
        mic_capture->setObjectName(QStringLiteral("micCaptureCombo"));
        mic_capture->setAccessibleName(QStringLiteral("配对录音端点"));
        mic_capture->addItem(QStringLiteral("自动按名称配对（CABLE Output）"), QString());
        if (controller_ != nullptr) {
            for (const auto& endpoint : controller_->audioRenderEndpoints()) {
                const QString label =
                    QStringLiteral("%1%2")
                        .arg(endpoint.suspected_virtual ? QStringLiteral("[虚拟] ")
                                                        : QString())
                        .arg(endpoint.display_name);
                mic_render->addItem(label, endpoint.id);
            }
            const QString mic_render_pref = controller_->micPreferredRender();
            if (!mic_render_pref.isEmpty()) {
                for (int i = 0; i < mic_render->count(); ++i) {
                    if (mic_render->itemData(i).toString().compare(mic_render_pref,
                                                                   Qt::CaseInsensitive) == 0) {
                        mic_render->setCurrentIndex(i);
                        break;
                    }
                }
            }
            for (const auto& endpoint : controller_->audioCaptureEndpoints()) {
                const QString label =
                    QStringLiteral("%1%2")
                        .arg(endpoint.suspected_virtual ? QStringLiteral("[虚拟] ")
                                                        : QString())
                        .arg(endpoint.display_name);
                mic_capture->addItem(label, endpoint.id);
            }
            const QString mic_capture_pref = controller_->micPreferredCapture();
            if (!mic_capture_pref.isEmpty()) {
                for (int i = 0; i < mic_capture->count(); ++i) {
                    if (mic_capture->itemData(i).toString().compare(
                            mic_capture_pref, Qt::CaseInsensitive) == 0) {
                        mic_capture->setCurrentIndex(i);
                        break;
                    }
                }
            }
            connect(mic_auto, &QCheckBox::toggled, this, [this](bool checked) {
                controller_->setMicAutoTakeover(checked);
            });
            connect(mic_render, qOverload<int>(&QComboBox::currentIndexChanged), this,
                    [this, mic_render, mic_capture](int) {
                        controller_->setMicPreferredEndpoints(
                            mic_render->currentData().toString(),
                            mic_capture->currentData().toString());
                    });
            connect(mic_capture, qOverload<int>(&QComboBox::currentIndexChanged), this,
                    [this, mic_render, mic_capture](int) {
                        controller_->setMicPreferredEndpoints(
                            mic_render->currentData().toString(),
                            mic_capture->currentData().toString());
                    });
        }
        mic_layout->addWidget(
            makeFieldRow(mic_card, QStringLiteral("渲染端点"), mic_render));
        mic_layout->addWidget(
            makeFieldRow(mic_card, QStringLiteral("录音端点"), mic_capture));
        auto* mic_hint = new QLabel(
            QStringLiteral("手机「音频 → 开启麦克风」后，AAC 流经此服务解码并写入虚拟声卡；"
                           "会议软件选择 CABLE Output。与音频驱动模式同用一张声卡时会被拒绝。"),
            mic_card);
        mic_hint->setObjectName(QStringLiteral("hintText"));
        mic_hint->setWordWrap(true);
        mic_hint->setContentsMargins(18, 8, 18, 4);
        mic_layout->addWidget(mic_hint);
        left_layout->addWidget(mic_card);
        left_layout->addStretch(1);

        // 局域网
        right_layout->addWidget(makeGroupHeader(
            content, QStringLiteral("局域网直连"),
            makeTag(controller_ != nullptr && controller_->lanListening()
                        ? QStringLiteral("运行中")
                        : QStringLiteral("未启动"),
                    controller_ != nullptr && controller_->lanListening() ? "tagOk"
                                                                          : "tagMuted")));
        auto* lan_card = makeCard(content);
        auto* lan_layout = new QVBoxLayout(lan_card);
        lan_layout->setContentsMargins(0, 8, 0, 14);
        lan_layout->setSpacing(0);
        modeSeg_ = makeSegmented(
            lan_card,
            {{QStringLiteral("自动"), QStringLiteral("auto")},
             {QStringLiteral("仅蓝牙"), QStringLiteral("bt")},
             {QStringLiteral("仅局域网"), QStringLiteral("lan")}},
            controller_ != nullptr ? controller_->connectionMode() : QStringLiteral("auto"),
            QStringLiteral("modeCombo"), QStringLiteral("连接方式"),
            controller_ != nullptr
                ? std::function<void(const QString&)>([this](const QString& mode) {
                      controller_->setConnectionMode(mode);
                      appendLog(QStringLiteral("连接方式"),
                                QStringLiteral("%1（下次启动生效）").arg(mode));
                      refreshLanUi();
                  })
                : std::function<void(const QString&)>());
        lan_layout->addWidget(makeSegmentedRow(
            lan_card, QStringLiteral("router"), QColor(QStringLiteral("#3482FF")),
            QStringLiteral("连接方式"),
            QStringLiteral("自动模式下优先局域网，断开后回退蓝牙"), modeSeg_));
        lan_layout->addWidget(makeDivider(lan_card));

        lanServerCheck_ = new QCheckBox(lan_card);
        lanServerCheck_->setObjectName(QStringLiteral("lanServerCheck"));
        lanServerCheck_->setAccessibleName(QStringLiteral("启用局域网服务"));
        lanServerCheck_->setChecked(controller_ == nullptr || controller_->lanServerEnabled());
        lan_layout->addWidget(makeRow(
            lan_card, QStringLiteral("server"), QColor(QStringLiteral("#3482FF")),
            QStringLiteral("启用局域网服务"), QStringLiteral("TCP 47821 · 串行认证"),
            lanServerCheck_));

        lanDiscoveryCheck_ = new QCheckBox(lan_card);
        lanDiscoveryCheck_->setObjectName(QStringLiteral("lanDiscoveryCheck"));
        lanDiscoveryCheck_->setAccessibleName(QStringLiteral("允许被附近设备发现"));
        lanDiscoveryCheck_->setChecked(controller_ == nullptr || controller_->lanDiscoveryEnabled());
        lan_layout->addWidget(makeRow(
            lan_card, QStringLiteral("wifi"), QColor(QStringLiteral("#3482FF")),
            QStringLiteral("允许被附近设备发现"), QStringLiteral("UDP 47820 · 60 s 周期扫描"),
            lanDiscoveryCheck_));
        if (controller_ != nullptr) {
            connect(lanServerCheck_, &QCheckBox::toggled, this, [this](bool enabled) {
                controller_->setLanServerEnabled(enabled);
                refreshLanUi();
            });
            connect(lanDiscoveryCheck_, &QCheckBox::toggled, this, [this](bool enabled) {
                controller_->setLanDiscoveryEnabled(enabled);
                refreshLanUi();
            });
        }

        lanPortSpin_ = new QSpinBox(lan_card);
        lanPortSpin_->setObjectName(QStringLiteral("lanPortSpin"));
        lanPortSpin_->setAccessibleName(QStringLiteral("局域网 TCP 端口"));
        lanPortSpin_->setRange(1, 65535);
        lanPortSpin_->setValue(controller_ != nullptr ? controller_->lanConfiguredPort() : 47821);
        lanPortSpin_->setFixedWidth(150);
        // 与下方配对码行同构：label + 控件左对齐 + 尾部留白；
        // 不用 makeFieldRow（stretch 会把固定宽度控件居中悬在行中间）
        {
            auto* port_row = new QWidget(lan_card);
            auto* port_layout = new QHBoxLayout(port_row);
            port_layout->setContentsMargins(18, 10, 18, 10);
            port_layout->setSpacing(12);
            auto* port_label = new QLabel(QStringLiteral("TCP 端口"), port_row);
            port_label->setObjectName(QStringLiteral("rowSub"));
            port_label->setAccessibleName(QStringLiteral("TCP 端口"));
            port_label->setFixedWidth(88);
            port_layout->addWidget(port_label);
            port_layout->addWidget(lanPortSpin_);
            port_layout->addStretch();
            lan_layout->addWidget(port_row);
        }
        if (controller_ != nullptr) {
            connect(lanPortSpin_, qOverload<int>(&QSpinBox::valueChanged), this,
                    [this](int port) {
                        if (!controller_->setLanPort(port)) {
                            appendLog(QStringLiteral("局域网端口"),
                                      QStringLiteral("无效: %1").arg(port));
                        }
                        refreshLanUi();
                    });
        }

        auto* code_row = new QWidget(lan_card);
        auto* code_layout = new QHBoxLayout(code_row);
        code_layout->setContentsMargins(18, 10, 18, 10);
        code_layout->setSpacing(10);
        auto* code_label = new QLabel(QStringLiteral("配对码"), code_row);
        code_label->setObjectName(QStringLiteral("rowSub"));
        code_label->setFixedWidth(88);
        pairCodeEdit_ = new QLineEdit(
            controller_ != nullptr ? controller_->lanPairCode() : QString(), code_row);
        pairCodeEdit_->setObjectName(QStringLiteral("pairCodeEdit"));
        pairCodeEdit_->setAccessibleName(QStringLiteral("局域网配对码"));
        pairCodeEdit_->setMaxLength(32);
        pairGenerateButton_ = new QPushButton(QStringLiteral("随机生成"), code_row);
        pairGenerateButton_->setObjectName(QStringLiteral("secondary"));
        pairGenerateButton_->setAccessibleName(QStringLiteral("随机生成配对码"));
        pairGenerateButton_->setCursor(Qt::PointingHandCursor);
        code_layout->addWidget(code_label);
        code_layout->addWidget(pairCodeEdit_, 1);
        code_layout->addWidget(pairGenerateButton_);
        lan_layout->addWidget(code_row);
        if (controller_ != nullptr) {
            connect(pairCodeEdit_, &QLineEdit::editingFinished, this, [this]() {
                QString error;
                if (!controller_->setLanPairCode(pairCodeEdit_->text(), &error)) {
                    appendLog(QStringLiteral("配对码"), error);
                    pairCodeEdit_->setText(controller_->lanPairCode());
                } else {
                    appendLog(QStringLiteral("配对码"), QStringLiteral("已保存"));
                }
                refreshLanUi();
            });
            connect(pairGenerateButton_, &QPushButton::clicked, this, [this]() {
                const QString code = controller_->regenerateLanPairCode();
                pairCodeEdit_->setText(code);
                appendLog(QStringLiteral("配对码"), QStringLiteral("已随机生成"));
                refreshLanUi();
            });
        }

        lanPairedList_ = new QListWidget(lan_card);
        lanPairedList_->setObjectName(QStringLiteral("lanPairedList"));
        lanPairedList_->setAccessibleName(QStringLiteral("已配对局域网设备"));
        lanPairedList_->setMaximumHeight(92);
        lan_layout->addWidget(makeDivider(lan_card));
        auto* paired_title = new QLabel(QStringLiteral("已配对设备（最多 8 个）"), lan_card);
        paired_title->setObjectName(QStringLiteral("rowSub"));
        paired_title->setContentsMargins(18, 8, 18, 4);
        lan_layout->addWidget(paired_title);
        lanPairedList_->setContentsMargins(10, 0, 10, 0);
        lan_layout->addWidget(lanPairedList_);
        lanRemoveButton_ = new QPushButton(QStringLiteral("移除所选设备"), lan_card);
        lanRemoveButton_->setObjectName(QStringLiteral("secondary"));
        lanRemoveButton_->setAccessibleName(QStringLiteral("移除所选局域网设备"));
        lanRemoveButton_->setEnabled(false);
        lanRemoveButton_->setCursor(Qt::PointingHandCursor);
        auto* paired_actions = new QHBoxLayout();
        paired_actions->setContentsMargins(18, 8, 18, 6);
        paired_actions->addWidget(lanRemoveButton_);
        paired_actions->addStretch();
        lan_layout->addLayout(paired_actions);
        if (controller_ != nullptr) {
            connect(lanPairedList_, &QListWidget::itemSelectionChanged, this, [this]() {
                lanRemoveButton_->setEnabled(lanPairedList_->currentItem() != nullptr);
            });
            connect(lanRemoveButton_, &QPushButton::clicked, this, [this]() {
                auto* item = lanPairedList_->currentItem();
                if (item == nullptr) return;
                const QString id = item->data(Qt::UserRole).toString();
                controller_->removeLanPairedDevice(id);
                appendLog(QStringLiteral("移除局域网设备"), item->text());
                refreshLanUi();
            });
        }
        right_layout->addWidget(lan_card);
        right_layout->addSpacing(10);

        // 配置文件
        right_layout->addWidget(makeGroupHeader(content, QStringLiteral("配置文件")));
        auto* config_card = makeCard(content);
        auto* config_layout = new QVBoxLayout(config_card);
        config_layout->setContentsMargins(0, 8, 0, 12);
        config_layout->setSpacing(0);
        configDirLabel_ = new QLabel(
            controller_ != nullptr
                ? QDir::toNativeSeparators(controller_->configDir())
                : QStringLiteral("Gate 模式"),
            config_card);
        configDirLabel_->setObjectName(QStringLiteral("configDirLabel"));
        configDirLabel_->setAccessibleName(QStringLiteral("配置目录"));
        configDirLabel_->setWordWrap(true);
        auto* open_config = new QPushButton(QStringLiteral("打开"), config_card);
        open_config->setObjectName(QStringLiteral("settingsOpenConfigButton"));
        open_config->setAccessibleName(QStringLiteral("打开配置文件夹"));
        open_config->setCursor(Qt::PointingHandCursor);
        connect(open_config, &QPushButton::clicked, this,
                [this]() {
                    if (controller_ != nullptr) controller_->openConfigFolder();
                });
        auto* config_row = new QWidget(config_card);
        auto* config_row_layout = new QHBoxLayout(config_row);
        config_row_layout->setContentsMargins(18, 10, 18, 10);
        config_row_layout->setSpacing(12);
        config_row_layout->addWidget(iconLabel(QStringLiteral("folder-open"),
                                               QColor(QStringLiteral("#FF9F0A"))));
        auto* config_text = new QVBoxLayout();
        config_text->setSpacing(2);
        auto* config_title = new QLabel(QStringLiteral("配置目录"), config_row);
        config_title->setObjectName(QStringLiteral("rowTitle"));
        config_text->addWidget(config_title);
        config_text->addWidget(configDirLabel_);
        config_row_layout->addLayout(config_text, 1);
        config_row_layout->addWidget(open_config);
        config_layout->addWidget(config_row);
        auto* caps = new QLabel(
            controller_ != nullptr
                ? QStringLiteral("%1 个预设 · 手柄 %2")
                      .arg(controller_->hotkeyCount())
                      .arg(controller_->gamepadAvailable() ? QStringLiteral("可用")
                                                           : QStringLiteral("不可用"))
                : QStringLiteral("Phase-0 Gate"),
            config_card);
        caps->setObjectName(QStringLiteral("capabilityLabel"));
        caps->setAccessibleName(QStringLiteral("能力概览"));
        config_layout->addWidget(makeDivider(config_card));
        config_layout->addWidget(makeRow(config_card, QStringLiteral("tune"),
                                         QColor(QStringLiteral("#8A8D96")),
                                         QStringLiteral("热键预设"), QStringLiteral("hotkeys.json 可热重载"),
                                         caps));
        right_layout->addWidget(config_card);
        right_layout->addSpacing(10);

        // 关于
        right_layout->addWidget(makeGroupHeader(content, QStringLiteral("关于")));
        auto* about_card = makeCard(content);
        auto* about_layout = new QVBoxLayout(about_card);
        about_layout->setContentsMargins(0, 8, 0, 12);
        about_layout->setSpacing(0);
        about_layout->addWidget(makeRow(
            about_card, QStringLiteral("info"), QColor(QStringLiteral("#8A8D96")),
            QStringLiteral("版本"), QStringLiteral("Windows 10 19044+ · Qt 6.8.3"),
            makeTag(QStringLiteral("0.44.0"), "tagMuted")));
        right_layout->addWidget(about_card);
        right_layout->addStretch(1);

        stack_->addWidget(page);
    }

    // 2: Messages
    {
        auto* page = makePage(QStringLiteral("消息"), QString(), 2, this, false);
        auto* layout = qobject_cast<QVBoxLayout*>(page->layout());
        auto* columns = new QHBoxLayout();
        columns->setContentsMargins(0, 0, 0, 0);
        columns->setSpacing(14);

        auto* list_card = makeCard(page);
        auto* list_layout = new QVBoxLayout(list_card);
        list_layout->setContentsMargins(0, 0, 0, 0);
        list_layout->setSpacing(0);

        chatConversations_ = new QListWidget(list_card);
        chatConversations_->setObjectName(QStringLiteral("chatConversations"));
        chatConversations_->setAccessibleName(QStringLiteral("会话列表"));
        chatConversations_->setFrameShape(QFrame::NoFrame);
        chatConversations_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        chatConversations_->setMinimumWidth(280);
        chatConversations_->setMaximumWidth(340);
        list_layout->addWidget(chatConversations_, 1);
        columns->addWidget(list_card);
        connect(chatConversations_, &QListWidget::currentRowChanged, this, [this](int row) {
            if (row < 0 || chatConversations_ == nullptr) return;
            auto* item = chatConversations_->item(row);
            if (item == nullptr) return;
            selectChatPeer(item->data(Qt::UserRole).toString(),
                           item->data(Qt::UserRole + 1).toString(), true);
        });

        auto* right = makeCard(page);
        auto* right_layout = new QVBoxLayout(right);
        right_layout->setContentsMargins(18, 14, 18, 14);
        right_layout->setSpacing(8);

        auto* peer_row = new QHBoxLayout();
        peer_row->setSpacing(8);
        auto* peer_text = new QVBoxLayout();
        peer_text->setSpacing(2);
        chatPeerName_ = new QLabel(QStringLiteral("未选择会话"), right);
        chatPeerName_->setObjectName(QStringLiteral("chatPeerName"));
        chatPeerName_->setAccessibleName(QStringLiteral("当前会话: 未选择"));
        peer_text->addWidget(chatPeerName_);
        chatPeerMeta_ = new QLabel(QStringLiteral("连接手机后，从左侧选择会话或等待新消息"),
                                   right);
        chatPeerMeta_->setObjectName(QStringLiteral("chatPeerMeta"));
        chatPeerMeta_->setAccessibleName(QStringLiteral("会话状态"));
        peer_text->addWidget(chatPeerMeta_);
        peer_row->addLayout(peer_text, 1);
        right_layout->addLayout(peer_row);

        chatTabs_ = new QTabWidget(right);
        chatTabs_->setObjectName(QStringLiteral("chatTabs"));
        chatTabs_->setAccessibleName(QStringLiteral("会话内容"));
        chatTabs_->setDocumentMode(true);

        auto* chat_tab = new QWidget(chatTabs_);
        auto* chat_layout = new QVBoxLayout(chat_tab);
        chat_layout->setContentsMargins(0, 4, 0, 0);
        chat_layout->setSpacing(8);

        chatScroll_ = new QScrollArea(chat_tab);
        chatScroll_->setObjectName(QStringLiteral("chatMessagesScroll"));
        chatScroll_->setWidgetResizable(true);
        chatScroll_->setFrameShape(QFrame::NoFrame);
        chatMessagesHost_ = new QWidget(chatScroll_);
        chatMessagesHost_->setObjectName(QStringLiteral("chatMessagesHost"));
        chatMessagesLayout_ = new QVBoxLayout(chatMessagesHost_);
        chatMessagesLayout_->setContentsMargins(4, 4, 4, 8);
        chatMessagesLayout_->setSpacing(6);
        chatMessagesLayout_->addStretch(1);
        chatScroll_->setWidget(chatMessagesHost_);
        chat_layout->addWidget(chatScroll_, 1);

        auto* composer = new QHBoxLayout();
        composer->setSpacing(8);
        chatInput_ = new ChatInput(chat_tab);
        auto* chat_input = static_cast<ChatInput*>(chatInput_);
        chatInput_->setObjectName(QStringLiteral("chatInput"));
        chatInput_->setAccessibleName(QStringLiteral("消息输入框"));
        chatInput_->setPlaceholderText(QStringLiteral("输入消息，或把文件拖到这里发送…"));
        chatInput_->setFixedHeight(64);
        chat_input->on_file_dropped = [this](const QString& path) {
            sendChatAttachmentFile(path);
        };
        composer->addWidget(chatInput_, 1);
        auto* attach_button = new FileDropButton(QStringLiteral("附件"), chat_tab);
        chatAttachButton_ = attach_button;
        attach_button->on_file_dropped = [this](const QString& path) {
            sendChatAttachmentFile(path);
        };
        chatAttachButton_->setObjectName(QStringLiteral("chatAttach"));
        chatAttachButton_->setAccessibleName(QStringLiteral("发送附件"));
        chatAttachButton_->setToolTip(QStringLiteral("点击选择文件，或把文件拖放到输入框"));
        chatAttachButton_->setCursor(Qt::PointingHandCursor);
        connect(chatAttachButton_, &QPushButton::clicked, this, [this]() {
            const QString path = QFileDialog::getOpenFileName(
                this, QStringLiteral("发送附件到手机"));
            if (!path.isEmpty()) sendChatAttachmentFile(path);
        });
        composer->addWidget(chatAttachButton_);
        chatSendButton_ = new QPushButton(QStringLiteral("发送"), chat_tab);
        chatSendButton_->setObjectName(QStringLiteral("chatSend"));
        chatSendButton_->setAccessibleName(QStringLiteral("发送消息"));
        chatSendButton_->setCursor(Qt::PointingHandCursor);
        connect(chatSendButton_, &QPushButton::clicked, this, &GateWindow::sendChatInput);
        composer->addWidget(chatSendButton_);
        chat_layout->addLayout(composer);
        chatTabs_->addTab(chat_tab, QStringLiteral("聊天"));

        chatFilesTable_ = new QTableWidget(0, 5, chatTabs_);
        chatFilesTable_->setObjectName(QStringLiteral("chatFilesTable"));
        chatFilesTable_->setAccessibleName(QStringLiteral("会话文件列表"));
        chatFilesTable_->setHorizontalHeaderLabels({QStringLiteral("时间"),
                                                    QStringLiteral("文件"),
                                                    QStringLiteral("大小"),
                                                    QStringLiteral("状态"),
                                                    QStringLiteral("方向")});
        chatFilesTable_->horizontalHeader()->setSectionResizeMode(0,
                                                                  QHeaderView::ResizeToContents);
        chatFilesTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
        chatFilesTable_->horizontalHeader()->setSectionResizeMode(2,
                                                                  QHeaderView::ResizeToContents);
        chatFilesTable_->horizontalHeader()->setSectionResizeMode(3,
                                                                  QHeaderView::ResizeToContents);
        chatFilesTable_->horizontalHeader()->setSectionResizeMode(4,
                                                                  QHeaderView::ResizeToContents);
        chatFilesTable_->verticalHeader()->setVisible(false);
        chatFilesTable_->verticalHeader()->setDefaultSectionSize(34);
        chatFilesTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        chatFilesTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
        chatFilesTable_->setShowGrid(false);
        chatFilesTable_->setContentsMargins(4, 4, 4, 4);
        connect(chatFilesTable_, &QTableWidget::cellDoubleClicked, this,
                [this](int row, int) {
                    if (chatFilesTable_ == nullptr) return;
                    auto* item = chatFilesTable_->item(row, 1);
                    if (item == nullptr) return;
                    const QString path = item->data(Qt::UserRole).toString();
                    if (path.isEmpty() || !QFileInfo::exists(path)) return;
                    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
                });
        chatTabs_->addTab(chatFilesTable_, QStringLiteral("文件"));
        right_layout->addWidget(chatTabs_, 1);
        columns->addWidget(right, 1);
        layout->addLayout(columns, 1);
        stack_->addWidget(page);
        selectChatPeer(QString(), QString());
    }

    // 2: Files
    {
        auto* page = makePage(QStringLiteral("共享"), QString(), 3, this, false);
        auto* scroll = new QScrollArea(page);
        scroll->setObjectName(QStringLiteral("filesScroll"));
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        auto* content = new QWidget(scroll);
        auto* columns = new QHBoxLayout(content);
        columns->setContentsMargins(0, 0, 0, 0);
        columns->setSpacing(18);
        auto* left = new QWidget(content);
        auto* left_layout = new QVBoxLayout(left);
        left_layout->setContentsMargins(0, 0, 0, 0);
        left_layout->setSpacing(18);
        auto* right = new QWidget(content);
        auto* right_layout = new QVBoxLayout(right);
        right_layout->setContentsMargins(0, 0, 0, 0);
        right_layout->setSpacing(18);
        columns->addWidget(left, 3);
        columns->addWidget(right, 2);
        scroll->setWidget(content);
        qobject_cast<QVBoxLayout*>(page->layout())->addWidget(scroll, 1);


        // 共享文件夹
        auto* shared_card = makeCard(page);
        auto* shared_layout = new QVBoxLayout(shared_card);
        shared_layout->setContentsMargins(0, 0, 0, 4);
        shared_layout->setSpacing(0);
        auto* add_folder = new QPushButton(QStringLiteral("＋ 添加"), shared_card);
        add_folder->setObjectName(QStringLiteral("sharedFolderAddButton"));
        add_folder->setAccessibleName(QStringLiteral("添加共享文件夹"));
        add_folder->setCursor(Qt::PointingHandCursor);
        shared_layout->addWidget(makeCardSection(
            shared_card, QStringLiteral("共享文件夹"), add_folder));
        auto* shared_hint = new QLabel(
            QStringLiteral("只保存在 PC；手机端可浏览、在 PC 打开、下载与预览，最多 8 个。"),
            shared_card);
        shared_hint->setObjectName(QStringLiteral("hintText"));
        shared_hint->setWordWrap(true);
        shared_hint->setContentsMargins(18, 0, 18, 8);
        shared_layout->addWidget(shared_hint);
        sharedFolderTable_ = new QTableWidget(0, 3, shared_card);
        sharedFolderTable_->setObjectName(QStringLiteral("sharedFolderTable"));
        sharedFolderTable_->setAccessibleName(QStringLiteral("共享文件夹列表"));
        sharedFolderTable_->setHorizontalHeaderLabels(
            {QStringLiteral("名称"), QStringLiteral("路径"), QStringLiteral("状态")});
        sharedFolderTable_->horizontalHeader()->setSectionResizeMode(0,
                                                                     QHeaderView::ResizeToContents);
        sharedFolderTable_->horizontalHeader()->setSectionResizeMode(1,
                                                                     QHeaderView::Stretch);
        sharedFolderTable_->horizontalHeader()->setSectionResizeMode(2,
                                                                     QHeaderView::ResizeToContents);
        sharedFolderTable_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        sharedFolderTable_->verticalHeader()->setVisible(false);
        sharedFolderTable_->verticalHeader()->setDefaultSectionSize(56);
        sharedFolderTable_->setIconSize(QSize(20, 20));
        sharedFolderTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
        sharedFolderTable_->setSelectionMode(QAbstractItemView::SingleSelection);
        sharedFolderTable_->setMinimumHeight(160);
        sharedFolderTable_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        sharedFolderTable_->setShowGrid(false);
        {
            // QTableWidget 忽略自身 contentsMargins，用容器包裹实现内边距
            auto* table_wrap = new QWidget(shared_card);
            auto* table_wrap_layout = new QVBoxLayout(table_wrap);
            table_wrap_layout->setContentsMargins(18, 2, 18, 6);
            table_wrap_layout->addWidget(sharedFolderTable_, 1);
            shared_layout->addWidget(table_wrap, 1);
        }
        auto* folder_buttons = new QHBoxLayout();
        folder_buttons->setContentsMargins(18, 8, 18, 10);
        folder_buttons->setSpacing(4);
        auto* rename_folder = new QPushButton(QStringLiteral("重命名"), shared_card);
        rename_folder->setObjectName(QStringLiteral("sharedFolderRenameButton"));
        rename_folder->setAccessibleName(QStringLiteral("重命名共享文件夹"));
        auto* remove_folder = new QPushButton(QStringLiteral("移除"), shared_card);
        remove_folder->setObjectName(QStringLiteral("sharedFolderRemoveButton"));
        remove_folder->setAccessibleName(QStringLiteral("移除共享文件夹"));
        auto* open_folder = new QPushButton(QStringLiteral("打开"), shared_card);
        open_folder->setObjectName(QStringLiteral("sharedFolderOpenButton"));
        open_folder->setAccessibleName(QStringLiteral("打开共享文件夹"));
        auto* refresh_folders = new QPushButton(QStringLiteral("刷新"), shared_card);
        refresh_folders->setObjectName(QStringLiteral("sharedFolderRefreshButton"));
        refresh_folders->setAccessibleName(QStringLiteral("刷新共享文件夹"));
        for (auto* button : {rename_folder, remove_folder, open_folder, refresh_folders}) {
            button->setCursor(Qt::PointingHandCursor);
        }
        folder_buttons->addWidget(rename_folder);
        folder_buttons->addWidget(remove_folder);
        folder_buttons->addWidget(open_folder);
        folder_buttons->addStretch();
        folder_buttons->addWidget(refresh_folders);
        shared_layout->addLayout(folder_buttons);

        // 安全选项（独立卡片）
        auto* security_card = makeCard(page);
        auto* security_layout = new QVBoxLayout(security_card);
        security_layout->setContentsMargins(0, 4, 0, 4);
        security_layout->setSpacing(0);
        folderExecCheck_ = new QCheckBox(security_card);
        folderExecCheck_->setObjectName(QStringLiteral("folderExecCheck"));
        folderExecCheck_->setAccessibleName(QStringLiteral("允许打开可执行文件"));
        security_layout->addWidget(makeRow(
            security_card, QStringLiteral("shield"), QColor(QStringLiteral("#FF9F0A")),
            QStringLiteral("允许手机打开可执行/脚本文件"),
            QStringLiteral("风险等同在 PC 上双击运行，默认关闭"), folderExecCheck_));
        folderSyncWritableCheck_ = new QCheckBox(security_card);
        folderSyncWritableCheck_->setObjectName(QStringLiteral("folderSyncWritableCheck"));
        folderSyncWritableCheck_->setAccessibleName(QStringLiteral("允许手机写入共享文件夹"));
        security_layout->addWidget(makeRow(
            security_card, QStringLiteral("refresh"), QColor(QStringLiteral("#3482FF")),
            QStringLiteral("允许手机写入共享文件夹（双向同步）"),
            QStringLiteral("仅对当前选中目录生效；手机可创建/修改/删除文件，默认关闭"),
            folderSyncWritableCheck_));
        folderSyncExecCheck_ = new QCheckBox(security_card);
        folderSyncExecCheck_->setObjectName(QStringLiteral("folderSyncExecCheck"));
        folderSyncExecCheck_->setAccessibleName(QStringLiteral("允许同步可执行文件"));
        security_layout->addWidget(makeRow(
            security_card, QStringLiteral("shield"), QColor(QStringLiteral("#FF9F0A")),
            QStringLiteral("允许同步上传可执行/脚本文件"),
            QStringLiteral("风险等同写入并运行文件，默认关闭"), folderSyncExecCheck_));
        left_layout->addWidget(shared_card, 1);
        left_layout->addWidget(security_card);

        // 保存目录
        auto* save_card = makeCard(page);
        auto* save_layout = new QHBoxLayout(save_card);
        save_layout->setContentsMargins(18, 13, 18, 13);
        save_layout->setSpacing(12);
        save_layout->addWidget(iconLabel(QStringLiteral("download"),
                                         QColor(QStringLiteral("#3482FF"))));
        auto* save_text = new QVBoxLayout();
        save_text->setSpacing(2);
        auto* save_title = new QLabel(QStringLiteral("接收保存目录"), save_card);
        save_title->setObjectName(QStringLiteral("rowTitle"));
        save_text->addWidget(save_title);
        fileSaveDirLabel_ = new QLabel(save_card);
        fileSaveDirLabel_->setObjectName(QStringLiteral("fileSaveDirLabel"));
        fileSaveDirLabel_->setAccessibleName(QStringLiteral("接收保存目录"));
        fileSaveDirLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
        save_text->addWidget(fileSaveDirLabel_);
        save_layout->addLayout(save_text, 1);
        auto* change_dir = new QPushButton(QStringLiteral("更改…"), save_card);
        change_dir->setObjectName(QStringLiteral("fileSaveDirButton"));
        change_dir->setAccessibleName(QStringLiteral("更改接收保存目录"));
        change_dir->setCursor(Qt::PointingHandCursor);
        save_layout->addWidget(change_dir);
        right_layout->addWidget(save_card);
        right_layout->addStretch(1);

        if (controller_ != nullptr) {
            connect(add_folder, &QPushButton::clicked, this, [this]() {
                const QString path = QFileDialog::getExistingDirectory(
                    this, QStringLiteral("添加共享文件夹"));
                if (path.isEmpty()) return;
                QString error;
                if (!controller_->addSharedFolder(path, {}, &error)) {
                    QMessageBox::warning(this, QStringLiteral("共享文件夹"), error);
                }
            });
            connect(rename_folder, &QPushButton::clicked, this, [this]() {
                auto* row = sharedFolderTable_->currentRow() >= 0
                                ? sharedFolderTable_->item(sharedFolderTable_->currentRow(), 0)
                                : nullptr;
                if (row == nullptr) return;
                bool ok = false;
                const QString current = row->text();
                const QString name = QInputDialog::getText(
                    this, QStringLiteral("重命名共享文件夹"), QStringLiteral("显示名称"),
                    QLineEdit::Normal, current, &ok);
                if (!ok) return;
                controller_->renameSharedFolder(row->data(Qt::UserRole).toString(), name);
            });
            connect(remove_folder, &QPushButton::clicked, this, [this]() {
                auto* row = sharedFolderTable_->currentRow() >= 0
                                ? sharedFolderTable_->item(sharedFolderTable_->currentRow(), 0)
                                : nullptr;
                if (row == nullptr) return;
                const auto answer = QMessageBox::question(
                    this, QStringLiteral("移除共享文件夹"),
                    QStringLiteral("移除「%1」？手机端将不再看到该目录。").arg(row->text()));
                if (answer != QMessageBox::Yes) return;
                controller_->removeSharedFolder(row->data(Qt::UserRole).toString());
            });
            connect(open_folder, &QPushButton::clicked, this, [this]() {
                auto* row = sharedFolderTable_->currentRow() >= 0
                                ? sharedFolderTable_->item(sharedFolderTable_->currentRow(), 0)
                                : nullptr;
                if (row != nullptr) {
                    controller_->openSharedFolder(row->data(Qt::UserRole).toString());
                }
            });
            connect(refresh_folders, &QPushButton::clicked, this,
                    [this]() { refreshFilesUi(); });
            connect(folderExecCheck_, &QCheckBox::toggled, this, [this](bool checked) {
                controller_->setFolderAllowOpenExecutable(checked);
            });
            connect(folderSyncExecCheck_, &QCheckBox::toggled, this, [this](bool checked) {
                controller_->setFolderAllowSyncExecutable(checked);
            });
            connect(folderSyncWritableCheck_, &QCheckBox::toggled, this, [this](bool checked) {
                auto* row = sharedFolderTable_->currentRow() >= 0
                                ? sharedFolderTable_->item(sharedFolderTable_->currentRow(), 0)
                                : nullptr;
                if (row == nullptr) return;
                if (checked) {
                    const auto answer = QMessageBox::question(
                        this, QStringLiteral("允许手机写入"),
                        QStringLiteral("手机将可创建、修改、删除该目录中的文件；仅对已配对设备生效。"));
                    if (answer != QMessageBox::Yes) {
                        const QSignalBlocker blocker(folderSyncWritableCheck_);
                        folderSyncWritableCheck_->setChecked(false);
                        return;
                    }
                }
                if (!controller_->setSharedFolderSyncWritable(
                        row->data(Qt::UserRole).toString(), checked)) {
                    const QSignalBlocker blocker(folderSyncWritableCheck_);
                    folderSyncWritableCheck_->setChecked(false);
                }
            });
            connect(sharedFolderTable_, &QTableWidget::itemSelectionChanged, this,
                    [this]() { refreshFilesUi(); });
            connect(change_dir, &QPushButton::clicked, this, [this]() {
                const QString path = QFileDialog::getExistingDirectory(
                    this, QStringLiteral("接收文件保存目录"),
                    controller_->fileSaveDirectory());
                if (!path.isEmpty()) {
                    controller_->setFileSaveDirectory(path);
                    refreshFilesUi();
                }
            });
        }
        stack_->addWidget(page);
    }

    // 3: Clipboard
    {
        auto* page = makePage(QStringLiteral("剪贴板"), QString(), 4, this, false);
        auto* scroll = new QScrollArea(page);
        scroll->setObjectName(QStringLiteral("clipboardScroll"));
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        auto* content = new QWidget(scroll);
        auto* columns = new QHBoxLayout(content);
        columns->setContentsMargins(0, 0, 0, 0);
        columns->setSpacing(18);
        auto* left = new QWidget(content);
        auto* left_layout = new QVBoxLayout(left);
        left_layout->setContentsMargins(0, 0, 0, 0);
        left_layout->setSpacing(18);
        auto* right = new QWidget(content);
        auto* right_layout = new QVBoxLayout(right);
        right_layout->setContentsMargins(0, 0, 0, 0);
        right_layout->setSpacing(18);
        columns->addWidget(left, 3);
        columns->addWidget(right, 2);
        scroll->setWidget(content);
        qobject_cast<QVBoxLayout*>(page->layout())->addWidget(scroll, 1);

        auto* push_button = new QPushButton(QStringLiteral("立即推送"), page);
        push_button->setObjectName(QStringLiteral("clipboardPushNowButton"));
        push_button->setAccessibleName(QStringLiteral("立即推送当前剪贴板"));
        push_button->setCursor(Qt::PointingHandCursor);
        push_button->setIcon(tintedIcon(QStringLiteral("bolt"), QColor(Qt::white)));
        push_button->setIconSize(QSize(15, 15));

        // 当前剪贴板
        auto* status_card = makeCard(page);
        auto* status_layout = new QVBoxLayout(status_card);
        status_layout->setContentsMargins(0, 0, 0, 14);
        status_layout->setSpacing(0);
        auto* status_trailing = new QWidget(status_card);
        auto* status_trailing_layout = new QHBoxLayout(status_trailing);
        status_trailing_layout->setContentsMargins(0, 0, 0, 0);
        status_trailing_layout->setSpacing(8);
        status_trailing_layout->addWidget(makeTag(QStringLiteral("实时"), "tagAccent"));
        status_trailing_layout->addWidget(push_button);
        status_layout->addWidget(makeCardSection(
            status_card, QStringLiteral("当前剪贴板"), status_trailing));
        clipStatusLabel_ = new QLabel(QStringLiteral("剪贴板端口: 启动中"), status_card);
        clipStatusLabel_->setObjectName(QStringLiteral("clipboardStatusLabel"));
        clipStatusLabel_->setAccessibleName(QStringLiteral("剪贴板状态"));
        clipStatusLabel_->setWordWrap(true);
        clipStatusLabel_->setContentsMargins(18, 4, 18, 8);
        status_layout->addWidget(clipStatusLabel_);
        clipCurrentLabel_ = new QLabel(QStringLiteral("当前剪贴板: 读取中…"), status_card);
        clipCurrentLabel_->setObjectName(QStringLiteral("clipboardCurrentLabel"));
        clipCurrentLabel_->setAccessibleName(QStringLiteral("当前剪贴板内容"));
        clipCurrentLabel_->setWordWrap(true);
        clipCurrentLabel_->setMinimumHeight(72);
        clipCurrentLabel_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        auto* clip_preview_wrap = new QWidget(status_card);
        auto* clip_wrap_layout = new QVBoxLayout(clip_preview_wrap);
        clip_wrap_layout->setContentsMargins(18, 0, 18, 0);
        auto* clip_preview = new QFrame(clip_preview_wrap);
        clip_preview->setObjectName(QStringLiteral("clipPreview"));
        auto* clip_preview_layout = new QVBoxLayout(clip_preview);
        clip_preview_layout->setContentsMargins(14, 12, 14, 12);
        clip_preview_layout->addWidget(clipCurrentLabel_);
        clip_wrap_layout->addWidget(clip_preview);
        status_layout->addWidget(clip_preview_wrap);
        clipMetaLabel_ = new QLabel(status_card);
        clipMetaLabel_->setObjectName(QStringLiteral("hintText"));
        clipMetaLabel_->setContentsMargins(18, 8, 18, 0);
        status_layout->addWidget(clipMetaLabel_);
        left_layout->addWidget(status_card);

        // 同步设置
        auto* switch_card = makeCard(page);
        auto* switch_layout = new QVBoxLayout(switch_card);
        switch_layout->setContentsMargins(0, 0, 0, 14);
        switch_layout->setSpacing(0);
        switch_layout->addWidget(makeCardSection(switch_card, QStringLiteral("同步设置")));
        clipTextCheck_ = new QCheckBox(switch_card);
        clipTextCheck_->setObjectName(QStringLiteral("clipboardTextCheck"));
        clipTextCheck_->setAccessibleName(QStringLiteral("文本同步"));
        switch_layout->addWidget(makeRow(
            switch_card, QStringLiteral("text"), QColor(QStringLiteral("#3482FF")),
            QStringLiteral("文本同步"), QStringLiteral("PC 复制文本 → 手机剪贴板历史"),
            clipTextCheck_));
        switch_layout->addWidget(makeDivider(switch_card));
        clipImageCheck_ = new QCheckBox(switch_card);
        clipImageCheck_->setObjectName(QStringLiteral("clipboardImageCheck"));
        clipImageCheck_->setAccessibleName(QStringLiteral("图片同步"));
        switch_layout->addWidget(makeRow(
            switch_card, QStringLiteral("image"), QColor(QStringLiteral("#FF9F0A")),
            QStringLiteral("图片同步"), QStringLiteral("PC 复制图片 → PNG → 手机历史"),
            clipImageCheck_));
        switch_layout->addWidget(makeDivider(switch_card));
        clipPushCheck_ = new QCheckBox(switch_card);
        clipPushCheck_->setObjectName(QStringLiteral("clipboardPushCheck"));
        clipPushCheck_->setAccessibleName(QStringLiteral("连接时补推"));
        switch_layout->addWidget(makeRow(
            switch_card, QStringLiteral("download"), QColor(QStringLiteral("#35C759")),
            QStringLiteral("连接时补推当前剪贴板"),
            QStringLiteral("一连上就能在手机端粘贴"), clipPushCheck_));
        switch_layout->addWidget(makeDivider(switch_card));
        clipMaxCombo_ = new QComboBox(switch_card);
        clipMaxCombo_->setObjectName(QStringLiteral("clipboardMaxCombo"));
        clipMaxCombo_->setAccessibleName(QStringLiteral("剪贴板图片上限"));
        for (const int kb : {512, 1024, 2048, 4096}) {
            clipMaxCombo_->addItem(QStringLiteral("%1 KB").arg(kb), kb);
        }
        clipMaxCombo_->setFixedWidth(140);
        switch_layout->addWidget(makeRow(
            switch_card, QStringLiteral("image"), QColor(QStringLiteral("#8A8D96")),
            QStringLiteral("图片上限"),
            QStringLiteral("超出上限的图片跳过（协议硬上限 4 MB）"), clipMaxCombo_));
        left_layout->addWidget(switch_card);
        left_layout->addStretch(1);

        // 记录
        auto* records_card = makeCard(page);
        auto* records_layout = new QVBoxLayout(records_card);
        records_layout->setContentsMargins(0, 0, 0, 12);
        records_layout->setSpacing(0);
        records_layout->addWidget(makeCardSection(records_card, QStringLiteral("推送记录")));
        clipRecordsTable_ = new QTableWidget(0, 5, records_card);
        clipRecordsTable_->setObjectName(QStringLiteral("clipboardRecordsTable"));
        clipRecordsTable_->setAccessibleName(QStringLiteral("剪贴板推送记录"));
        clipRecordsTable_->setHorizontalHeaderLabels({QStringLiteral("时间"),
                                                      QStringLiteral("类型"),
                                                      QStringLiteral("内容"),
                                                      QStringLiteral("状态"),
                                                      QStringLiteral("说明")});
        clipRecordsTable_->horizontalHeader()->setSectionResizeMode(0,
                                                                     QHeaderView::ResizeToContents);
        clipRecordsTable_->horizontalHeader()->setSectionResizeMode(1,
                                                                     QHeaderView::ResizeToContents);
        clipRecordsTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
        clipRecordsTable_->horizontalHeader()->setSectionResizeMode(3,
                                                                     QHeaderView::ResizeToContents);
        clipRecordsTable_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
        clipRecordsTable_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        clipRecordsTable_->verticalHeader()->setVisible(false);
        clipRecordsTable_->verticalHeader()->setDefaultSectionSize(34);
        clipRecordsTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        clipRecordsTable_->setMinimumHeight(360);
        clipRecordsTable_->setShowGrid(false);
        {
            // QTableWidget 忽略自身 contentsMargins，用容器包裹实现内边距
            auto* table_wrap = new QWidget(records_card);
            auto* table_wrap_layout = new QVBoxLayout(table_wrap);
            table_wrap_layout->setContentsMargins(18, 2, 18, 6);
            table_wrap_layout->addWidget(clipRecordsTable_);
            records_layout->addWidget(table_wrap);
        }
        right_layout->addWidget(records_card, 1);

        if (controller_ != nullptr) {
            connect(clipTextCheck_, &QCheckBox::toggled, this, [this](bool checked) {
                controller_->setClipboardTextEnabled(checked);
            });
            connect(clipImageCheck_, &QCheckBox::toggled, this, [this](bool checked) {
                controller_->setClipboardImageEnabled(checked);
            });
            connect(clipPushCheck_, &QCheckBox::toggled, this, [this](bool checked) {
                controller_->setClipboardPushOnConnect(checked);
            });
            connect(clipMaxCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this,
                    [this](int index) {
                        controller_->setClipboardImageMaxKb(
                            clipMaxCombo_->itemData(index).toInt());
                    });
            connect(push_button, &QPushButton::clicked, this, [this]() {
                controller_->pushClipboardNow();
                appendLog(QStringLiteral("剪贴板"), QStringLiteral("立即推送"));
            });
        }
        stack_->addWidget(page);
    }

    // 5: Tiles (0.42.0)
    {
        tilePage_ = new TileEditorPage(controller_, this);
        stack_->addWidget(tilePage_);
    }

    // 6: Screen time (0.44.0, PC-only)
    {
        screenTimePage_ = new ScreenTimePage(controller_, this);
        stack_->addWidget(screenTimePage_);
    }

    // 7: Logs
    {
        auto* page = makePage(QStringLiteral("日志"), QString(), 7, this, false);
        auto* layout = qobject_cast<QVBoxLayout*>(page->layout());
        auto* columns = new QWidget(page);
        auto* column_layout = new QHBoxLayout(columns);
        column_layout->setContentsMargins(0, 0, 0, 0);
        column_layout->setSpacing(18);
        auto* left = new QWidget(columns);
        auto* left_layout = new QVBoxLayout(left);
        left_layout->setContentsMargins(0, 0, 0, 0);
        left_layout->setSpacing(0);
        auto* right = new QWidget(columns);
        auto* right_layout = new QVBoxLayout(right);
        right_layout->setContentsMargins(0, 0, 0, 0);
        right_layout->setSpacing(18);

        auto* log_card = makeCard(page);
        auto* log_layout = new QVBoxLayout(log_card);
        log_layout->setContentsMargins(0, 0, 0, 14);
        log_layout->setSpacing(0);
        auto* clear_log = new QPushButton(QStringLiteral("清空"), page);
        clear_log->setObjectName(QStringLiteral("logClearButton"));
        clear_log->setAccessibleName(QStringLiteral("清空日志"));
        auto* open_config = new QPushButton(QStringLiteral("配置目录"), page);
        open_config->setObjectName(QStringLiteral("logOpenConfigButton"));
        open_config->setAccessibleName(QStringLiteral("打开配置目录"));
        auto* copy_diag = new QPushButton(QStringLiteral("复制诊断"), page);
        copy_diag->setObjectName(QStringLiteral("logCopyDiagButton"));
        copy_diag->setAccessibleName(QStringLiteral("复制诊断信息"));
        copy_diag->setCursor(Qt::PointingHandCursor);
        auto* log_actions = new QWidget(log_card);
        auto* log_actions_layout = new QHBoxLayout(log_actions);
        log_actions_layout->setContentsMargins(0, 0, 0, 0);
        log_actions_layout->setSpacing(8);
        log_actions_layout->addWidget(clear_log);
        log_actions_layout->addWidget(copy_diag);
        log_layout->addWidget(makeCardSection(log_card, QStringLiteral("运行日志"),
                                              log_actions));
        auto* filter_row = new QWidget(log_card);
        auto* filter_layout = new QHBoxLayout(filter_row);
        filter_layout->setContentsMargins(18, 0, 18, 8);
        filter_layout->setSpacing(6);
        auto* filter_group = new QButtonGroup(filter_row);
        filter_group->setExclusive(true);
        const QStringList filter_names = {QStringLiteral("全部"), QStringLiteral("INFO"),
                                          QStringLiteral("WARN"), QStringLiteral("ERROR")};
        for (int i = 0; i < filter_names.size(); ++i) {
            auto* chip = new QPushButton(filter_names[i], filter_row);
            chip->setObjectName(QStringLiteral("logChip"));
            chip->setAccessibleName(QStringLiteral("日志筛选: ") + filter_names[i]);
            chip->setCheckable(true);
            chip->setChecked(i == 0);
            chip->setCursor(Qt::PointingHandCursor);
            filter_group->addButton(chip, i);
            filter_layout->addWidget(chip);
        }
        filter_layout->addStretch();
        logSearch_ = new QLineEdit(filter_row);
        logSearch_->setObjectName(QStringLiteral("logSearch"));
        logSearch_->setAccessibleName(QStringLiteral("搜索日志"));
        logSearch_->setPlaceholderText(QStringLiteral("搜索日志…"));
        logSearch_->setClearButtonEnabled(true);
        logSearch_->setFixedWidth(230);
        filter_layout->addWidget(logSearch_);
        log_layout->addWidget(filter_row);
        logText_ = new QTextEdit(log_card);
        logText_->setObjectName(QStringLiteral("logText"));
        logText_->setAccessibleName(QStringLiteral("运行日志文本"));
        logText_->setReadOnly(true);
        logText_->setMinimumHeight(430);
        logText_->document()->setMaximumBlockCount(1000);
        {
            QFont log_font(QStringLiteral("Consolas"));
            log_font.setStyleHint(QFont::Monospace);
            log_font.setPixelSize(11);
            logText_->setFont(log_font);
        }
        logFlushTimer_ = new QTimer(this);
        logFlushTimer_->setSingleShot(true);
        logFlushTimer_->setInterval(100);
        connect(logFlushTimer_, &QTimer::timeout, this, &GateWindow::flushLogs);
        auto* log_margin = new QWidget(log_card);
        auto* log_margin_layout = new QVBoxLayout(log_margin);
        log_margin_layout->setContentsMargins(18, 0, 18, 0);
        log_margin_layout->addWidget(logText_);
        log_layout->addWidget(log_margin, 1);
        connect(filter_group, &QButtonGroup::idClicked, this, [this, filter_names](int id) {
            logFilter_ = id == 0 ? QStringLiteral("ALL") : filter_names[id];
            renderLogs();
        });
        connect(logSearch_, &QLineEdit::textChanged, this, [this](const QString&) {
            renderLogs();
        });
        if (controller_ != nullptr) {
            appendLogLine(QStringLiteral("[INFO] Qt Agent shell ready"));
            appendLogLine(QStringLiteral("[INFO] config %1").arg(controller_->configDir()));
            connect(clear_log, &QPushButton::clicked, this, [this]() {
                logLines_.clear();
                renderLogs();
            });
            connect(open_config, &QPushButton::clicked, this,
                    [this]() { controller_->openConfigFolder(); });
            connect(copy_diag, &QPushButton::clicked, this, [this]() {
                QApplication::clipboard()->setText(controller_->diagnosticSummary());
                appendLogLine(QStringLiteral("[INFO] diagnostic summary copied"));
            });
        } else {
            appendLogLine(QStringLiteral("23:00:00 [INFO] Gate window ready"));
            appendLogLine(
                QStringLiteral("23:00:01 [INFO] UIA-friendly controls registered"));
            connect(clear_log, &QPushButton::clicked, this, [this]() {
                logLines_.clear();
                renderLogs();
            });
            connect(open_config, &QPushButton::clicked, this, [this]() {
                appendLogLine(QStringLiteral("[INFO] config folder is unavailable in gate mode"));
            });
            connect(copy_diag, &QPushButton::clicked, this, [this]() {
                appendLogLine(QStringLiteral("[INFO] diagnostics unavailable in gate mode"));
            });
        }
        left_layout->addWidget(log_card);

        auto* info_card = makeCard(page);
        auto* info_layout = new QVBoxLayout(info_card);
        info_layout->setContentsMargins(0, 0, 0, 12);
        info_layout->setSpacing(0);
        info_layout->addWidget(makeCardSection(info_card, QStringLiteral("会话信息"),
                                               open_config));
        auto add_info = [info_card, info_layout](const QString& key, const QString& value) {
            auto* row = new QWidget(info_card);
            auto* row_layout = new QHBoxLayout(row);
            row_layout->setContentsMargins(18, 8, 18, 8);
            row_layout->setSpacing(12);
            auto* key_label = new QLabel(key, row);
            key_label->setObjectName(QStringLiteral("rowSub"));
            key_label->setFixedWidth(64);
            auto* value_label = new QLabel(value, row);
            value_label->setObjectName(QStringLiteral("rowTitle"));
            value_label->setWordWrap(true);
            row_layout->addWidget(key_label);
            row_layout->addWidget(value_label, 1);
            info_layout->addWidget(row);
        };
        add_info(QStringLiteral("版本"),
                 QStringLiteral("0.44.0 · Qt %1").arg(QString::fromLatin1(qVersion())));
        add_info(QStringLiteral("协议"), QStringLiteral("v2.2 additive · 76 类消息"));
        add_info(QStringLiteral("连接"),
                 controller_ != nullptr
                     ? (controller_->linkState() == st::host::LinkState::Connected
                            ? QStringLiteral("已连接")
                            : QStringLiteral("未连接"))
                     : QStringLiteral("Gate 模式"));
        add_info(QStringLiteral("配置目录"),
                 controller_ != nullptr
                     ? QDir::toNativeSeparators(controller_->configDir())
                     : QStringLiteral("不可用"));
        right_layout->addWidget(info_card);

        auto* diag_card = makeCard(page);
        auto* diag_layout = new QVBoxLayout(diag_card);
        diag_layout->setContentsMargins(0, 0, 0, 12);
        diag_layout->setSpacing(0);
        diag_layout->addWidget(makeCardSection(
            diag_card, QStringLiteral("诊断摘要"),
            makeTag(QStringLiteral("不含剪贴板内容 / 令牌"), "tagMuted")));
        auto* diag_text = new QLabel(
            controller_ != nullptr ? controller_->diagnosticSummary()
                                   : QStringLiteral("Gate 模式：诊断摘要不可用"),
            diag_card);
        diag_text->setObjectName(QStringLiteral("diagSummary"));
        diag_text->setWordWrap(true);
        diag_text->setTextInteractionFlags(Qt::TextSelectableByMouse);
        auto* diag_margin = new QWidget(diag_card);
        auto* diag_margin_layout = new QVBoxLayout(diag_margin);
        diag_margin_layout->setContentsMargins(18, 0, 18, 0);
        diag_margin_layout->addWidget(diag_text);
        diag_layout->addWidget(diag_margin);
        auto* copy_summary = new QPushButton(QStringLiteral("复制摘要"), diag_card);
        copy_summary->setObjectName(QStringLiteral("secondary"));
        copy_summary->setAccessibleName(QStringLiteral("复制诊断摘要"));
        copy_summary->setCursor(Qt::PointingHandCursor);
        auto* summary_row = new QHBoxLayout();
        summary_row->setContentsMargins(18, 8, 18, 4);
        summary_row->addWidget(copy_summary);
        summary_row->addStretch();
        diag_layout->addLayout(summary_row);
        if (controller_ != nullptr) {
            connect(copy_summary, &QPushButton::clicked, this, [this]() {
                QApplication::clipboard()->setText(controller_->diagnosticSummary());
                appendLogLine(QStringLiteral("[INFO] diagnostic summary copied"));
            });
        }
        right_layout->addWidget(diag_card);
        right_layout->addStretch(1);

        column_layout->addWidget(left, 3);
        column_layout->addWidget(right, 2);
        layout->addWidget(columns, 1);
        stack_->addWidget(page);
    }

    // 8: Roadmap
    {
        auto* page = makePage(QStringLiteral("后续功能"), QStringLiteral("0.42.0 之后的候选能力与 GA 前必须闭合的工程项。"), 8, this);
        auto* layout = qobject_cast<QVBoxLayout*>(page->layout());
        auto* label = new QLabel(
            QStringLiteral("0.40.0 已交付消息中心（协议 v2.0）；以下为后续候选，"
                           "优先级以 任务继承.md §8 为准。"),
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
             "任务继承 §8.2"},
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
                           "实际实现与优先级以 任务继承.md §8 与 pc/docs/m7-report.md 为准。"),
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
        if (row == 2) refreshChatUi();
        if (row == 3) refreshFilesUi();
        if (row == 4) {
            controller_->requestClipboardSnapshot();
            refreshClipboardUi();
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

void GateWindow::buildTray() {
    if (!QSystemTrayIcon::isSystemTrayAvailable()) return;
    tray_ = new QSystemTrayIcon(this);
    tray_->setIcon(style()->standardIcon(QStyle::SP_ComputerIcon));
    tray_->setToolTip(controller_ != nullptr ? QStringLiteral("SimpleTouch Agent")
                                             : QStringLiteral("SimpleTouch Agent (Qt Gate)"));
    auto* menu = new QMenu();
    auto* open = new QAction(QStringLiteral("打开主窗口"), menu);
    connect(open, &QAction::triggered, this, [this]() {
        showNormal();
        raise();
        activateWindow();
    });
    auto* quit = new QAction(QStringLiteral("退出"), menu);
    connect(quit, &QAction::triggered, qApp, &QCoreApplication::quit);
    menu->addAction(open);
    if (controller_ != nullptr) {
        menu->addSeparator();
        auto* start = new QAction(QStringLiteral("启动连接"), menu);
        connect(start, &QAction::triggered, this, &GateWindow::startConnection);
        auto* stop = new QAction(QStringLiteral("断开连接"), menu);
        connect(stop, &QAction::triggered, this, &GateWindow::stopConnection);
        menu->addAction(start);
        menu->addAction(stop);
    }
    menu->addSeparator();
    menu->addAction(quit);
    tray_->setContextMenu(menu);
    connect(tray_, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
            showNormal();
            raise();
            activateWindow();
        }
    });
    tray_->show();
}

void GateWindow::startConnection() {
    if (controller_ != nullptr) {
        const int retries = reconnectSpin_ != nullptr ? reconnectSpin_->value() : 0;
        const QString device =
            deviceEdit_ != nullptr ? deviceEdit_->text() : controller_->settings().device_name;
        const QString address =
            addressEdit_ != nullptr ? addressEdit_->text() : controller_->settings().address;
        if (controller_->connectionMode() != QStringLiteral("lan") &&
            device.trimmed().isEmpty()) {
            appendLog(QStringLiteral("启动连接"), QStringLiteral("目标设备名为空"));
            return;
        }
        controller_->startLink(device, address, retries);
        linkRequested_ = true;
        refreshControllerState();
        refreshLanUi();
        return;
    }
    if (connected_) return;
    connected_ = true;
    if (deviceLabel_ != nullptr) {
        deviceLabel_->setText(QStringLiteral("Gate Peer"));
        deviceLabel_->setAccessibleName(QStringLiteral("设备: Gate Peer"));
    }
    if (connectButton_ != nullptr) {
        connectButton_->setText(QStringLiteral("断开连接"));
        connectButton_->setAccessibleName(QStringLiteral("断开连接"));
        connectButton_->setProperty("mode", QStringLiteral("disconnect"));
        connectButton_->style()->unpolish(connectButton_);
        connectButton_->style()->polish(connectButton_);
    }
    appendLog(QStringLiteral("启动连接"), QStringLiteral("OK"));
    if (tray_ != nullptr && tray_->isVisible()) {
        tray_->showMessage(QStringLiteral("SimpleTouch Gate"), QStringLiteral("已连接（模拟）"),
                           QSystemTrayIcon::Information, 2000);
    }
}

void GateWindow::stopConnection() {
    if (controller_ != nullptr) {
        controller_->stopLink();
        linkRequested_ = false;
        refreshControllerState();
        refreshLanUi();
        return;
    }
    if (!connected_) return;
    connected_ = false;
    if (deviceLabel_ != nullptr) {
        deviceLabel_->setText(QStringLiteral("等待连接"));
        deviceLabel_->setAccessibleName(QStringLiteral("设备: 等待连接"));
    }
    if (connectButton_ != nullptr) {
        connectButton_->setText(QStringLiteral("启动连接"));
        connectButton_->setAccessibleName(QStringLiteral("启动连接"));
        connectButton_->setProperty("mode", QStringLiteral("connect"));
        connectButton_->style()->unpolish(connectButton_);
        connectButton_->style()->polish(connectButton_);
    }
    onRetryCleared();
    appendLog(QStringLiteral("断开"), QStringLiteral("OK"));
}

void GateWindow::onStartClicked() { startConnection(); }

void GateWindow::onStopClicked() { stopConnection(); }

void GateWindow::onConnectClicked() {
    const bool busy = controller_ != nullptr && (linkRequested_ ||
        controller_->linkState() == st::host::LinkState::Connecting ||
        controller_->linkState() == st::host::LinkState::Connected ||
        controller_->linkState() == st::host::LinkState::Reconnecting);
    const bool stop = controller_ != nullptr ? busy : connected_;
    if (stop) {
        stopConnection();
    } else {
        startConnection();
    }
}

void GateWindow::onRetryScheduled(int attempt, int delayMs, int maxRetries) {
    retryAttempt_ = attempt;
    retryMax_ = maxRetries;
    retryDeadlineMs_ = QDateTime::currentMSecsSinceEpoch() + delayMs;
    if (retryLabel_ != nullptr) retryLabel_->setAccessibleName(
        QStringLiteral("第 %1 次重试，%2 秒后").arg(attempt).arg(delayMs / 1000));
    updateRetryCountdown();
    if (retryTimer_ != nullptr) retryTimer_->start();
}

void GateWindow::onRetryCleared() {
    if (retryTimer_ != nullptr) retryTimer_->stop();
    retryDeadlineMs_ = 0;
    retryAttempt_ = 0;
    retryMax_ = 0;
    if (retryLabel_ != nullptr) {
        retryLabel_->clear();
        retryLabel_->setVisible(false);
        retryLabel_->setAccessibleName(QStringLiteral("重试倒计时"));
    }
}

void GateWindow::updateRetryCountdown() {
    if (retryLabel_ == nullptr) return;
    if (retryDeadlineMs_ <= 0) {
        retryLabel_->clear();
        retryLabel_->setVisible(false);
        if (retryTimer_ != nullptr) retryTimer_->stop();
        return;
    }
    const qint64 left = retryDeadlineMs_ - QDateTime::currentMSecsSinceEpoch();
    if (left <= 0) {
        retryLabel_->setText(QStringLiteral("正在重试…%1")
                                 .arg(retryMax_ > 0
                                          ? QStringLiteral("（%1/%2）").arg(retryAttempt_).arg(retryMax_)
                                          : QString()));
        retryLabel_->setVisible(true);
        return;
    }
    const int seconds = static_cast<int>((left + 999) / 1000);
    retryLabel_->setText(
        QStringLiteral("第 %1%2 次重试 · %3s 后")
            .arg(retryAttempt_)
            .arg(retryMax_ > 0 ? QStringLiteral("/%1").arg(retryMax_) : QString())
            .arg(seconds));
    retryLabel_->setVisible(true);
}

void GateWindow::showPage(int index) {
    if (nav_ != nullptr && index >= 0 && index < nav_->count()) {
        nav_->setCurrentRow(index);
    }
    if (index == 2) refreshChatUi();
    if (index == 4) {
        if (controller_ != nullptr) controller_->requestClipboardSnapshot();
        refreshClipboardUi();
    }
    if (index == 5 && tilePage_ != nullptr) tilePage_->refresh();
    if (index == 6 && screenTimePage_ != nullptr) screenTimePage_->refresh();
}

void GateWindow::setDarkTheme(bool dark) {
    darkTheme_ = dark;
    applyTheme();
}

void GateWindow::wireController() {
    connect(controller_, &st::host::AppController::stateChanged, this,
            [this](const QString& status) {
                appendLog(QStringLiteral("状态"), status);
                refreshControllerState();
                refreshFilesUi();
                if (tray_ != nullptr && tray_->isVisible()) {
                    tray_->setToolTip(QStringLiteral("SimpleTouch Agent — ") + status);
                }
            });
    connect(controller_, &st::host::AppController::screenTimeNotice, this,
            [this](st::domain::ScreenTimeNotice notice) {
                if (tray_ == nullptr || !tray_->isVisible()) return;
                auto duration_text = [](qint64 ms) {
                    const qint64 minutes = std::max<qint64>(0, ms) / 60000;
                    if (minutes >= 60) {
                        return QStringLiteral("%1 小时 %2 分")
                            .arg(minutes / 60)
                            .arg(minutes % 60);
                    }
                    return QStringLiteral("%1 分钟").arg(minutes);
                };
                QString body;
                switch (notice.kind) {
                    case st::domain::ScreenTimeNoticeKind::Limit80:
                        body = QStringLiteral("%1 今日已用 %2，达到限额的 80%")
                                   .arg(notice.app_name,
                                        duration_text(notice.used_ms));
                        break;
                    case st::domain::ScreenTimeNoticeKind::Limit100:
                        body = QStringLiteral("%1 今日已用 %2，已达到限额")
                                   .arg(notice.app_name,
                                        duration_text(notice.used_ms));
                        break;
                    case st::domain::ScreenTimeNoticeKind::DailyGoal:
                        body = QStringLiteral("今日使用已达目标 %1")
                                   .arg(duration_text(notice.limit_ms));
                        break;
                    case st::domain::ScreenTimeNoticeKind::QuietHours:
                        body = QStringLiteral("停用时间已开始，建议休息。");
                        break;
                    case st::domain::ScreenTimeNoticeKind::BreakReminder:
                        body = QStringLiteral("%1 已连续使用 %2，建议休息一下。")
                                   .arg(notice.app_name,
                                        duration_text(notice.used_ms));
                        break;
                }
                tray_->showMessage(QStringLiteral("SimpleTouch · 屏幕时间"), body,
                                   QSystemTrayIcon::Information, 4000);
            });
    connect(controller_, &st::host::AppController::connected, this,
            [this](const QString& peer, std::uint16_t, std::uint32_t caps) {
                connectedPeer_ = peer;
                if (deviceMetaLabel_ != nullptr) {
                    deviceMetaLabel_->setText(QStringLiteral("协议 v2.0 · caps=0x%1 · Android")
                                                  .arg(caps, 8, 16, QLatin1Char('0')));
                }
                appendLog(QStringLiteral("已连接"), peer);
                if (tray_ != nullptr && tray_->isVisible()) {
                    tray_->showMessage(QStringLiteral("SimpleTouch Agent"),
                                       QStringLiteral("已连接 %1").arg(peer),
                                       QSystemTrayIcon::Information, 2000);
                }
                refreshControllerState();
                refreshChatUi();
            });
    connect(controller_, &st::host::AppController::linkEnded, this,
            [this](const QString& reason) {
                appendLog(QStringLiteral("断开"), reason);
            });
    connect(controller_, &st::host::AppController::errorOccurred, this,
            [this](const QString& message) {
                appendLog(QStringLiteral("错误"), message);
            });
    connect(controller_, &st::host::AppController::retryScheduled, this,
            &GateWindow::onRetryScheduled);
    connect(controller_, &st::host::AppController::retryCleared, this,
            &GateWindow::onRetryCleared);
    connect(controller_, &st::host::AppController::gaveUp, this,
            [this](const QString& reason) {
                appendLog(QStringLiteral("重连"), QStringLiteral("已放弃: ") + reason);
                // 放弃重连后链路已停止：合并按钮回到"启动连接"
                linkRequested_ = false;
                onRetryCleared();
                refreshControllerState();
            });
    connect(controller_, &st::host::AppController::logLine, this,
            [this](const QString& line) { appendLogLine(line); });
    connect(controller_, &st::host::AppController::clipboardReady, this,
            [this](bool ok, const QString& error) {
                const QString text = ok ? QStringLiteral("剪贴板: 就绪")
                                        : QStringLiteral("剪贴板: 不可用 (%1)").arg(error);
                if (clipboardLabel_ != nullptr) {
                    clipboardLabel_->setText(text);
                    clipboardLabel_->setAccessibleName(text);
                }
                appendLog(QStringLiteral("剪贴板"), text);
            });
    connect(controller_, &st::host::AppController::lanStatusChanged, this,
            [this]() { refreshLanUi(); });
    connect(controller_, &st::host::AppController::lanDevicesChanged, this,
            [this]() { refreshLanUi(); });
    connect(controller_, &st::host::AppController::transportChanged, this,
            [this](const QString& transport) {
                const QString display = transport == QStringLiteral("lan")
                                            ? QStringLiteral("局域网 TCP")
                                            : (transport == QStringLiteral("bt")
                                                   ? QStringLiteral("蓝牙 RFCOMM")
                                                   : transport);
                if (transportLabel_ != nullptr) {
                    const QString text = display.isEmpty()
                                             ? QStringLiteral("传输: 未连接")
                                             : QStringLiteral("传输: %1").arg(display);
                    transportLabel_->setText(text);
                    transportLabel_->setAccessibleName(text);
                }
                appendLog(QStringLiteral("传输"), display.isEmpty() ? QStringLiteral("无")
                                                                     : display);
                refreshControllerState();
                refreshFilesUi();
            });
    connect(controller_, &st::host::AppController::fileProgressChanged, this,
            [this]() { refreshFileProgressUi(); });
    connect(controller_, &st::host::AppController::fileHistoryChanged, this,
            [this]() { refreshFilesUi(); });
    connect(controller_, &st::host::AppController::sharedFoldersChanged, this,
            [this]() { refreshFilesUi(); });
    connect(controller_, &st::host::AppController::clipboardRecordsChanged, this,
            [this]() { refreshClipboardUi(); });
    connect(controller_, &st::host::AppController::clipboardSnapshotChanged, this,
            [this](const QString&, const QString&) { refreshClipboardUi(); });
    if (auto* chat = controller_->chatController()) {
        connect(chat, &st::host::ChatController::conversationsChanged, this,
                [this]() { refreshChatUi(); });
        connect(chat, &st::host::ChatController::messagesChanged, this,
                [this](const QString& peer_key) {
                    if (peer_key == chatPeerKey_) refreshChatThread();
                });
        connect(chat, &st::host::ChatController::messageReceived, this,
                &GateWindow::onChatMessageReceived);
    }
    refreshControllerState();
    refreshLanUi();
    refreshChatUi();
    refreshFilesUi();
    refreshClipboardUi();
}

void GateWindow::refreshControllerState() {
    if (controller_ == nullptr) return;
    const auto state = controller_->linkState();
    const bool busy = state == st::host::LinkState::Connecting ||
                      state == st::host::LinkState::Connected ||
                      state == st::host::LinkState::Reconnecting;
    const bool showStop = linkRequested_ || busy;
    if (connectButton_ != nullptr) {
        connectButton_->setText(showStop ? QStringLiteral("断开连接") : QStringLiteral("启动连接"));
        connectButton_->setAccessibleName(showStop ? QStringLiteral("断开连接")
                                                   : QStringLiteral("启动连接"));
        connectButton_->setProperty("mode", showStop ? QStringLiteral("disconnect")
                                                     : QStringLiteral("connect"));
        connectButton_->setEnabled(true);
        connectButton_->style()->unpolish(connectButton_);
        connectButton_->style()->polish(connectButton_);
    }
    if (state != st::host::LinkState::Reconnecting) onRetryCleared();

    const bool connected = state == st::host::LinkState::Connected;
    const QString transport = controller_->activeTransport() == QStringLiteral("lan")
                                  ? QStringLiteral("局域网 TCP")
                                  : (controller_->activeTransport() == QStringLiteral("bt")
                                         ? QStringLiteral("蓝牙 RFCOMM")
                                         : QString());
    QString stateText = QStringLiteral("未连接");
    if (state == st::host::LinkState::Connecting) stateText = QStringLiteral("连接中");
    if (state == st::host::LinkState::Reconnecting) stateText = QStringLiteral("重连中");
    if (connected) stateText = QStringLiteral("已连接");

    if (titleStatusLabel_ != nullptr) {
        titleStatusLabel_->setText(
            connected && !transport.isEmpty()
                ? QStringLiteral("● 已连接 · %1").arg(transport)
                : QStringLiteral("● %1").arg(stateText));
        titleStatusLabel_->setAccessibleName(QStringLiteral("连接状态: ") + stateText);
        titleStatusLabel_->setObjectName(connected ? QStringLiteral("titleStatus")
                                                   : QStringLiteral("titleStatusOff"));
        titleStatusLabel_->style()->unpolish(titleStatusLabel_);
        titleStatusLabel_->style()->polish(titleStatusLabel_);
    }
    if (deviceLabel_ != nullptr) {
        if (connected) {
            // 连接成功：标题位显示对端设备名（connectedPeer_ 为空时保留现状，等 connected 信号补齐）
            if (!connectedPeer_.isEmpty()) {
                deviceLabel_->setText(connectedPeer_);
                deviceLabel_->setAccessibleName(QStringLiteral("设备: ") + connectedPeer_);
            }
        } else {
            // 未连接：状态绑定在标题位（等待连接/连接中/重连中）
            connectedPeer_.clear();
            const QString waiting = state == st::host::LinkState::Connecting
                                        ? QStringLiteral("连接中…")
                                        : (state == st::host::LinkState::Reconnecting
                                               ? QStringLiteral("重连中…")
                                               : QStringLiteral("等待连接"));
            deviceLabel_->setText(waiting);
            deviceLabel_->setAccessibleName(QStringLiteral("设备: ") + waiting);
        }
    }
    if (deviceMetaLabel_ != nullptr && !connected) {
        deviceMetaLabel_->setText(QStringLiteral("选择已配对设备后启动连接"));
    }
    const bool chat_enabled =
        !controller_->activeTransport().isEmpty() && !chatPeerKey_.isEmpty();
    if (chatInput_ != nullptr) chatInput_->setEnabled(chat_enabled);
    if (chatSendButton_ != nullptr) chatSendButton_->setEnabled(chat_enabled);
    if (chatAttachButton_ != nullptr) chatAttachButton_->setEnabled(chat_enabled);
}

void GateWindow::refreshFilesUi() {
    if (controller_ == nullptr) return;
    if (fileSaveDirLabel_ != nullptr) {
        const QString path = QDir::toNativeSeparators(controller_->fileSaveDirectory());
        fileSaveDirLabel_->setText(path);
        fileSaveDirLabel_->setAccessibleName(QStringLiteral("接收保存目录: ") + path);
    }
    if (folderExecCheck_ != nullptr) {
        const QSignalBlocker blocker(folderExecCheck_);
        folderExecCheck_->setChecked(controller_->folderAllowOpenExecutable());
    }
    if (folderSyncExecCheck_ != nullptr) {
        const QSignalBlocker blocker(folderSyncExecCheck_);
        folderSyncExecCheck_->setChecked(controller_->folderAllowSyncExecutable());
    }

    if (sharedFolderTable_ != nullptr) {
        const QSignalBlocker blocker(sharedFolderTable_);
        const int selected_row = sharedFolderTable_->currentRow();
        sharedFolderTable_->setRowCount(0);
        const auto folders = controller_->sharedFolders();
        int row = 0;
        for (const auto& folder : folders) {
            sharedFolderTable_->insertRow(row);
            auto* name = new QTableWidgetItem(
                tintedIcon(QStringLiteral("folder"), QColor(QStringLiteral("#FF9F0A"))),
                folder.name);
            name->setData(Qt::UserRole, folder.id);
            sharedFolderTable_->setItem(row, 0, name);
            sharedFolderTable_->setItem(
                row, 1, new QTableWidgetItem(QDir::toNativeSeparators(folder.path)));
            const bool available = QFileInfo(folder.path).isDir();
            const bool writable = available && folder.sync_writable;
            auto* status = new QTableWidgetItem(writable ? QStringLiteral("双向")
                                                         : QStringLiteral("可用"));
            status->setForeground(writable ? QColor(QStringLiteral("#3482FF"))
                                           : QColor(QStringLiteral("#35C759")));
            if (!available) {
                status->setText(QStringLiteral("缺失"));
                status->setForeground(QColor(QStringLiteral("#FF3B30")));
            }
            sharedFolderTable_->setItem(row, 2, status);
            if (row == sharedFolderTable_->currentRow()) {
                if (folderSyncWritableCheck_ != nullptr) {
                    const QSignalBlocker sync_blocker(folderSyncWritableCheck_);
                    folderSyncWritableCheck_->setChecked(folder.sync_writable);
                }
            }
            ++row;
        }
        if (selected_row >= 0 && selected_row < sharedFolderTable_->rowCount()) {
            sharedFolderTable_->selectRow(selected_row);
        }
        if (folderSyncWritableCheck_ != nullptr) {
            const int current = sharedFolderTable_->currentRow();
            const bool writable = current >= 0 && current < folders.size() &&
                                  folders[current].sync_writable;
            const QSignalBlocker sync_blocker(folderSyncWritableCheck_);
            folderSyncWritableCheck_->setChecked(writable);
            folderSyncWritableCheck_->setEnabled(current >= 0);
        }
    }

    refreshFileProgressUi();

    if (fileHistoryTable_ != nullptr) {
        const QSignalBlocker blocker(fileHistoryTable_);
        fileHistoryTable_->setRowCount(0);
        const auto history = controller_->fileHistory();
        int row = 0;
        for (const auto& entry : history) {
            fileHistoryTable_->insertRow(row);
            fileHistoryTable_->setItem(row, 0, new QTableWidgetItem(entry.time));
            auto* direction_item = new QTableWidgetItem(entry.direction);
            direction_item->setForeground(QColor(QStringLiteral("#3482FF")));
            fileHistoryTable_->setItem(row, 1, direction_item);
            fileHistoryTable_->setItem(row, 2, new QTableWidgetItem(entry.name));
            fileHistoryTable_->setItem(
                row, 3, new QTableWidgetItem(format_size(entry.bytes)));
            auto* result_item = new QTableWidgetItem(entry.result);
            if (entry.result.contains(QStringLiteral("成功")) ||
                entry.result.contains(QStringLiteral("完成"))) {
                result_item->setForeground(QColor(QStringLiteral("#35C759")));
            } else if (entry.result.contains(QStringLiteral("失败")) ||
                       entry.result.contains(QStringLiteral("取消"))) {
                result_item->setForeground(QColor(QStringLiteral("#FF3B30")));
            } else {
                result_item->setForeground(QColor(QStringLiteral("#3482FF")));
            }
            fileHistoryTable_->setItem(row, 4, result_item);
            ++row;
        }
    }
}

void GateWindow::refreshFileProgressUi() {
    if (controller_ == nullptr) return;
    const int state = controller_->fileProgressState();
    const qint64 done = controller_->fileProgressDone();
    const qint64 total = controller_->fileProgressTotal();
    QString state_text = QStringLiteral("当前没有传输任务");
    if (state >= 0) {
        QString phase;
        switch (static_cast<st::domain::AttachmentState>(state)) {
            case st::domain::AttachmentState::Queued:
                phase = QStringLiteral("排队中");
                break;
            case st::domain::AttachmentState::Sending:
                phase = QStringLiteral("传输中");
                break;
            case st::domain::AttachmentState::WaitAccept:
                phase = QStringLiteral("等待手机接收");
                break;
            case st::domain::AttachmentState::Receiving:
                phase = QStringLiteral("接收中");
                break;
            case st::domain::AttachmentState::Completed:
                phase = QStringLiteral("已完成");
                break;
            case st::domain::AttachmentState::Failed:
                phase = QStringLiteral("失败");
                break;
            case st::domain::AttachmentState::Cancelled:
                phase = QStringLiteral("已取消");
                break;
        }
        state_text = QStringLiteral("%1 · %2 · %3 / %4")
                         .arg(controller_->fileProgressDirection(),
                              controller_->fileProgressName(), phase,
                              format_size(total));
        if (!controller_->fileProgressError().isEmpty()) {
            state_text += QStringLiteral(" · ") + controller_->fileProgressError();
        }
    }
    if (fileProgressLabel_ != nullptr) {
        fileProgressLabel_->setText(state_text);
        fileProgressLabel_->setAccessibleName(QStringLiteral("文件传输状态: ") + state_text);
    }
    if (fileProgress_ != nullptr) {
        const int percent = total > 0
                                ? static_cast<int>(std::clamp<qint64>(
                                      done * 100 / total, 0, 100))
                                : 0;
        fileProgress_->setValue(percent);
    }
    const bool in_flight =
        state == static_cast<int>(st::domain::AttachmentState::Queued) ||
        state == static_cast<int>(st::domain::AttachmentState::Sending) ||
        state == static_cast<int>(st::domain::AttachmentState::WaitAccept) ||
        state == static_cast<int>(st::domain::AttachmentState::Receiving);
    if (sendFileButton_ != nullptr) sendFileButton_->setEnabled(!in_flight);
    if (cancelFileButton_ != nullptr) cancelFileButton_->setEnabled(in_flight);
}

void GateWindow::refreshClipboardUi() {
    if (controller_ == nullptr) return;
    if (clipTextCheck_ != nullptr) {
        const QSignalBlocker blocker(clipTextCheck_);
        clipTextCheck_->setChecked(controller_->clipboardTextEnabled());
    }
    if (clipImageCheck_ != nullptr) {
        const QSignalBlocker blocker(clipImageCheck_);
        clipImageCheck_->setChecked(controller_->clipboardImageEnabled());
    }
    if (clipPushCheck_ != nullptr) {
        const QSignalBlocker blocker(clipPushCheck_);
        clipPushCheck_->setChecked(controller_->clipboardPushOnConnect());
    }
    if (clipMaxCombo_ != nullptr) {
        const QSignalBlocker blocker(clipMaxCombo_);
        const int index = clipMaxCombo_->findData(controller_->clipboardImageMaxKb());
        if (index >= 0) clipMaxCombo_->setCurrentIndex(index);
    }
    if (clipStatusLabel_ != nullptr) {
        const QString text =
            QStringLiteral("剪贴板端口: %1 · 文本: %2 · 图片: %3 · 连接补推: %4")
                .arg(controller_->clipboardPortReady() ? QStringLiteral("就绪")
                                                       : QStringLiteral("不可用"),
                     controller_->clipboardTextEnabled() ? QStringLiteral("开")
                                                         : QStringLiteral("关"),
                     controller_->clipboardImageEnabled() ? QStringLiteral("开")
                                                          : QStringLiteral("关"),
                     controller_->clipboardPushOnConnect() ? QStringLiteral("开")
                                                           : QStringLiteral("关"));
        clipStatusLabel_->setText(text);
        clipStatusLabel_->setAccessibleName(text);
    }
    if (clipCurrentLabel_ != nullptr) {
        QString text = QStringLiteral("空（或尚未读取）");
        QString meta = QStringLiteral("等待剪贴板内容");
        if (!controller_->clipboardTextPreview().isEmpty()) {
            text = controller_->clipboardTextPreview();
            const int chars = QApplication::clipboard()->text().size();
            meta = QStringLiteral("文本 · %1 字符").arg(chars > 0 ? chars : text.size());
        } else if (!controller_->clipboardImagePreview().isEmpty()) {
            text = controller_->clipboardImagePreview();
            meta = QStringLiteral("图片 · PNG");
        }
        clipCurrentLabel_->setText(text);
        clipCurrentLabel_->setAccessibleName(text);
        if (clipMetaLabel_ != nullptr) {
            clipMetaLabel_->setText(meta);
            clipMetaLabel_->setAccessibleName(QStringLiteral("剪贴板摘要: ") + meta);
        }
    }
    if (clipRecordsTable_ != nullptr) {
        const QSignalBlocker blocker(clipRecordsTable_);
        clipRecordsTable_->setRowCount(0);
        const auto records = controller_->clipboardRecords();
        int row = 0;
        for (const auto& record : records) {
            clipRecordsTable_->insertRow(row);
            clipRecordsTable_->setItem(row, 0, new QTableWidgetItem(record.time));
            auto* kind_item = new QTableWidgetItem(record.kind);
            kind_item->setForeground(QColor(QStringLiteral("#3482FF")));
            clipRecordsTable_->setItem(row, 1, kind_item);
            clipRecordsTable_->setItem(row, 2, new QTableWidgetItem(record.size));
            auto* state_item = new QTableWidgetItem(record.state);
            if (record.state.contains(QStringLiteral("完成")) ||
                record.state.contains(QStringLiteral("成功"))) {
                state_item->setForeground(QColor(QStringLiteral("#35C759")));
            } else if (!record.state.isEmpty()) {
                state_item->setForeground(QColor(QStringLiteral("#FF3B30")));
            }
            clipRecordsTable_->setItem(row, 3, state_item);
            clipRecordsTable_->setItem(row, 4, new QTableWidgetItem(record.detail));
            ++row;
        }
    }
}

void GateWindow::refreshLanUi() {
    if (controller_ == nullptr) return;

    {
        setSegmentedCurrent(modeSeg_, controller_->connectionMode());
        setSegmentedCurrent(targetModeSeg_, controller_->connectionMode());
    }
    if (lanServerCheck_ != nullptr && !lanServerCheck_->hasFocus()) {
        const QSignalBlocker block(lanServerCheck_);
        lanServerCheck_->setChecked(controller_->lanServerEnabled());
    }
    if (lanDiscoveryCheck_ != nullptr && !lanDiscoveryCheck_->hasFocus()) {
        const QSignalBlocker block(lanDiscoveryCheck_);
        lanDiscoveryCheck_->setChecked(controller_->lanDiscoveryEnabled());
    }
    if (lanPortSpin_ != nullptr && !lanPortSpin_->hasFocus()) {
        const QSignalBlocker block(lanPortSpin_);
        lanPortSpin_->setValue(controller_->lanConfiguredPort());
    }
    if (pairCodeEdit_ != nullptr && !pairCodeEdit_->hasFocus()) {
        pairCodeEdit_->setText(controller_->lanPairCode());
    }
    if (deviceEdit_ != nullptr) {
        const bool bt_enabled = controller_->connectionMode() != QStringLiteral("lan");
        deviceEdit_->setEnabled(bt_enabled);
        if (addressEdit_ != nullptr) addressEdit_->setEnabled(bt_enabled);
    }

    if (lanStatusLabel_ != nullptr) {
        QString text;
        if (controller_->connectionMode() == QStringLiteral("bt") ||
            !controller_->lanServerEnabled()) {
            text = QStringLiteral("局域网: 已关闭");
        } else if (controller_->lanListening()) {
            text = QStringLiteral("局域网: 监听中 0.0.0.0:%1 · 发现: %2")
                       .arg(controller_->lanPort())
                       .arg(controller_->lanDiscoveryRunning() ? QStringLiteral("开")
                                                               : QStringLiteral("关"));
            if (!controller_->lanActiveDeviceName().isEmpty()) {
                text += QStringLiteral(" · 已连接: %1")
                            .arg(controller_->lanActiveDeviceName());
            }
        } else if (!controller_->lanLastError().isEmpty()) {
            text = QStringLiteral("局域网: 启动失败（%1）").arg(controller_->lanLastError());
        } else {
            text = QStringLiteral("局域网: 未启动");
        }
        lanStatusLabel_->setText(text);
        lanStatusLabel_->setAccessibleName(text);
    }

    if (lanAddressLabel_ != nullptr) {
        QString text;
        if (controller_->lanListening()) {
            QStringList endpoints;
            for (const auto& address : controller_->lanAddresses()) {
                endpoints << QStringLiteral("%1:%2").arg(address).arg(controller_->lanPort());
            }
            text = endpoints.isEmpty()
                       ? QStringLiteral("本机地址: 暂无局域网 IPv4")
                       : QStringLiteral("本机地址: %1").arg(endpoints.join(QStringLiteral("  ")));
            text += QStringLiteral(" · PC ID: %1").arg(controller_->lanPcId().left(8));
        }
        lanAddressLabel_->setText(text);
        lanAddressLabel_->setAccessibleName(QStringLiteral("局域网地址"));
    }

    if (transportLabel_ != nullptr) {
        const QString transport = controller_->activeTransport();
        const QString text = transport.isEmpty()
                                 ? QStringLiteral("传输: 未连接")
                                 : QStringLiteral("传输: %1").arg(transport);
        transportLabel_->setText(text);
        transportLabel_->setAccessibleName(text);
    }
    if (lanPairStatLabel_ != nullptr) {
        const QString code = controller_->lanPairCode();
        lanPairStatLabel_->setText(code.isEmpty() ? QStringLiteral("—") : code);
        lanPairStatLabel_->setAccessibleName(QStringLiteral("配对码: ") + code);
    }
    if (lanPairedStatLabel_ != nullptr) {
        const QString count =
            QStringLiteral("%1 台设备").arg(controller_->lanPairedDevices().size());
        lanPairedStatLabel_->setText(count);
        lanPairedStatLabel_->setAccessibleName(count);
    }
    if (capLanLabel_ != nullptr) {
        const bool running = controller_->lanListening();
        capLanLabel_->setText(running ? QStringLiteral("运行中")
                                      : QStringLiteral("未启动"));
        capLanLabel_->setStyleSheet(running ? QStringLiteral("color:#35C759;")
                                            : QStringLiteral("color:#8A8D96;"));
    }
    if (capAudioLabel_ != nullptr) {
        const bool audio = controller_->audioAvailable();
        const bool mic = controller_->micAvailable();
        capAudioLabel_->setText(audio && mic ? QStringLiteral("可用")
                                             : (audio ? QStringLiteral("音频可用")
                                                      : QStringLiteral("不可用")));
        capAudioLabel_->setStyleSheet(audio ? QStringLiteral("color:#35C759;")
                                            : QStringLiteral("color:#FF9F0A;"));
    }

    if (lanPairedList_ != nullptr) {
        QString selected;
        if (auto* current = lanPairedList_->currentItem()) {
            selected = current->data(Qt::UserRole).toString();
        }
        {
            const QSignalBlocker block(lanPairedList_);
            lanPairedList_->clear();
            for (const auto& device : controller_->lanPairedDevices()) {
                auto* item = new QListWidgetItem(
                    QStringLiteral("%1（%2）")
                        .arg(device.name.isEmpty() ? QStringLiteral("未知设备") : device.name,
                             device.device_id.left(8)),
                    lanPairedList_);
                item->setData(Qt::UserRole, device.device_id);
                if (!device.last_seen_at) {
                    item->setToolTip(QStringLiteral("尚未连接"));
                } else {
                    item->setToolTip(
                        QStringLiteral("最近连接: %1")
                            .arg(QDateTime::fromMSecsSinceEpoch(device.last_seen_at)
                                     .toString(QStringLiteral("yyyy-MM-dd HH:mm"))));
                }
                if (device.device_id == selected) lanPairedList_->setCurrentItem(item);
            }
        }
        if (lanRemoveButton_ != nullptr) {
            lanRemoveButton_->setEnabled(lanPairedList_->currentItem() != nullptr);
        }
    }
}

void GateWindow::appendLogLine(const QString& line) {
    if (logText_ == nullptr) return;
    logLines_.append(line);
    while (logLines_.size() > 1000) logLines_.removeFirst();
    pendingLogLines_.append(line);
    if (logFlushTimer_ == nullptr) {
        renderLogs();
    } else if (!logFlushTimer_->isActive()) {
        logFlushTimer_->start();
    }
}

void GateWindow::flushLogs() {
    if (logText_ == nullptr) {
        pendingLogLines_.clear();
        return;
    }
    if (pendingLogLines_.isEmpty()) return;
    const QString needle = logSearch_ != nullptr ? logSearch_->text().trimmed() : QString();
    const bool filtering =
        logFilter_ != QStringLiteral("ALL") || !needle.isEmpty();
    if (filtering) {
        pendingLogLines_.clear();
        renderLogs();
        return;
    }
    const QStringList batch = std::move(pendingLogLines_);
    pendingLogLines_.clear();
    // Append is O(batch); a full setHtml of 1000 lines per log line was O(n^2).
    for (const QString& line : batch) {
        logText_->append(logLineHtml(line));
    }
    auto* bar = logText_->verticalScrollBar();
    if (bar != nullptr) bar->setValue(bar->maximum());
}

void GateWindow::renderLogs() {
    if (logText_ == nullptr) return;
    if (logFlushTimer_ != nullptr) logFlushTimer_->stop();
    pendingLogLines_.clear();
    const QString needle = logSearch_ != nullptr ? logSearch_->text().trimmed() : QString();
    QStringList out;
    for (const QString& line : logLines_) {
        if (logFilter_ != QStringLiteral("ALL") &&
            !line.contains(QStringLiteral("[") + logFilter_ + QStringLiteral("]"))) {
            continue;
        }
        if (!needle.isEmpty() && !line.contains(needle, Qt::CaseInsensitive)) continue;
        out.append(line);
    }
    QString html = QStringLiteral(
        "<div style='font-family:Consolas,monospace;font-size:11px;color:#D7DAE0;'>");
    for (const QString& line : out) {
        html += logLineHtml(line) + QStringLiteral("<br/>");
    }
    html += QStringLiteral("</div>");
    logText_->setHtml(html);
    auto* bar = logText_->verticalScrollBar();
    if (bar != nullptr) bar->setValue(bar->maximum());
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

void GateWindow::refreshChatUi() {
    if (chatConversations_ == nullptr) return;
    auto* chat = controller_ != nullptr ? controller_->chatController() : nullptr;
    const QString previous = chatPeerKey_;
    const QSignalBlocker blocker(chatConversations_);
    {
        chatConversations_->clear();
        if (chat == nullptr) {
            selectChatPeer(QString(), QString(), false);
            return;
        }
        const auto conversations = chat->conversations();
        for (const auto& conversation : conversations) {
            auto* item = new QListWidgetItem(chatConversations_);
            item->setData(Qt::UserRole, conversation.peer_key);
            item->setData(Qt::UserRole + 1, conversation.peer_name);
            item->setSizeHint(QSize(0, 68));
            item->setToolTip(conversation.peer_name);

            auto* widget = new QWidget(chatConversations_);
            auto* row = new QHBoxLayout(widget);
            row->setContentsMargins(8, 7, 8, 7);
            row->setSpacing(10);
            auto* avatar = new QLabel(
                conversation.peer_name.isEmpty() ? QStringLiteral("?")
                                                 : conversation.peer_name.left(1),
                widget);
            avatar->setObjectName(QStringLiteral("convAvatar"));
            avatar->setFixedSize(40, 40);
            avatar->setAlignment(Qt::AlignCenter);
            row->addWidget(avatar);

            auto* text_column = new QVBoxLayout();
            text_column->setSpacing(2);
            auto* name_row = new QHBoxLayout();
            name_row->setSpacing(6);
            auto* name = new QLabel(conversation.peer_name, widget);
            name->setObjectName(QStringLiteral("convName"));
            name->setText(conversation.peer_name.left(16));
            name->setMaximumWidth(124);
            name_row->addWidget(name, 1);
            auto* time = new QLabel(widget);
            time->setObjectName(QStringLiteral("convTime"));
            if (conversation.last_message_at_ms > 0) {
                time->setText(QDateTime::fromMSecsSinceEpoch(conversation.last_message_at_ms)
                                  .toString(QStringLiteral("MM-dd HH:mm")));
            }
            name_row->addWidget(time, 0, Qt::AlignRight);
            text_column->addLayout(name_row);

            auto* preview_row = new QHBoxLayout();
            preview_row->setSpacing(6);
            auto* preview = new QLabel(widget);
            preview->setObjectName(QStringLiteral("convPreview"));
            QString preview_text = QStringLiteral("尚无消息");
            const auto newest = chat->messages(conversation.peer_key, 0, 1);
            if (!newest.isEmpty()) {
                const auto& message = newest.front();
                if (message.kind == st::domain::MessageKind::Text) {
                    preview_text = message.text.simplified();
                } else if (message.attachment.has_value()) {
                    preview_text = QStringLiteral("附件：") + message.attachment->name;
                }
            }
            preview->setText(preview_text.left(42));
            preview_row->addWidget(preview, 1);
            if (conversation.unread_count > 0) {
                auto* badge = new QLabel(
                    conversation.unread_count > 99
                        ? QStringLiteral("99+")
                        : QString::number(conversation.unread_count),
                    widget);
                badge->setObjectName(QStringLiteral("convBadge"));
                badge->setAlignment(Qt::AlignCenter);
                badge->setMinimumWidth(18);
                badge->setFixedHeight(16);
                preview_row->addWidget(badge, 0, Qt::AlignRight);
            }
            text_column->addLayout(preview_row);
            row->addLayout(text_column, 1);
            chatConversations_->setItemWidget(item, widget);
        }
    }

    int target = -1;
    for (int i = 0; i < chatConversations_->count(); ++i) {
        if (chatConversations_->item(i)->data(Qt::UserRole).toString() == previous) {
            target = i;
            break;
        }
    }
    if (target < 0 && chatConversations_->count() > 0) target = 0;
    if (target >= 0) {
        chatConversations_->setCurrentRow(target);
        auto* item = chatConversations_->item(target);
        selectChatPeer(item->data(Qt::UserRole).toString(),
                       item->data(Qt::UserRole + 1).toString(), false);
    } else {
        selectChatPeer(QString(), QString(), false);
    }
}

void GateWindow::selectChatPeer(const QString& peer_key, const QString& peer_name,
                                bool mark_seen) {
    chatPeerKey_ = peer_key;
    chatPeerNameValue_ = peer_name;
    if (chatPeerName_ != nullptr) {
        const QString title = peer_name.isEmpty() ? QStringLiteral("未选择会话") : peer_name;
        chatPeerName_->setText(title);
        chatPeerName_->setAccessibleName(QStringLiteral("当前会话: ") + title);
    }
    if (chatPeerMeta_ != nullptr) {
        chatPeerMeta_->setText(peer_key.isEmpty()
                                   ? QStringLiteral("连接手机后，从左侧选择会话或等待新消息")
                                   : QStringLiteral("会话已保存 · 附件自动接收 · 协议 v2.0"));
    }
    const bool online = controller_ != nullptr &&
                        !controller_->activeTransport().isEmpty();
    const bool enabled = !peer_key.isEmpty() && online;
    if (chatInput_ != nullptr) chatInput_->setEnabled(enabled);
    if (chatSendButton_ != nullptr) chatSendButton_->setEnabled(enabled);
    if (chatAttachButton_ != nullptr) chatAttachButton_->setEnabled(enabled);
    refreshChatThread();
    if (mark_seen && !peer_key.isEmpty()) {
        auto* chat = controller_ != nullptr ? controller_->chatController() : nullptr;
        if (chat != nullptr) {
            QTimer::singleShot(0, this, [this, chat, peer_key]() {
                chat->markSeen(peer_key);
            });
        }
    }
}

void GateWindow::refreshChatThread() {
    if (chatMessagesLayout_ == nullptr) return;
    clearLayout(chatMessagesLayout_);
    auto* chat = controller_ != nullptr ? controller_->chatController() : nullptr;
    if (chatFilesTable_ != nullptr) chatFilesTable_->setRowCount(0);
    if (chat == nullptr || chatPeerKey_.isEmpty()) {
        auto* empty = new QLabel(QStringLiteral("连接手机后，这里会显示会话与消息。"),
                                 chatMessagesHost_);
        empty->setObjectName(QStringLiteral("chatEmpty"));
        empty->setAlignment(Qt::AlignCenter);
        empty->setWordWrap(true);
        chatMessagesLayout_->addStretch(1);
        chatMessagesLayout_->addWidget(empty);
        chatMessagesLayout_->addStretch(1);
        return;
    }

    const auto messages = chat->messages(chatPeerKey_, 0, 200);
    qInfo() << "[chat-ui] thread" << chatPeerKey_ << "messages=" << messages.size();
    if (messages.isEmpty()) {
        auto* empty = new QLabel(QStringLiteral("还没有消息，发第一条吧。"), chatMessagesHost_);
        empty->setObjectName(QStringLiteral("chatEmpty"));
        empty->setAlignment(Qt::AlignCenter);
        chatMessagesLayout_->addStretch(1);
        chatMessagesLayout_->addWidget(empty);
        chatMessagesLayout_->addStretch(1);
    } else {
        for (int i = messages.size() - 1; i >= 0; --i) {
            appendChatMessage(messages[i]);
        }
        chatMessagesLayout_->addStretch(1);
        QTimer::singleShot(0, this, [this]() {
            if (chatScroll_ == nullptr) return;
            auto* bar = chatScroll_->verticalScrollBar();
            bar->setValue(bar->maximum());
        });
    }

    if (chatFilesTable_ != nullptr) {
        const auto files = chat->messages(chatPeerKey_, 0, 500);
        int row = 0;
        for (const auto& message : files) {
            if (message.kind != st::domain::MessageKind::File ||
                !message.attachment.has_value()) {
                continue;
            }
            const auto& attachment = *message.attachment;
            chatFilesTable_->insertRow(row);
            chatFilesTable_->setItem(
                row, 0,
                new QTableWidgetItem(QDateTime::fromMSecsSinceEpoch(message.sent_at_ms)
                                         .toString(QStringLiteral("MM-dd HH:mm"))));
            auto* name = new QTableWidgetItem(attachment.name);
            name->setData(Qt::UserRole, attachment.local_path);
            chatFilesTable_->setItem(row, 1, name);
            chatFilesTable_->setItem(row, 2, new QTableWidgetItem(format_size(attachment.size)));
            const QString state =
                message.transfer == st::domain::TransferState::Completed
                    ? (message.direction == st::domain::MessageDirection::Out
                           ? QStringLiteral("已送达")
                           : QStringLiteral("已接收"))
                    : chatTransferText(message.transfer);
            chatFilesTable_->setItem(row, 3, new QTableWidgetItem(state));
            chatFilesTable_->setItem(
                row, 4,
                new QTableWidgetItem(message.direction == st::domain::MessageDirection::Out
                                         ? QStringLiteral("发送")
                                         : QStringLiteral("接收")));
            ++row;
        }
    }
}

void GateWindow::appendChatMessage(const st::domain::ChatMessage& message) {
    if (chatMessagesLayout_ == nullptr) return;
    const bool outgoing = message.direction == st::domain::MessageDirection::Out;
    const bool file = message.kind == st::domain::MessageKind::File;

    auto* row_widget = new QWidget(chatMessagesHost_);
    auto* row = new QHBoxLayout(row_widget);
    row->setContentsMargins(0, 3, 0, 3);
    row->setSpacing(0);

    auto* column_widget = new QWidget(row_widget);
    auto* column = new QVBoxLayout(column_widget);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(3);

    auto* bubble = new QFrame(column_widget);
    bubble->setObjectName(file ? QStringLiteral("chatBubbleFile")
                               : (outgoing ? QStringLiteral("chatBubbleOut")
                                           : QStringLiteral("chatBubbleIn")));
    bubble->setFrameShape(QFrame::NoFrame);
    bubble->setMaximumWidth(560);
    auto* bubble_layout = new QVBoxLayout(bubble);
    bubble_layout->setContentsMargins(13, 9, 13, 9);
    bubble_layout->setSpacing(6);

    if (file && message.attachment.has_value()) {
        const auto& attachment = *message.attachment;
        if (!attachment.thumbnail_path.isEmpty()) {
            QPixmap preview(attachment.thumbnail_path);
            if (!preview.isNull()) {
                auto* image = new QLabel(bubble);
                image->setPixmap(preview.scaled(320, 220, Qt::KeepAspectRatio,
                                                Qt::SmoothTransformation));
                image->setAlignment(Qt::AlignLeft);
                bubble_layout->addWidget(image);
            }
        }
        QString body = attachment.name + QStringLiteral("\n") + format_size(attachment.size);
        if (message.transfer != st::domain::TransferState::Completed &&
            message.transfer != st::domain::TransferState::None) {
            body += QStringLiteral(" · ") + chatTransferText(message.transfer);
        }
        bubble->setMinimumWidth(300);
        auto* text = new QLabel(body, bubble);
        text->setObjectName(QStringLiteral("bubbleTextFile"));
        text->setWordWrap(true);
        text->setTextFormat(Qt::PlainText);
        text->setTextInteractionFlags(Qt::TextSelectableByMouse);
        bubble_layout->addWidget(text);
        if (!attachment.local_path.isEmpty() && QFileInfo::exists(attachment.local_path)) {
            auto* open = new QPushButton(QStringLiteral("打开文件"), bubble);
            open->setObjectName(QStringLiteral("chatOpenFile"));
            open->setCursor(Qt::PointingHandCursor);
            const QString path = attachment.local_path;
            connect(open, &QPushButton::clicked, this, [path]() {
                QDesktopServices::openUrl(QUrl::fromLocalFile(path));
            });
            bubble_layout->addWidget(open, 0, Qt::AlignLeft);
        }
    } else {
        auto* text = new QLabel(message.text, bubble);
        text->setObjectName(outgoing ? QStringLiteral("bubbleTextOut")
                                     : QStringLiteral("bubbleTextIn"));
        text->setWordWrap(true);
        text->setTextFormat(Qt::PlainText);
        text->setTextInteractionFlags(Qt::TextSelectableByMouse);
        const int ideal = text->fontMetrics().horizontalAdvance(message.text) + 34;
        text->setMinimumWidth(std::clamp(ideal, 100, 460));
        bubble_layout->addWidget(text);
    }
    column->addWidget(bubble, 0,
                      outgoing ? Qt::AlignRight : Qt::AlignLeft);

    QString meta = QDateTime::fromMSecsSinceEpoch(message.sent_at_ms)
                       .toString(QStringLiteral("HH:mm"));
    if (file) {
        if (message.transfer == st::domain::TransferState::Completed) {
            meta += outgoing ? QStringLiteral(" · 已送达") : QStringLiteral(" · 已接收");
        } else if (message.transfer != st::domain::TransferState::None) {
            meta += QStringLiteral(" · ") + chatTransferText(message.transfer);
        }
    } else {
        meta += QStringLiteral(" · ") +
                (outgoing ? chatDeliveryText(message.delivery) : QStringLiteral("已接收"));
    }
    auto* meta_label = new QLabel(meta, column_widget);
    meta_label->setObjectName(outgoing ? QStringLiteral("chatMetaOut")
                                       : QStringLiteral("chatMetaIn"));
    meta_label->setAlignment(outgoing ? Qt::AlignRight : Qt::AlignLeft);
    column->addWidget(meta_label);

    if (outgoing) {
        row->addStretch(1);
        row->addWidget(column_widget);
    } else {
        row->addWidget(column_widget);
        row->addStretch(1);
    }
    chatMessagesLayout_->addWidget(row_widget);
}

void GateWindow::sendChatInput() {
    if (chatInput_ == nullptr || chatPeerKey_.isEmpty() || controller_ == nullptr) return;
    auto* chat = controller_->chatController();
    if (chat == nullptr) return;
    const QString text = chatInput_->toPlainText().trimmed();
    if (text.isEmpty()) return;
    QString error;
    if (!chat->sendText(chatPeerKey_, text, &error)) {
        QMessageBox::warning(this, QStringLiteral("发送消息"), error);
        return;
    }
    chatInput_->clear();
    appendLog(QStringLiteral("消息发送"), text.left(40));
}

void GateWindow::sendChatAttachmentFile(const QString& path) {
    if (chatPeerKey_.isEmpty() || controller_ == nullptr) {
        QMessageBox::information(this, QStringLiteral("发送附件"),
                                 QStringLiteral("请先在左侧选择会话。"));
        return;
    }
    auto* chat = controller_->chatController();
    if (chat == nullptr) return;
    const QFileInfo info(path);
    if (!info.isFile()) return;
    QString error;
    if (!chat->sendAttachment(chatPeerKey_, path, {}, &error)) {
        QMessageBox::warning(this, QStringLiteral("发送附件"), error);
        return;
    }
    appendLog(QStringLiteral("附件发送"), info.fileName());
}

void GateWindow::onChatMessageReceived(const QString& peer_key, const QString& peer_name,
                                       const QString& preview) {
    const bool viewing = isActiveWindow() && stack_ != nullptr &&
                         stack_->currentIndex() == 2 && chatPeerKey_ == peer_key;
    appendLog(QStringLiteral("新消息"),
              QStringLiteral("%1: %2").arg(peer_name, preview.left(60)));
    if (viewing) return;
    if (tray_ != nullptr && tray_->isVisible()) {
        const QString body = preview.startsWith(QStringLiteral("收到附件"))
                                 ? QStringLiteral("收到一个附件")
                                 : QStringLiteral("收到一条新消息");
        tray_->showMessage(QStringLiteral("SimpleTouch · ") + peer_name, body,
                           QSystemTrayIcon::Information, 4000);
    }
    QApplication::alert(this);
}

void GateWindow::appendLog(const QString& event, const QString& result) {
    if (logTable_ == nullptr) return;
    const int row = 0;
    logTable_->insertRow(row);
    const QString time = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
    auto* time_item = new QTableWidgetItem(time);
    time_item->setForeground(QColor(darkTheme_ ? QStringLiteral("#9A9DA6")
                                                : QStringLiteral("#8A8D96")));
    logTable_->setItem(row, 0, time_item);
    auto* event_item = new QTableWidgetItem(event);
    event_item->setForeground(QColor(darkTheme_ ? QStringLiteral("#A8ACB6")
                                                 : QStringLiteral("#5A5D66")));
    logTable_->setItem(row, 1, event_item);
    auto* result_item = new QTableWidgetItem(result);
    if (result.contains(QStringLiteral("失败")) || result.contains(QStringLiteral("错误"))) {
        result_item->setForeground(QColor(QStringLiteral("#FF3B30")));
    } else if (!result.isEmpty()) {
        result_item->setForeground(QColor(QStringLiteral("#35C759")));
    }
    logTable_->setItem(row, 2, result_item);
    if (logTable_->rowCount() > 100) logTable_->removeRow(100);
}

}  // namespace st::ui
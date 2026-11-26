// qt_ui_poc.cpp — Qt6 Widgets main-window skeleton POC (SimpleTouch 0.29.0 parity check)
//
// Validates the UI-migration risk points before any rewrite commitment:
//   1. frameless custom 40px title bar while PRESERVING Aero Snap / double-click
//      maximize / resize (WM_NCCALCSIZE + WM_NCHITTEST, the WPF WindowChrome equivalent)
//   2. collapsible left nav rail 200<->64 px (0.29.0 navCollapsed)
//   3. six-page QStackedWidget shell styled with the 0.29.0 WinUI-light tokens
//   4. tray icon (QSystemTrayIcon, replaces WinForms NotifyIcon)
//   5. self-screenshot via QWidget::grab for automated visual verification
//
// Usage: qt_ui_poc.exe [--grab <path>]   (--grab saves a PNG then exits)
//
// Keep in mind: ZCode-spawned GUI processes live on an isolated desktop (经验 #15),
// so run this manually to feel Aero Snap; --grab verification works from anywhere.

#define NOMINMAX
#include <windows.h>
#pragma comment(lib, "user32.lib")

#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QStackedWidget>
#include <QStyle>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include <cstdio>

namespace {

constexpr int kTitleHeight = 40;
constexpr int kRailWidth = 200;
constexpr int kRailCollapsedWidth = 64;
constexpr int kResizeBorder = 8;
constexpr int kWinBtnWidth = 46;

const char kQss[] = R"(
#root, #titlebar { background:#F3F3F3; }
#appTitle { font-size:13px; color:#1A1A1A; font-weight:600; }
#rail { background:#FBFBFB; border-right:1px solid #E8E8E8; }
QPushButton#nav { border:none; text-align:left; padding:10px 18px; color:#444444;
                  font-size:13px; background:transparent; border-left:3px solid transparent; }
QPushButton#nav:hover { background:#EFEFEF; }
QPushButton#nav:checked { background:#EAF2FB; color:#0067C0; border-left:3px solid #0067C0; }
QFrame#card { background:#FFFFFF; border:1px solid #E5E5E5; border-radius:8px; }
QPushButton#accent { background:#0067C0; color:#FFFFFF; border:none; border-radius:4px;
                     padding:8px 18px; font-size:13px; }
QPushButton#accent:hover { background:#1974C6; }
QPushButton#accent:disabled { background:#B0CBDD; }
QPushButton#winbtn { background:transparent; border:none; color:#444444; font-size:12px; }
QPushButton#winbtn:hover { background:#E5E5E5; }
QPushButton#closebtn { background:transparent; border:none; color:#444444; font-size:12px; }
QPushButton#closebtn:hover { background:#C42B1C; color:#FFFFFF; }
#pageTitle { font-size:18px; font-weight:600; color:#1A1A1A; }
#muted { color:#8A8A8A; font-size:12px; }
QLabel#statusOk { color:#0F7B0F; font-size:13px; font-weight:600; }
)";

short signedLow(LPARAM v) { return static_cast<short>(LOWORD(v)); }
short signedHigh(LPARAM v) { return static_cast<short>(HIWORD(v)); }

class MainWindow : public QWidget
{
    Q_OBJECT
public:
    MainWindow()
    {
        setObjectName("root");
        setWindowTitle("SimpleTouch Agent");
        resize(980, 640);
        setStyleSheet(kQss);

        buildUi();
        buildTray();
    }

    // --grab <path>
    QString grabPath;

protected:
    // WPF WindowChrome equivalent: keep WS_OVERLAPPEDWINDOW (=> Aero Snap, animations,
    // resize) but reclaim the whole window as client area and hand out HTCAPTION for
    // our own 40px title bar.
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override
    {
        if (eventType != "windows_generic_MSG")
            return QWidget::nativeEvent(eventType, message, result);
        MSG *msg = static_cast<MSG *>(message);
        switch (msg->message) {
        case WM_NCCALCSIZE: {
            if (msg->wParam != TRUE)
                break; // let Qt/DefWindowProc handle
            auto *rc = reinterpret_cast<RECT *>(msg->lParam);
            if (IsZoomed(msg->hwnd)) {
                // maximized: re-inset by the frame so content doesn't hang off-screen
                const int fx = GetSystemMetrics(SM_CXFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
                const int fy = GetSystemMetrics(SM_CYFRAME) + GetSystemMetrics(SM_CXPADDEDBORDER);
                rc->left += fx; rc->top += fy; rc->right -= fx; rc->bottom -= fy;
            }
            *result = 0;
            return true;
        }
        case WM_NCHITTEST: {
            RECT rc;
            GetWindowRect(msg->hwnd, &rc);
            const int gx = signedLow(msg->lParam) - rc.left;
            const int gy = signedHigh(msg->lParam) - rc.top;
            const int w = int(rc.right - rc.left);
            const qreal dpr = devicePixelRatioF();
            if (!IsZoomed(msg->hwnd)) {
                if (gx <= kResizeBorder && gy <= kResizeBorder) { *result = HTTOPLEFT; return true; }
                if (gx >= w - kResizeBorder && gy <= kResizeBorder) { *result = HTTOPRIGHT; return true; }
                if (gx <= kResizeBorder && gy >= int(rc.bottom - rc.top) - kResizeBorder) { *result = HTBOTTOMLEFT; return true; }
                if (gx >= w - kResizeBorder && gy >= int(rc.bottom - rc.top) - kResizeBorder) { *result = HTBOTTOMRIGHT; return true; }
                if (gx <= kResizeBorder) { *result = HTLEFT; return true; }
                if (gx >= w - kResizeBorder) { *result = HTRIGHT; return true; }
                if (gy <= kResizeBorder) { *result = HTTOP; return true; }
                if (gy >= int(rc.bottom - rc.top) - kResizeBorder) { *result = HTBOTTOM; return true; }
            }
            const int titleH = int(kTitleHeight * dpr);
            if (gy < titleH) {
                // keep the toggle button (left) and window buttons (right) clickable
                if (gx > kRailCollapsedWidth / 2 + 8 && gx < w - kWinBtnWidth * 3) {
                    *result = HTCAPTION;
                    return true;
                }
            }
            *result = HTCLIENT;
            return true;
        }
        default:
            break;
        }
        return QWidget::nativeEvent(eventType, message, result);
    }

private slots:
    void toggleRail()
    {
        m_railCollapsed = !m_railCollapsed;
        m_rail->setFixedWidth(m_railCollapsed ? kRailCollapsedWidth : kRailWidth);
        for (int i = 0; i < m_navButtons.size(); ++i)
            m_navButtons[i]->setText(m_railCollapsed ? m_navGlyphs[i] : m_navLabels[i]);
        m_railButtons[0]->setText(m_railCollapsed ? "≡" : "≡ SimpleTouch");
    }

private:
    void buildUi()
    {
        auto *rootLayout = new QVBoxLayout(this);
        rootLayout->setContentsMargins(0, 0, 0, 0);
        rootLayout->setSpacing(0);

        // --- title bar ---
        auto *titlebar = new QWidget(this);
        titlebar->setObjectName("titlebar");
        titlebar->setFixedHeight(kTitleHeight);
        auto *tb = new QHBoxLayout(titlebar);
        tb->setContentsMargins(8, 0, 0, 0);
        tb->setSpacing(6);
        auto *toggle = new QPushButton("≡ SimpleTouch", titlebar);
        toggle->setObjectName("winbtn");
        toggle->setCursor(Qt::PointingHandCursor);
        toggle->setFixedSize(120, kTitleHeight);
        connect(toggle, &QPushButton::clicked, this, &MainWindow::toggleRail);
        m_railButtons.append(toggle);
        auto *appTitle = new QLabel("SimpleTouch Agent", titlebar);
        appTitle->setObjectName("appTitle");
        tb->addWidget(toggle);
        tb->addWidget(appTitle);
        tb->addStretch();
        const QString glyph[3] = { "─", "□", "✕" };
        for (int i = 0; i < 3; ++i) {
            auto *b = new QPushButton(glyph[i], titlebar);
            b->setObjectName(i == 2 ? "closebtn" : "winbtn");
            b->setFixedSize(kWinBtnWidth, kTitleHeight);
            if (i == 0) connect(b, &QPushButton::clicked, this, &QWidget::showMinimized);
            if (i == 1) connect(b, &QPushButton::clicked, this, []() {
                QWidget *w = QApplication::activeWindow();
                if (w) w->setWindowState(w->windowState() ^ Qt::WindowMaximized);
            });
            if (i == 2) connect(b, &QPushButton::clicked, qApp, &QCoreApplication::quit);
            tb->addWidget(b);
        }
        rootLayout->addWidget(titlebar);

        // --- body: rail + pages ---
        auto *body = new QHBoxLayout();
        body->setContentsMargins(0, 0, 0, 0);
        body->setSpacing(0);

        m_rail = new QFrame(this);
        m_rail->setObjectName("rail");
        m_rail->setFixedWidth(kRailWidth);
        auto *railLayout = new QVBoxLayout(m_rail);
        railLayout->setContentsMargins(0, 8, 0, 8);
        railLayout->setSpacing(2);

        const QString labels[6] = { "连接", "文件", "剪贴板", "设置", "日志", "后续功能" };
        const QString glyphs[6] = { "⌂", "▤", "⧉", "⚙", "≡", "…" };
        m_group = new QButtonGroup(this);
        m_group->setExclusive(true);
        for (int i = 0; i < 6; ++i) {
            auto *b = new QPushButton(labels[i], m_rail);
            b->setObjectName("nav");
            b->setCheckable(true);
            b->setCursor(Qt::PointingHandCursor);
            b->setFixedHeight(40);
            m_group->addButton(b, i);
            railLayout->addWidget(b);
            m_navButtons.append(b);
            m_navLabels.append(labels[i]);
            m_navGlyphs.append(glyphs[i]);
            connect(b, &QPushButton::clicked, this, [this, i]() { m_stack->setCurrentIndex(i); });
        }
        m_navButtons[0]->setChecked(true);
        railLayout->addStretch();
        auto *ver = new QLabel("v0.37.0 · Qt POC", m_rail);
        ver->setObjectName("muted");
        railLayout->addWidget(ver);
        body->addWidget(m_rail);

        m_stack = new QStackedWidget(this);
        for (int i = 0; i < 6; ++i)
            m_stack->addWidget(makePage(labels[i], i));
        body->addWidget(m_stack, 1);
        rootLayout->addLayout(body, 1);

        // body background
        m_stack->setStyleSheet("QStackedWidget { background:#F3F3F3; }");
    }

    QWidget *makePage(const QString &title, int index)
    {
        auto *page = new QWidget(this);
        auto *lay = new QVBoxLayout(page);
        lay->setContentsMargins(24, 20, 24, 20);
        lay->setSpacing(12);
        auto *h = new QLabel(title, page);
        h->setObjectName("pageTitle");
        lay->addWidget(h);

        auto *card = new QFrame(page);
        card->setObjectName("card");
        auto *cl = new QVBoxLayout(card);
        cl->setContentsMargins(16, 14, 16, 14);
        cl->setSpacing(8);
        if (index == 0) { // Connection page — closest analogue of the real page
            auto *row = new QHBoxLayout();
            auto *st = new QLabel("● 已连接 · M2105K81AC", card);
            st->setObjectName("statusOk");
            row->addWidget(st);
            row->addStretch();
            cl->addLayout(row);
            auto *muted = new QLabel("连接通道:局域网 · 192.168.98.155 · RTT avg 63ms", card);
            muted->setObjectName("muted");
            cl->addWidget(muted);
            auto *btns = new QHBoxLayout();
            auto *start = new QPushButton("启动监听", card);
            start->setObjectName("accent");
            auto *stop = new QPushButton("停止监听", card);
            btns->addWidget(start);
            btns->addWidget(stop);
            btns->addStretch();
            cl->addLayout(btns);
        } else {
            auto *l1 = new QLabel(QString("这是「%1」页的占位内容（Qt Widgets 骨架 POC）。").arg(title), card);
            auto *l2 = new QLabel("对应 WPF Views/*.xaml 的迁移目标，此处仅验证壳层能力。", card);
            l2->setObjectName("muted");
            cl->addWidget(l1);
            cl->addWidget(l2);
            cl->addStretch();
        }
        lay->addWidget(card);
        lay->addStretch();
        return page;
    }

    void buildTray()
    {
        m_tray = new QSystemTrayIcon(this);
        m_tray->setIcon(style()->standardIcon(QStyle::SP_ComputerIcon));
        m_tray->setToolTip("SimpleTouch Agent (Qt POC)");
        auto *menu = new QMenu();
        auto *open = new QAction("打开主窗口", menu);
        connect(open, &QAction::triggered, this, [this]() {
            showNormal();
            activateWindow();
        });
        auto *quit = new QAction("退出", menu);
        connect(quit, &QAction::triggered, qApp, &QCoreApplication::quit);
        menu->addAction(open);
        menu->addAction(quit);
        auto *ctx = new QMenu();
        ctx->addAction(open);
        ctx->addAction(quit);
        m_tray->setContextMenu(ctx);
        m_tray->show();
    }

    QFrame *m_rail = nullptr;
    QStackedWidget *m_stack = nullptr;
    QButtonGroup *m_group = nullptr;
    QSystemTrayIcon *m_tray = nullptr;
    QVector<QPushButton *> m_navButtons;
    QVector<QString> m_navLabels;
    QVector<QString> m_navGlyphs;
    QVector<QPushButton *> m_railButtons;
    bool m_railCollapsed = false;
};

} // namespace

#include "main.moc"

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    MainWindow w;
    w.show();

    const QStringList args = app.arguments();
    const int gi = args.indexOf("--grab");
    if (gi >= 0 && gi + 1 < args.size()) {
        const QString path = args.at(gi + 1);
        QTimer::singleShot(1200, &w, [&w, path]() {
            const QPixmap pix = w.grab();
            if (pix.save(path))
                std::printf("[grab] saved %s (%dx%d)\n", qUtf8Printable(path),
                            pix.width(), pix.height());
            else
                std::printf("[grab] FAILED to save %s\n", qUtf8Printable(path));
            std::fflush(stdout);
            QCoreApplication::quit();
        });
    }
    return app.exec();
}

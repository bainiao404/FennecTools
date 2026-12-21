#include "widgets_basic.h"

#include "todo_content.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <QAbstractItemModel>
#include <QAbstractItemView>
#include <QButtonGroup>
#include <QCalendarWidget>
#include <QCheckBox>
#include <QContextMenuEvent>
#include <QDate>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDrag>
#include <QFileDialog>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QFrame>
#include <QGraphicsDropShadowEffect>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QEnterEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPointer>
#include <QPushButton>
#include <QResizeEvent>
#include <QScreen>
#include <QScrollArea>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QStringList>
#include <QStyledItemDelegate>
#include <QStyle>
#include <QStyleOptionViewItem>
#include <QTextEdit>
#include <QTime>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

#include "fennec/addon/addon_api.h"
#include "folder_items.h"
#include "widget_catalog.h"
#include "widgets_content.h"
#include "widgets_host.h"

namespace fennec::negone {
namespace {

QLabel* widget_label(const QString& text, const QString& object_name, QWidget* parent) {
    auto* label = new QLabel(text, parent);
    label->setObjectName(object_name);
    return label;
}

void clear_layout(QLayout* layout) {
    if (layout == nullptr) return;
    while (QLayoutItem* item = layout->takeAt(0)) {
        if (QWidget* widget = item->widget()) widget->deleteLater();
        delete item;
    }
}

void show_toast(const WidgetEnvironment& environment, const QString& text) {
    if (environment.toast) environment.toast(text);
}

void tap_key(WORD virtual_key) {
    INPUT input{};
    input.type = INPUT_KEYBOARD;
    input.ki.wVk = virtual_key;
    SendInput(1, &input, sizeof(input));
    input.ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(1, &input, sizeof(input));
}

class ClockContent final : public QWidget {
public:
    explicit ClockContent(QWidget* parent) : QWidget(parent) {
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(2);
        time_ = widget_label(QString(), QStringLiteral("negoneClockTime"), this);
        date_ = widget_label(QString(), QStringLiteral("negoneClockDate"), this);
        layout->addWidget(time_);
        layout->addWidget(date_);
        layout->addStretch(1);
        timer_ = new QTimer(this);
        timer_->setInterval(1000);
        connect(timer_, &QTimer::timeout, this, [this]() { refresh(); });
        timer_->start();
        refresh();
    }

private:
    void refresh() {
        time_->setText(QTime::currentTime().toString(QStringLiteral("HH:mm")));
        date_->setText(QLocale(QLocale::Chinese)
                           .toString(QDate::currentDate(), QStringLiteral("M月d日 dddd")));
    }

    QLabel* time_ = nullptr;
    QLabel* date_ = nullptr;
    QTimer* timer_ = nullptr;
};

class NoteContent final : public QWidget {
public:
    NoteContent(QJsonObject config, WidgetConfigUpdate update, QWidget* parent)
        : QWidget(parent), config_(std::move(config)), update_(std::move(update)) {
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        edit_ = new QTextEdit(this);
        edit_->setObjectName(QStringLiteral("negoneNoteEdit"));
        edit_->setAcceptRichText(false);
        edit_->setFrameShape(QFrame::NoFrame);
        edit_->setPlaceholderText(QStringLiteral("点击记录…"));
        edit_->setPlainText(config_.value(QStringLiteral("text")).toString());
        layout->addWidget(edit_);
        save_timer_ = new QTimer(this);
        save_timer_->setSingleShot(true);
        save_timer_->setInterval(600);
        connect(edit_, &QTextEdit::textChanged, this,
                [this]() { save_timer_->start(); });
        connect(save_timer_, &QTimer::timeout, this, [this]() {
            config_[QStringLiteral("text")] = edit_->toPlainText();
            if (update_) update_(config_);
        });
    }

private:
    QJsonObject config_;
    WidgetConfigUpdate update_;
    QTextEdit* edit_ = nullptr;
    QTimer* save_timer_ = nullptr;
};

class SystemContent final : public QWidget {
public:
    explicit SystemContent(const WidgetEnvironment& environment, QWidget* parent)
        : QWidget(parent), environment_(environment) {
        auto* grid = new QGridLayout(this);
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setSpacing(4);
        auto add = [this, grid](const QString& text, int row, int col,
                                std::function<void()> action) {
            auto* button = new QToolButton(this);
            button->setObjectName(QStringLiteral("negoneSystemButton"));
            button->setText(text);
            button->setCursor(Qt::PointingHandCursor);
            button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
            connect(button, &QToolButton::clicked, this, std::move(action));
            grid->addWidget(button, row, col);
        };
        add(QStringLiteral("静音"), 0, 0, [this]() { tap_key(VK_VOLUME_MUTE); });
        add(QStringLiteral("截图"), 0, 1, [this]() {
            const auto result = ShellExecuteW(nullptr, L"open", L"ms-screenclip:",
                                              nullptr, nullptr, SW_SHOWNORMAL);
            if (reinterpret_cast<qintptr>(result) <= 32) {
                show_toast(environment_, QStringLiteral("无法启动截图工具"));
            }
        });
        add(QStringLiteral("锁屏"), 1, 0, [this]() {
            if (!LockWorkStation()) {
                show_toast(environment_, QStringLiteral("锁屏失败"));
            }
        });
        add(QStringLiteral("设置"), 1, 1, [this]() {
            if (environment_.services == nullptr) return;
            const auto result = environment_.services->invoke(
                QStringLiteral("app.openPage"),
                QJsonObject{{QStringLiteral("page"), QStringLiteral("settings")}});
            if (!result.value(QStringLiteral("ok")).toBool()) {
                show_toast(environment_, result.value(QStringLiteral("error")).toString());
            }
        });
    }

private:
    WidgetEnvironment environment_;
};

QString shortcut_label_for(const QString& path) {
    if (path.startsWith(QStringLiteral("http://")) ||
        path.startsWith(QStringLiteral("https://"))) {
        const QString host = QUrl(path).host();
        return host.isEmpty() ? path : host;
    }
    const QFileInfo info(path);
    const QString label = info.completeBaseName();
    return label.isEmpty() ? info.fileName() : label;
}

bool is_web_shortcut(const QString& path) {
    const QUrl url(path);
    const QString scheme = url.scheme().toLower();
    return url.isValid() && !url.host().isEmpty() &&
           (scheme == QStringLiteral("http") || scheme == QStringLiteral("https"));
}

QIcon favicon_icon_from_png(const QByteArray& png) {
    if (png.isEmpty()) return {};
    QPixmap pixmap;
    if (!pixmap.loadFromData(png)) return {};
    return QIcon(pixmap);
}

QIcon shortcut_icon_for(const QString& path, QWidget* widget) {
    if (path.startsWith(QStringLiteral("http://")) ||
        path.startsWith(QStringLiteral("https://"))) {
        return widget->style()->standardIcon(QStyle::SP_FileLinkIcon);
    }
    QFileIconProvider provider;
    return provider.icon(QFileInfo(path));
}

constexpr int kTileLabelHeight = 18;

QFont tile_label_font(const QWidget* widget) {
    QFont font = widget->font();
    font.setFamilies({QStringLiteral("Microsoft YaHei UI"),
                      QStringLiteral("Microsoft YaHei"),
                      QStringLiteral("Segoe UI")});
    font.setPixelSize(12);
    font.setWeight(QFont::Normal);
    return font;
}

QRect tile_label_rect(const QRect& rect) {
    return QRect(rect.left() + 2, rect.bottom() - kTileLabelHeight + 2,
                 rect.width() - 4, kTileLabelHeight - 2);
}

bool widget_is_dark(const QWidget* widget) {
    if (widget == nullptr) return false;
    const QWidget* top = widget->window();
    return top != nullptr && top->property("negoneDark").toBool();
}

class ShortcutContent final : public QWidget {
public:
    ShortcutContent(QJsonObject config, WidgetConfigUpdate update,
                    const WidgetEnvironment& environment, QWidget* parent)
        : QWidget(parent),
          config_(std::move(config)),
          update_(std::move(update)),
          environment_(environment) {
        setObjectName(QStringLiteral("negoneShortcutContent"));
        setCursor(Qt::PointingHandCursor);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        refresh();
    }

protected:
    void showEvent(QShowEvent* event) override {
        QWidget::showEvent(event);
        request_site_icon();
    }

    void paintEvent(QPaintEvent* event) override {
        QWidget::paintEvent(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const QRect icon_area =
            rect().adjusted(0, 0, 0, -kTileLabelHeight);
        if (hovered_) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(environment_.dark ? QColor(255, 255, 255, 18)
                                               : QColor(0, 0, 0, 8));
            painter.drawRoundedRect(icon_area.adjusted(4, 2, -4, -2), 14, 14);
        }

        const QString path = target();
        QIcon icon;
        if (path.isEmpty()) {
            icon = style()->standardIcon(QStyle::SP_FileDialogStart);
        } else if (is_web_shortcut(path) && !site_icon_.isNull()) {
            icon = site_icon_;
        } else {
            icon = shortcut_icon_for(path, this);
        }
        const int icon_size = std::clamp(
            std::min(icon_area.width() - 8, icon_area.height() - 4), 32, 64);
        const QPixmap pixmap = icon.pixmap(QSize(icon_size, icon_size));
        if (!pixmap.isNull()) {
            painter.drawPixmap(
                QRect(icon_area.center().x() - icon_size / 2,
                      icon_area.center().y() - icon_size / 2, icon_size, icon_size),
                pixmap);
        }

        QString label = config_.value(QStringLiteral("label")).toString();
        if (label.isEmpty()) {
            label = path.isEmpty() ? QStringLiteral("选择应用")
                                   : shortcut_label_for(path);
        }
        painter.setFont(tile_label_font(this));
        painter.setPen(environment_.dark ? QColor(194, 198, 207)
                                         : QColor(52, 55, 62));
        const QRect label_rect = tile_label_rect(rect());
        painter.drawText(label_rect, Qt::AlignCenter,
                         fontMetrics().elidedText(label, Qt::ElideRight,
                                                  label_rect.width()));
    }

    void enterEvent(QEnterEvent* event) override {
        hovered_ = true;
        update();
        QWidget::enterEvent(event);
    }

    void leaveEvent(QEvent* event) override {
        hovered_ = false;
        update();
        QWidget::leaveEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton &&
            rect().contains(event->position().toPoint())) {
            activate();
            event->accept();
            return;
        }
        QWidget::mouseReleaseEvent(event);
    }

private:
    QString target() const { return config_.value(QStringLiteral("path")).toString(); }

    void refresh() {
        const QString path = target();
        QString label = config_.value(QStringLiteral("label")).toString();
        if (label.isEmpty()) {
            label = path.isEmpty() ? QStringLiteral("选择应用")
                                   : shortcut_label_for(path);
        }
        setAccessibleName(label);
        setToolTip(path.isEmpty() ? QStringLiteral("点击选择应用或文件") : path);
        site_icon_ = {};
        site_icon_requested_ = false;
        if (site_icons_active() && is_web_shortcut(path)) {
            site_icon_ = favicon_icon_from_png(
                environment_.favicons->cached_png(QUrl(path)));
        }
        update();
        if (isVisible()) {
            QTimer::singleShot(0, this, [this]() { request_site_icon(); });
        }
    }

    bool site_icons_active() const {
        return environment_.site_icons_enabled && environment_.favicons != nullptr;
    }

    void request_site_icon() {
        const QString path = target();
        if (!site_icons_active() || !isVisible() || site_icon_requested_ ||
            !is_web_shortcut(path)) {
            return;
        }
        site_icon_requested_ = true;
        environment_.favicons->request(
            QUrl(path), this, [this, path](const QByteArray& png) {
                const QIcon icon = favicon_icon_from_png(png);
                if (icon.isNull() || target() != path) return;
                site_icon_ = icon;
                update();
            });
    }

    void activate() {
        QString path = target();
        if (path.isEmpty()) {
            path = QFileDialog::getOpenFileName(
                this, QStringLiteral("选择应用、快捷方式或网址文件"), {},
                QStringLiteral("程序与快捷方式 (*.exe *.lnk *.url);;所有文件 (*.*)"));
            if (path.isEmpty()) return;
            config_[QStringLiteral("path")] = path;
            QFileInfo info(path);
            config_[QStringLiteral("label")] = info.completeBaseName();
            if (update_) update_(config_);
            refresh();
        }
        if (path.isEmpty()) return;
        const auto result = ShellExecuteW(
            nullptr, L"open", reinterpret_cast<LPCWSTR>(path.utf16()), nullptr, nullptr,
            SW_SHOWNORMAL);
        if (reinterpret_cast<qintptr>(result) <= 32) {
            show_toast(environment_, QStringLiteral("无法打开：") + path);
        }
    }

    QJsonObject config_;
    WidgetConfigUpdate update_;
    WidgetEnvironment environment_;
    QIcon site_icon_;
    bool site_icon_requested_ = false;
    bool hovered_ = false;
};

class FolderItemList final : public QListWidget {
public:
    explicit FolderItemList(QString folder_id, QWidget* parent = nullptr)
        : QListWidget(parent), folder_id_(std::move(folder_id)) {
        setViewMode(QListView::IconMode);
        setFlow(QListView::LeftToRight);
        setWrapping(true);
        setResizeMode(QListView::Adjust);
        setMovement(QListView::Static);
        setGridSize(QSize(88, 84));
        setIconSize(QSize(40, 40));
        setSpacing(2);
        setUniformItemSizes(true);
        setWordWrap(true);
        setTextElideMode(Qt::ElideRight);
        setEditTriggers(QAbstractItemView::NoEditTriggers);
        setSelectionMode(QAbstractItemView::SingleSelection);
        setDragEnabled(true);
        setDragDropMode(QAbstractItemView::DragOnly);
        setDefaultDropAction(Qt::MoveAction);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    }

    std::function<void()> on_drag_start;
    std::function<void(Qt::DropAction, const QString&)> on_drag_finished;

protected:
    QMimeData* mimeData(
        const QList<QListWidgetItem*>& items) const override {
        if (items.isEmpty()) return nullptr;
        auto* item = items.first();
        QJsonObject payload{
            {QStringLiteral("folderId"), folder_id_},
            {QStringLiteral("path"), item->data(Qt::UserRole).toString()},
            {QStringLiteral("label"), item->data(Qt::UserRole + 1).toString()},
        };
        auto* mime = new QMimeData();
        mime->setData(
            QStringLiteral("application/x-negone-folder-item"),
            QJsonDocument(payload).toJson(QJsonDocument::Compact));
        return mime;
    }

    void startDrag(Qt::DropActions supported_actions) override {
        Q_UNUSED(supported_actions);
        auto* item = currentItem();
        if (item == nullptr) return;
        auto* drag = new QDrag(this);
        QMimeData* mime = mimeData({item});
        if (mime == nullptr) return;
        drag->setMimeData(mime);
        const QPixmap pixmap = item->icon().pixmap(48, 48);
        if (!pixmap.isNull()) {
            drag->setPixmap(pixmap);
            drag->setHotSpot(QPoint(pixmap.width() / 2, pixmap.height() / 2));
        }
        if (on_drag_start) on_drag_start();
        const Qt::DropAction action = drag->exec(Qt::MoveAction);
        if (on_drag_finished) {
            on_drag_finished(action, item->data(Qt::UserRole).toString());
        }
    }

private:
    QString folder_id_;
};

class FolderPopup final : public QFrame {
public:
    FolderPopup(QString folder_id, QJsonObject config, WidgetConfigUpdate update,
                WidgetEnvironment environment, QWidget* panel_root,
                std::function<void(const QJsonObject&)> on_config_changed,
                QWidget* parent = nullptr)
        : QFrame(parent),
          folder_id_(std::move(folder_id)),
          config_(std::move(config)),
          update_(std::move(update)),
          environment_(std::move(environment)),
          panel_root_(panel_root),
          on_config_changed_(std::move(on_config_changed)) {
        setObjectName(QStringLiteral("negoneFolderPopup"));
        setAccessibleName(QStringLiteral("磁贴组内容"));
        setWindowFlags(Qt::Popup | Qt::FramelessWindowHint);
        setAttribute(Qt::WA_TranslucentBackground, true);
        setAttribute(Qt::WA_DeleteOnClose, true);
        setStyleSheet(popup_style(environment_.dark));

        auto* outer = new QVBoxLayout(this);
        outer->setContentsMargins(12, 12, 12, 12);
        outer->setSpacing(0);
        auto* card = new QFrame(this);
        card->setObjectName(QStringLiteral("negoneFolderPopupCard"));
        auto* shadow = new QGraphicsDropShadowEffect(card);
        shadow->setBlurRadius(24);
        shadow->setOffset(0, 6);
        shadow->setColor(QColor(0, 0, 0, environment_.dark ? 140 : 70));
        card->setGraphicsEffect(shadow);
        outer->addWidget(card);

        auto* layout = new QVBoxLayout(card);
        layout->setContentsMargins(12, 10, 12, 12);
        layout->setSpacing(4);
        auto* header = new QHBoxLayout();
        header->setContentsMargins(0, 0, 0, 0);
        header->setSpacing(6);
        title_ = new QLineEdit(card);
        title_->setObjectName(QStringLiteral("negoneFolderPopupTitle"));
        title_->setAccessibleName(QStringLiteral("磁贴组名称"));
        title_->setToolTip(QStringLiteral("点击修改磁贴组名称"));
        title_->setMaxLength(32);
        title_->setAlignment(Qt::AlignCenter);
        title_->setText(folder_effective_label(config_));
        title_->installEventFilter(this);
        connect(title_, &QLineEdit::editingFinished, this,
                [this]() { commit_title(); });
        header->addWidget(title_, 1);
        auto* close_button = new QToolButton(card);
        close_button->setObjectName(QStringLiteral("negoneFolderPopupClose"));
        close_button->setAccessibleName(QStringLiteral("关闭磁贴组"));
        close_button->setToolTip(QStringLiteral("关闭磁贴组"));
        close_button->setText(QStringLiteral("×"));
        close_button->setCursor(Qt::PointingHandCursor);
        close_button->setFixedSize(22, 22);
        connect(close_button, &QToolButton::clicked, this, &QWidget::close);
        header->addWidget(close_button, 0, Qt::AlignVCenter);
        layout->addLayout(header);

        count_ = new QLabel(card);
        count_->setObjectName(QStringLiteral("negoneFolderPopupCount"));
        count_->setAlignment(Qt::AlignCenter);
        layout->addWidget(count_);

        list_ = new FolderItemList(folder_id_, card);
        list_->setObjectName(QStringLiteral("negoneFolderPopupList"));
        list_->setAccessibleName(QStringLiteral("磁贴组项目"));
        connect(list_, &QListWidget::itemClicked, this,
                [this](QListWidgetItem* item) {
                    if (item == nullptr) return;
                    const QString path = item->data(Qt::UserRole).toString();
                    close();
                    open_path(path);
                });
        list_->on_drag_start = [this]() { drag_started(); };
        list_->on_drag_finished = [this](Qt::DropAction action,
                                         const QString& path) {
            drag_finished(action, path);
        };
        layout->addWidget(list_, 1);

        empty_ = new QLabel(
            QStringLiteral("磁贴组为空\n把文件拖到磁贴组即可添加"), card);
        empty_->setObjectName(QStringLiteral("negoneFolderPopupEmpty"));
        empty_->setAlignment(Qt::AlignCenter);
        empty_->setWordWrap(true);
        layout->addWidget(empty_, 1);

        refresh_view();
    }

    void show_near(QWidget* anchor) {
        if (anchor == nullptr) return;
        const QPoint global_topleft = anchor->mapToGlobal(QPoint(0, 0));
        const QRect global(global_topleft, anchor->size());
        QScreen* screen = QGuiApplication::screenAt(global.center());
        if (screen == nullptr) screen = QGuiApplication::primaryScreen();
        const QRect available =
            screen != nullptr ? screen->availableGeometry() : QRect(0, 0, 1920, 1080);
        int x = global.center().x() - width() / 2;
        int y = global.bottom() + 6;
        if (y + height() > available.bottom()) {
            y = global.top() - height() - 6;
        }
        x = std::clamp(x, available.left() + 8,
                       available.right() - width() - 8);
        y = std::clamp(y, available.top() + 8,
                       available.bottom() - height() - 8);
        move(x, y);
        show();
        raise();
        setFocus();
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (watched == title_ && event->type() == QEvent::FocusIn) {
            QTimer::singleShot(0, title_, [this]() {
                if (title_ != nullptr) title_->selectAll();
            });
        }
        if (watched == title_ && event->type() == QEvent::KeyPress) {
            auto* key = static_cast<QKeyEvent*>(event);
            if (key->key() == Qt::Key_Escape) {
                title_->setText(folder_effective_label(config_));
                title_->clearFocus();
                return true;
            }
        }
        return QFrame::eventFilter(watched, event);
    }

private:
    QJsonArray items() const { return folder_valid_items(config_); }

    void refresh_view() {
        const QJsonArray array = items();
        list_->clear();
        for (const auto& value : array) {
            const auto object = value.toObject();
            const QString path = object.value(QStringLiteral("path")).toString();
            QString label = object.value(QStringLiteral("label")).toString();
            if (label.isEmpty()) label = shortcut_label_for(path);
            auto* row = new QListWidgetItem(shortcut_icon_for(path, this), label,
                                            list_);
            row->setData(Qt::UserRole, path);
            row->setData(Qt::UserRole + 1, label);
            row->setToolTip(path);
        }
        const bool empty = array.isEmpty();
        list_->setVisible(!empty);
        empty_->setVisible(empty);
        count_->setText(QStringLiteral("%1 项").arg(array.size()));
        int rows = 1;
        if (!empty) {
            rows = std::min(4, (static_cast<int>(array.size()) + 2) / 3);
        }
        list_->setFixedHeight(rows * 84);
        setFixedSize(340, empty ? 154 : 78 + rows * 84);
    }

    void commit_title() {
        if (title_ == nullptr) return;
        const QString name = folder_normalized_label(title_->text());
        bool changed = false;
        if (name.isEmpty()) {
            if (config_.contains(QStringLiteral("label"))) {
                config_.remove(QStringLiteral("label"));
                changed = true;
            }
        } else if (config_.value(QStringLiteral("label")).toString() != name) {
            config_.insert(QStringLiteral("label"), name);
            changed = true;
        }
        if (changed) {
            if (update_) update_(config_);
            if (on_config_changed_) on_config_changed_(config_);
        }
        title_->setText(folder_effective_label(config_));
    }

    void drag_started() {
        set_negone_delete_zone(panel_root_, true);
        hide();
    }

    void drag_finished(Qt::DropAction action, const QString& path) {
        Q_UNUSED(action);
        const bool on_delete = negone_delete_zone_at(QCursor::pos());
        set_negone_delete_zone(panel_root_, false);
        if (on_delete) {
            QJsonArray array = items();
            QVector<int> indexes;
            for (int i = 0; i < array.size(); ++i) {
                if (array.at(i)
                        .toObject()
                        .value(QStringLiteral("path"))
                        .toString()
                        .compare(path, Qt::CaseInsensitive) == 0) {
                    indexes.push_back(i);
                    break;
                }
            }
            if (!indexes.isEmpty() &&
                folder_remove_indexes(&config_, indexes) > 0) {
                if (update_) update_(config_);
                if (on_config_changed_) on_config_changed_(config_);
                if (environment_.toast) {
                    environment_.toast(QStringLiteral("已从磁贴组移除"));
                }
            }
        }
        close();
    }

    void open_path(const QString& path) {
        const auto result = ShellExecuteW(
            nullptr, L"open", reinterpret_cast<LPCWSTR>(path.utf16()), nullptr,
            nullptr, SW_SHOWNORMAL);
        if (reinterpret_cast<qintptr>(result) <= 32) {
            show_toast(environment_, QStringLiteral("无法打开：") + path);
        }
    }

    static QString popup_style(bool dark) {
        if (dark) {
            return QStringLiteral(
                "QFrame#negoneFolderPopupCard { background:#1B1C21;"
                " border:1px solid rgba(255,255,255,0.10); border-radius:16px; }"
                "QLineEdit#negoneFolderPopupTitle { background:transparent;"
                " border:none; color:#ECEDF0; font-size:16px; font-weight:600;"
                " padding:2px 4px; }"
                "QLineEdit#negoneFolderPopupTitle:focus { background:rgba(255,255,255,0.08);"
                " border:1px solid rgba(52,130,255,0.55); border-radius:6px; }"
                "QToolButton#negoneFolderPopupClose { background:transparent;"
                " border:none; color:#8A8D96; font-size:16px; border-radius:6px; }"
                "QToolButton#negoneFolderPopupClose:hover { background:rgba(255,255,255,0.10);"
                " color:#ECEDF0; }"
                "QLabel#negoneFolderPopupCount { color:#777B85; font-size:9px; }"
                "QListWidget#negoneFolderPopupList { background:transparent;"
                " border:none; outline:0; color:#C2C6CF; }"
                "QListWidget#negoneFolderPopupList::item { border-radius:8px;"
                " padding:4px; }"
                "QListWidget#negoneFolderPopupList::item:hover {"
                " background:rgba(255,255,255,0.07); }"
                "QListWidget#negoneFolderPopupList::item:selected {"
                " background:rgba(52,130,255,0.20); }"
                "QLabel#negoneFolderPopupEmpty { color:#777B85; font-size:10px; }");
        }
        return QStringLiteral(
            "QFrame#negoneFolderPopupCard { background:#FFFFFF;"
            " border:1px solid #E7E9EE; border-radius:16px; }"
            "QLineEdit#negoneFolderPopupTitle { background:transparent;"
            " border:none; color:#17181C; font-size:16px; font-weight:600;"
            " padding:2px 4px; }"
            "QLineEdit#negoneFolderPopupTitle:focus { background:#F1F3F7;"
            " border:1px solid rgba(37,105,217,0.55); border-radius:6px; }"
            "QToolButton#negoneFolderPopupClose { background:transparent;"
            " border:none; color:#8A8D96; font-size:16px; border-radius:6px; }"
            "QToolButton#negoneFolderPopupClose:hover { background:rgba(0,0,0,0.07);"
            " color:#17181C; }"
            "QLabel#negoneFolderPopupCount { color:#8A8D96; font-size:9px; }"
            "QListWidget#negoneFolderPopupList { background:transparent;"
            " border:none; outline:0; color:#3A3D45; }"
            "QListWidget#negoneFolderPopupList::item { border-radius:8px;"
            " padding:4px; }"
            "QListWidget#negoneFolderPopupList::item:hover {"
            " background:rgba(0,0,0,0.05); }"
            "QListWidget#negoneFolderPopupList::item:selected {"
            " background:#EAF3FF; color:#17181C; }"
            "QLabel#negoneFolderPopupEmpty { color:#8A8D96; font-size:10px; }");
    }

    QString folder_id_;
    QJsonObject config_;
    WidgetConfigUpdate update_;
    WidgetEnvironment environment_;
    QWidget* panel_root_ = nullptr;
    std::function<void(const QJsonObject&)> on_config_changed_;
    QLineEdit* title_ = nullptr;
    QLabel* count_ = nullptr;
    QLabel* empty_ = nullptr;
    FolderItemList* list_ = nullptr;
};

class FolderContent final : public QWidget {
public:
    FolderContent(QJsonObject config, WidgetConfigUpdate update,
                  const WidgetEnvironment& environment, QWidget* parent)
        : QWidget(parent),
          config_(std::move(config)),
          update_(std::move(update)),
          environment_(environment) {
        setObjectName(QStringLiteral("negoneFolderContent"));
        setCursor(Qt::PointingHandCursor);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        setAttribute(Qt::WA_Hover, true);
        refresh();
    }

    ~FolderContent() override {
        if (popup_) popup_->close();
    }

protected:
    void paintEvent(QPaintEvent* event) override {
        QWidget::paintEvent(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const QRect icon_area = rect().adjusted(0, 0, 0, -kTileLabelHeight);
        if (icon_area.width() <= 0 || icon_area.height() <= 0) return;
        const int side = std::max(
            20, std::min(icon_area.width() - 8, icon_area.height() - 4));
        const QRectF tile(icon_area.center().x() - side / 2.0,
                          icon_area.center().y() - side / 2.0, side, side);
        if (tile.width() <= 0 || tile.height() <= 0) return;
        const bool dark = environment_.dark || widget_is_dark(this);
        const QColor fill =
            dark ? QColor(255, 255, 255, hovered_ ? 26 : 16)
                 : QColor(0, 0, 0, hovered_ ? 10 : 6);
        const QColor border =
            dark ? QColor(255, 255, 255, 26) : QColor(0, 0, 0, 18);
        painter.setBrush(fill);
        painter.setPen(QPen(border, 1));
        painter.drawRoundedRect(tile, 14, 14);

        const QJsonArray array = items();
        if (array.isEmpty()) {
            const int folder_size = std::clamp(side / 3, 20, 36);
            const QIcon folder = style()->standardIcon(QStyle::SP_DirIcon);
            folder.paint(
                &painter,
                QRect(static_cast<int>(tile.center().x() - folder_size / 2.0),
                      static_cast<int>(tile.center().y() - folder_size / 2.0),
                      folder_size, folder_size));
        } else {
            const QRectF grid = tile.adjusted(7, 7, -7, -7);
            if (grid.width() <= 0 || grid.height() <= 0) return;
            const int gap = side > 80 ? 5 : 3;
            const int cell = std::max(
                6, static_cast<int>(std::min((grid.width() - gap * 2) / 3.0,
                                             (grid.height() - gap * 2) / 3.0)));
            const int total = cell * 3 + gap * 2;
            const int start_x =
                static_cast<int>(grid.center().x() - total / 2.0);
            const int start_y =
                static_cast<int>(grid.center().y() - total / 2.0);
            const int count = std::min(9, static_cast<int>(array.size()));
            for (int i = 0; i < count; ++i) {
                const QString path =
                    array.at(i).toObject().value(QStringLiteral("path")).toString();
                const QIcon icon = icon_for_path(path);
                if (!icon.isNull()) {
                    icon.paint(&painter,
                               QRect(start_x + (i % 3) * (cell + gap),
                                     start_y + (i / 3) * (cell + gap), cell,
                                     cell));
                }
            }
        }

        const QRect label_rect = tile_label_rect(rect());
        const QFont font = tile_label_font(this);
        painter.setFont(font);
        painter.setPen(dark ? QColor(194, 198, 207) : QColor(52, 55, 62));
        const QFontMetrics metrics(font);
        painter.drawText(
            label_rect, Qt::AlignCenter,
            metrics.elidedText(folder_effective_label(config_), Qt::ElideRight,
                               label_rect.width()));
    }

    void enterEvent(QEnterEvent* event) override {
        hovered_ = true;
        update();
        QWidget::enterEvent(event);
    }

    void leaveEvent(QEvent* event) override {
        hovered_ = false;
        update();
        QWidget::leaveEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent* event) override {
        if (event->button() == Qt::LeftButton &&
            rect().contains(event->position().toPoint())) {
            open_popup();
            event->accept();
            return;
        }
        QWidget::mouseReleaseEvent(event);
    }

    void contextMenuEvent(QContextMenuEvent* event) override {
        open_popup();
        event->accept();
    }

private:
    QJsonArray items() const { return folder_valid_items(config_); }

    QIcon icon_for_path(const QString& path) {
        const auto cached = icons_.constFind(path);
        if (cached != icons_.constEnd()) return cached.value();
        const QIcon icon = shortcut_icon_for(path, this);
        icons_.insert(path, icon);
        return icon;
    }

    void refresh() {
        icons_.clear();
        const QJsonArray array = items();
        const QString label = folder_effective_label(config_);
        QStringList labels;
        for (int i = 0; i < array.size() && i < 4; ++i) {
            const auto item = array.at(i).toObject();
            const QString path = item.value(QStringLiteral("path")).toString();
            QString item_label = item.value(QStringLiteral("label")).toString();
            if (item_label.isEmpty()) item_label = shortcut_label_for(path);
            if (!item_label.isEmpty()) labels.push_back(item_label);
        }
        if (array.isEmpty()) {
            setToolTip(QStringLiteral("「%1」· 0 项\n把文件拖到磁贴组即可添加")
                           .arg(label));
        } else {
            const QString detail =
                labels.isEmpty()
                    ? QStringLiteral("点击打开磁贴组（%1 项）").arg(array.size())
                    : QStringLiteral("点击打开磁贴组（%1 项）\n%2")
                          .arg(array.size())
                          .arg(labels.join(QStringLiteral("、")));
            setToolTip(QStringLiteral("「%1」· %2 项\n%3")
                           .arg(label)
                           .arg(array.size())
                           .arg(detail));
        }
        const QString custom =
            config_.value(QStringLiteral("label")).toString().trimmed();
        if (array.isEmpty()) {
            setAccessibleName(custom.isEmpty() ? QStringLiteral("空磁贴组")
                                               : QStringLiteral("%1，0 项").arg(label));
        } else {
            setAccessibleName(
                custom.isEmpty()
                    ? QStringLiteral("磁贴组，%1 项").arg(array.size())
                    : QStringLiteral("磁贴组「%1」，%2 项").arg(label).arg(array.size()));
        }
        update();
    }

    void open_popup() {
        if (popup_) {
            popup_->close();
            return;
        }
        WidgetEnvironment popup_env = environment_;
        popup_env.dark = environment_.dark || widget_is_dark(this);
        auto* popup = new FolderPopup(
            environment_.widget_id, config_, update_, popup_env, window(),
            [this](const QJsonObject& config) {
                config_ = config;
                refresh();
            },
            window());
        popup_ = popup;
        connect(popup, &QObject::destroyed, this,
                [this]() { popup_ = nullptr; });
        popup->show_near(this);
    }

    QJsonObject config_;
    WidgetConfigUpdate update_;
    WidgetEnvironment environment_;
    QHash<QString, QIcon> icons_;
    QPointer<FolderPopup> popup_;
    bool hovered_ = false;
};

}  // namespace

bool is_basic_widget_type(const QString& type) {
    return type == QStringLiteral("clock") || type == QStringLiteral("note") ||
           type == QStringLiteral("todo") || type == QStringLiteral("system") ||
           type == QStringLiteral("shortcut") || type == QStringLiteral("folder");
}

QWidget* create_basic_widget_content(const QString& type, const QJsonObject& config,
                                     const WidgetEnvironment& environment,
                                     WidgetConfigUpdate update, QWidget* parent) {
    if (type == QStringLiteral("clock")) return new ClockContent(parent);
    if (type == QStringLiteral("note")) {
        return new NoteContent(config, std::move(update), parent);
    }
    if (type == QStringLiteral("todo")) {
        return create_todo_content(environment, std::move(config), std::move(update), parent);
    }
    if (type == QStringLiteral("system")) {
        return new SystemContent(environment, parent);
    }
    if (type == QStringLiteral("shortcut")) {
        return new ShortcutContent(config, std::move(update), environment, parent);
    }
    if (type == QStringLiteral("folder")) {
        return new FolderContent(config, std::move(update), environment, parent);
    }
    return nullptr;
}

}  // namespace fennec::negone
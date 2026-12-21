#include "widgets_host.h"

#include <QApplication>
#include <QDateTime>
#include <QDate>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QProgressBar>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>
#include <QVBoxLayout>

#include <algorithm>
#include <climits>
#include <utility>

#include "fennec/addon/addon_api.h"

namespace fennec::negone {
namespace {

QString format_bytes(qint64 bytes) {
    if (bytes < 1024) return QStringLiteral("%1 B").arg(bytes);
    if (bytes < 1024 * 1024) {
        return QStringLiteral("%1 KB").arg(QString::number(bytes / 1024.0, 'f', 1));
    }
    if (bytes < 1024LL * 1024 * 1024) {
        return QStringLiteral("%1 MB")
            .arg(QString::number(bytes / (1024.0 * 1024.0), 'f', 1));
    }
    return QStringLiteral("%1 GB")
        .arg(QString::number(bytes / (1024.0 * 1024.0 * 1024.0), 'f', 2));
}

QLabel* make_label(const QString& text, const QString& object_name, QWidget* parent) {
    auto* label = new QLabel(text, parent);
    label->setObjectName(object_name);
    return label;
}

QPushButton* make_button(const QString& text, const QString& object_name,
                         const QString& accessible, QWidget* parent) {
    auto* button = new QPushButton(text, parent);
    button->setObjectName(object_name);
    button->setAccessibleName(accessible);
    button->setCursor(Qt::PointingHandCursor);
    button->setFlat(true);
    return button;
}

void clear_layout(QLayout* layout) {
    if (layout == nullptr) return;
    while (QLayoutItem* item = layout->takeAt(0)) {
        if (QWidget* widget = item->widget()) widget->deleteLater();
        delete item;
    }
}


class NoTextItemDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override {
        QStyleOptionViewItem adjusted(option);
        initStyleOption(&adjusted, index);
        adjusted.text.clear();
        const QWidget* widget = adjusted.widget;
        QStyle* style = widget != nullptr ? widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem, &adjusted, painter, widget);
    }
};

class ElideLabel final : public QLabel {
public:
    explicit ElideLabel(QWidget* parent = nullptr) : QLabel(parent) {}
    void setFullText(const QString& text) {
        full_text_ = text;
        setToolTip(text);
        setAccessibleName(text);
        update_elide();
    }

protected:
    void resizeEvent(QResizeEvent* event) override {
        QLabel::resizeEvent(event);
        update_elide();
    }

private:
    void update_elide() {
        const int available = std::max(0, width() - 2);
        QLabel::setText(fontMetrics().elidedText(full_text_, Qt::ElideRight, available));
    }

    QString full_text_;
};

class HostWidget : public QWidget {
public:
    explicit HostWidget(WidgetEnvironment environment, QWidget* parent = nullptr)
        : QWidget(parent), environment_(std::move(environment)) {}
    ~HostWidget() override {
        if (environment_.services == nullptr) return;
        for (const auto id : subscriptions_) environment_.services->unsubscribe(id);
    }

    HostWidget(const HostWidget&) = delete;
    HostWidget& operator=(const HostWidget&) = delete;

protected:
    [[nodiscard]] fennec::addon::IHostServices* host() const { return environment_.services; }

    void listen(const QStringList& events, std::function<void()> callback) {
        if (environment_.services == nullptr || !callback) return;
        for (const auto& event : events) {
            const auto id = environment_.services->subscribe(
                event, [callback](const QJsonObject&) { callback(); });
            if (id != 0) subscriptions_.push_back(id);
        }
    }

    [[nodiscard]] QJsonObject query(const QString& key,
                                    const QJsonObject& args = {}) const {
        if (environment_.services == nullptr) {
            return QJsonObject{{QStringLiteral("ok"), false},
                               {QStringLiteral("error"), QStringLiteral("宿主不可用")}};
        }
        return environment_.services->query(key, args);
    }

    bool invoke(const QString& action, const QJsonObject& args = {},
                const QString& success = {}) {
        if (environment_.services == nullptr) {
            toast(QStringLiteral("宿主不可用"));
            return false;
        }
        const auto result = environment_.services->invoke(action, args);
        if (!result.value(QStringLiteral("ok")).toBool()) {
            toast(result.value(QStringLiteral("error")).toString());
            return false;
        }
        if (!success.isEmpty()) toast(success);
        return true;
    }

    void toast(const QString& text) {
        if (!text.isEmpty() && environment_.toast) environment_.toast(text);
    }

    void show_unavailable(QLabel* label, const QJsonObject& result) {
        if (label == nullptr) return;
        const QString error = result.value(QStringLiteral("error")).toString();
        label->setText(error.isEmpty() ? QStringLiteral("数据不可用") : error);
        label->setStyleSheet(QStringLiteral("color:#FF3B30;"));
    }

private:
    WidgetEnvironment environment_;
    QVector<fennec::addon::SubscriptionId> subscriptions_;
};

class DeviceContent final : public HostWidget {
public:
    explicit DeviceContent(WidgetEnvironment environment, QWidget* parent)
        : HostWidget(std::move(environment), parent) {
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(4);
        auto* top = new QHBoxLayout();
        top->setContentsMargins(0, 0, 0, 0);
        top->setSpacing(8);
        dot_ = new QLabel(this);
        dot_->setObjectName(QStringLiteral("negoneStatusDot"));
        dot_->setFixedSize(8, 8);
        top->addWidget(dot_, 0, Qt::AlignTop);
        auto* names = new QVBoxLayout();
        names->setSpacing(0);
        status_ = make_label({}, QStringLiteral("negoneHostPrimary"), this);
        name_ = make_label({}, QStringLiteral("negoneHostSecondary"), this);
        names->addWidget(status_);
        names->addWidget(name_);
        top->addLayout(names, 1);
        layout->addLayout(top);
        detail_ = make_label({}, QStringLiteral("negoneHostDetail"), this);
        detail_->setWordWrap(true);
        layout->addWidget(detail_);
        layout->addStretch(1);
        action_ = make_button({}, QStringLiteral("negoneHostButton"),
                              QStringLiteral("连接或断开手机"), this);
        layout->addWidget(action_, 0, Qt::AlignRight);
        connect(action_, &QPushButton::clicked, this, [this]() {
            if (connected_) {
                invoke(QStringLiteral("connection.stop"), {}, QStringLiteral("已断开"));
            } else {
                invoke(QStringLiteral("connection.start"), {},
                       QStringLiteral("正在连接…"));
            }
            refresh();
        });
        listen({QStringLiteral("device")}, [this]() { refresh(); });
        refresh();
    }

private:
    void refresh() {
        const auto status = query(QStringLiteral("device.status"));
        if (!status.value(QStringLiteral("ok")).toBool()) {
            show_unavailable(status_, status);
            dot_->setStyleSheet(QStringLiteral("background:#8A8D96;border-radius:4px;"));
            return;
        }
        status_->setStyleSheet({});
        connected_ = status.value(QStringLiteral("connected")).toBool();
        const QString device = status.value(QStringLiteral("deviceName")).toString();
        status_->setText(status.value(QStringLiteral("state")).toString());
        name_->setText(device.isEmpty() ? QStringLiteral("尚未选择手机")
                                        : device);
        QString transport = status.value(QStringLiteral("transport")).toString();
        if (transport.isEmpty()) transport = QStringLiteral("未连接");
        const qint64 sent = status.value(QStringLiteral("sentBytes")).toInteger();
        const int reconnects = status.value(QStringLiteral("reconnects")).toInt();
        detail_->setText(QStringLiteral("%1 · 发送 %2 · 重连 %3")
                             .arg(transport, format_bytes(sent))
                             .arg(reconnects));
        dot_->setStyleSheet(connected_
                                ? QStringLiteral("background:#35C759;border-radius:4px;")
                                : QStringLiteral("background:#8A8D96;border-radius:4px;"));
        action_->setText(connected_ ? QStringLiteral("断开连接")
                                    : QStringLiteral("连接手机"));
        action_->setEnabled(connected_ || !device.isEmpty() ||
                            !status.value(QStringLiteral("address")).toString().isEmpty());
    }

    bool connected_ = false;
    QLabel* dot_ = nullptr;
    QLabel* status_ = nullptr;
    QLabel* name_ = nullptr;
    QLabel* detail_ = nullptr;
    QPushButton* action_ = nullptr;
};

QString format_time(qint64 ms) {
    if (ms <= 0) return QStringLiteral("—");
    const QDateTime time = QDateTime::fromMSecsSinceEpoch(ms);
    const QDate today = QDate::currentDate();
    if (time.date() == today) return time.toString(QStringLiteral("HH:mm"));
    if (time.date().year() == today.year()) {
        return time.toString(QStringLiteral("MM-dd HH:mm"));
    }
    return time.toString(QStringLiteral("yyyy-MM-dd"));
}

class ClipboardContent final : public HostWidget {
public:
    ClipboardContent(WidgetEnvironment environment, QJsonObject config,
                     WidgetConfigUpdate update, QWidget* parent)
        : HostWidget(std::move(environment), parent),
          config_(std::move(config)),
          update_(std::move(update)) {
        table_ = config_.value(QStringLiteral("table")).toString(QStringLiteral("pc")) ==
                         QStringLiteral("android")
                     ? 1
                     : 0;
        rows_limit_ = std::clamp(config_.value(QStringLiteral("rows")).toInt(6), 0, 20);
        show_images_ = config_.value(QStringLiteral("showImages")).toBool(true);
        show_time_ = config_.value(QStringLiteral("showTime")).toBool(false);

        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(5);

        auto* header = new QHBoxLayout();
        header->setContentsMargins(0, 0, 0, 0);
        header->setSpacing(6);
        auto* tabs = new QFrame(this);
        tabs->setObjectName(QStringLiteral("negoneHostClipboardTabs"));
        tabs->setFrameShape(QFrame::NoFrame);
        auto* tabs_layout = new QHBoxLayout(tabs);
        tabs_layout->setContentsMargins(2, 2, 2, 2);
        tabs_layout->setSpacing(2);
        pc_tab_ = make_button(QStringLiteral("PC"), QStringLiteral("negoneHostChip"),
                              QStringLiteral("显示 PC 剪贴板表"), tabs);
        android_tab_ = make_button(QStringLiteral("安卓"), QStringLiteral("negoneHostChip"),
                                   QStringLiteral("显示安卓剪贴板表"), tabs);
        pc_tab_->setCheckable(true);
        android_tab_->setCheckable(true);
        pc_tab_->setToolTip(QStringLiteral("PC 剪贴板表"));
        android_tab_->setToolTip(QStringLiteral("安卓剪贴板表"));
        tabs_layout->addWidget(pc_tab_);
        tabs_layout->addWidget(android_tab_);
        header->addWidget(tabs, 0);
        header->addStretch(1);
        manage_ = make_button(QStringLiteral("管理 ›"), QStringLiteral("negoneHostLink"),
                              QStringLiteral("打开主程序剪贴板页"), this);
        manage_->setToolTip(QStringLiteral("打开主程序剪贴板页"));
        header->addWidget(manage_, 0, Qt::AlignVCenter);
        layout->addLayout(header);

        list_ = new QListWidget(this);
        list_->setObjectName(QStringLiteral("negoneHostClipboardList"));
        list_->setItemDelegate(new NoTextItemDelegate(list_));
        list_->setFrameShape(QFrame::NoFrame);
        list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        list_->setContextMenuPolicy(Qt::CustomContextMenu);
        list_->setSelectionMode(QAbstractItemView::SingleSelection);
        list_->setUniformItemSizes(false);
        list_->setSpacing(0);
        list_->setMinimumHeight(46);
        layout->addWidget(list_, 1);

        connect(pc_tab_, &QPushButton::clicked, this, [this]() { select_table(0); });
        connect(android_tab_, &QPushButton::clicked, this, [this]() { select_table(1); });
        connect(manage_, &QPushButton::clicked, this, [this]() {
            invoke(QStringLiteral("app.openPage"),
                   QJsonObject{{QStringLiteral("page"), QStringLiteral("clipboard")}});
        });
        connect(list_, &QListWidget::itemClicked, this,
                [this](QListWidgetItem* item) {
                    if (item == nullptr) return;
                    const QString key = item->data(Qt::UserRole).toString();
                    const int table = key.section(':', 0, 0).toInt();
                    const QString id = key.section(':', 1);
                    QJsonObject args{{QStringLiteral("table"), table},
                                     {QStringLiteral("id"), id}};
                    QWidget* root = window();
                    const qulonglong focus =
                        root != nullptr
                            ? root->property("negonePreviousForeground").toULongLong()
                            : 0;
                    if (focus != 0) {
                        args.insert(QStringLiteral("focus"), QString::number(focus));
                    }
                    invoke(QStringLiteral("clipboard.pasteToPc"), args,
                           QStringLiteral("已粘贴到当前窗口"));
                });
        connect(list_, &QListWidget::customContextMenuRequested, this,
                [this](const QPoint& pos) { show_menu(pos); });
        listen({QStringLiteral("clipboard"), QStringLiteral("device")},
               [this]() { refresh(); });
        refresh();
    }

private:
    QPixmap thumbnail_for(int table, const QJsonObject& entry) {
        const QString id = entry.value(QStringLiteral("id")).toString();
        const QString key = QStringLiteral("%1:%2:%3:%4:%5")
                                .arg(table)
                                .arg(id,
                                     entry.value(QStringLiteral("sha256")).toString())
                                .arg(entry.value(QStringLiteral("createdAtMs")).toInteger())
                                .arg(entry.value(QStringLiteral("sizeBytes")).toInt());
        if (const auto cached = thumb_cache_.constFind(key); cached != thumb_cache_.constEnd()) {
            return cached.value();
        }
        const auto result = query(
            QStringLiteral("clipboard.thumbnail"),
            QJsonObject{{QStringLiteral("table"), table},
                        {QStringLiteral("id"), id},
                        {QStringLiteral("maxEdge"), 96}});
        if (!result.value(QStringLiteral("ok")).toBool()) return {};
        const QByteArray png = QByteArray::fromBase64(
            result.value(QStringLiteral("png")).toString().toLatin1());
        QPixmap source;
        if (png.isEmpty() || !source.loadFromData(png)) return {};
        QPixmap thumb(32, 32);
        thumb.fill(Qt::transparent);
        QPainter painter(&thumb);
        painter.setRenderHint(QPainter::Antialiasing);
        QPainterPath clip;
        clip.addRoundedRect(QRectF(0, 0, 32, 32), 7, 7);
        painter.setClipPath(clip);
        const QPixmap scaled =
            source.scaled(32, 32, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        painter.drawPixmap(QPoint((32 - scaled.width()) / 2, (32 - scaled.height()) / 2),
                           scaled);
        if (thumb_cache_.size() >= 200) thumb_cache_.clear();
        thumb_cache_.insert(key, thumb);
        return thumb;
    }

    void select_table(int table) {
        if (table_ == table) return;
        table_ = table;
        config_.insert(QStringLiteral("table"),
                       table == 1 ? QStringLiteral("android") : QStringLiteral("pc"));
        if (update_) update_(config_);
        last_newest_id_.clear();
        refresh();
    }

    void show_menu(const QPoint& pos) {
        auto* item = list_->itemAt(pos);
        if (item == nullptr) return;
        const QString value = item->data(Qt::UserRole).toString();
        const int table = value.section(':', 0, 0).toInt();
        const QString id = value.section(':', 1);
        const bool pinned = item->data(Qt::UserRole + 1).toBool();
        const bool remote = table != 0;
        const auto status = query(QStringLiteral("clipboard.status"));
        const bool attached = status.value(QStringLiteral("attached")).toBool();
        QMenu menu(this);
        menu.addAction(QStringLiteral("复制到 PC"), this, [this, table, id]() {
            invoke(QStringLiteral("clipboard.copyToPc"),
                   QJsonObject{{QStringLiteral("table"), table}, {QStringLiteral("id"), id}},
                   QStringLiteral("已复制到 PC 剪贴板"));
        });
        auto* send = menu.addAction(QStringLiteral("发送到手机"), this, [this, table, id]() {
            invoke(QStringLiteral("clipboard.applyToAndroid"),
                   QJsonObject{{QStringLiteral("table"), table}, {QStringLiteral("id"), id}},
                   QStringLiteral("已请求发送到手机"));
        });
        send->setEnabled(attached);
        menu.addSeparator();
        auto* pin = menu.addAction(pinned ? QStringLiteral("取消置顶")
                                          : QStringLiteral("置顶"),
                                   this, [this, table, id]() {
            invoke(QStringLiteral("clipboard.pin"),
                   QJsonObject{{QStringLiteral("table"), table}, {QStringLiteral("id"), id}},
                   QStringLiteral("已更新置顶"));
        });
        pin->setEnabled(!remote || attached);
        auto* remove = menu.addAction(QStringLiteral("删除"), this, [this, table, id]() {
            invoke(QStringLiteral("clipboard.delete"),
                   QJsonObject{{QStringLiteral("table"), table}, {QStringLiteral("id"), id}},
                   QStringLiteral("已删除"));
        });
        remove->setEnabled(!remote || attached);
        menu.addSeparator();
        menu.addAction(QStringLiteral("管理剪贴板历史"), this, [this]() {
            invoke(QStringLiteral("app.openPage"),
                   QJsonObject{{QStringLiteral("page"), QStringLiteral("clipboard")}});
        });
        menu.exec(list_->mapToGlobal(pos));
    }

    void refresh() {
        const auto status = query(QStringLiteral("clipboard.status"));
        if (!status.value(QStringLiteral("ok")).toBool()) {
            show_status_error(status);
            return;
        }
        const auto tables = status.value(QStringLiteral("tables")).toArray();
        if (tables.size() < 2) {
            show_status_error(status);
            return;
        }
        const auto pc_table = tables.at(0).toObject();
        const auto android_table = tables.at(1).toObject();
        const auto table_json = table_ == 1 ? android_table : pc_table;
        const bool remote = table_ == 1;
        QSignalBlocker pc_blocker(pc_tab_);
        QSignalBlocker android_blocker(android_tab_);
        pc_tab_->setChecked(!remote);
        android_tab_->setChecked(remote);

        const auto entries = table_json.value(QStringLiteral("entries")).toArray();
        const int pc_count = pc_table.value(QStringLiteral("count")).toInt(
            pc_table.value(QStringLiteral("entries")).toArray().size());
        const int android_count = android_table.value(QStringLiteral("count")).toInt(
            android_table.value(QStringLiteral("entries")).toArray().size());
        const int pc_pinned = pc_table.value(QStringLiteral("pinnedCount")).toInt();
        const int android_pinned =
            android_table.value(QStringLiteral("pinnedCount")).toInt();
        const auto table_tip = [](const QString& name, int count, int pinned) {
            return pinned > 0
                       ? QStringLiteral("%1 · %2 条 · %3 条置顶").arg(name).arg(count).arg(pinned)
                       : QStringLiteral("%1 · %2 条").arg(name).arg(count);
        };
        pc_tab_->setText(QStringLiteral("PC %1").arg(pc_count));
        android_tab_->setText(QStringLiteral("安卓 %1").arg(android_count));
        pc_tab_->setToolTip(table_tip(QStringLiteral("PC 剪贴板表"), pc_count, pc_pinned));
        android_tab_->setToolTip(
            table_tip(QStringLiteral("安卓剪贴板表"), android_count, android_pinned));

        QString newest_id;
        qint64 newest_ms = -1;
        for (const auto& value : entries) {
            if (!value.isObject()) continue;
            const auto entry = value.toObject();
            const qint64 created = entry.value(QStringLiteral("createdAtMs")).toInteger();
            if (created >= newest_ms) {
                newest_ms = created;
                newest_id = entry.value(QStringLiteral("id")).toString();
            }
        }

        const int old_scroll = list_->verticalScrollBar()->value();
        const bool at_top = old_scroll == 0;
        list_->clear();
        int shown = 0;
        for (const auto& value : entries) {
            if (!value.isObject()) continue;
            if (shown >= rows_limit_) break;
            const auto entry = value.toObject();
            const bool image =
                entry.value(QStringLiteral("kind")).toString() == QStringLiteral("image");
            if (image && !show_images_) continue;
            const bool pinned = entry.value(QStringLiteral("pinned")).toBool();
            const bool cached = entry.value(QStringLiteral("hasContent")).toBool();
            const bool is_latest =
                !newest_id.isEmpty() && entry.value(QStringLiteral("id")).toString() == newest_id;
            QString preview = entry.value(QStringLiteral("preview")).toString();
            if (preview.isEmpty()) {
                preview = image ? QStringLiteral("图片") : QStringLiteral("文本");
            }
            QStringList tags;
            if (pinned) tags.push_back(QStringLiteral("置顶"));
            if (is_latest) tags.push_back(QStringLiteral("最新"));
            if (!cached) tags.push_back(QStringLiteral("同步中"));
            const QString tag_text = tags.join(QStringLiteral(" · "));
            QString meta = format_bytes(entry.value(QStringLiteral("sizeBytes")).toInt());
            if (show_time_) {
                meta += QStringLiteral(" · ") +
                        format_time(entry.value(QStringLiteral("createdAtMs")).toInteger());
            }
            const QString accessible =
                tag_text.isEmpty() ? preview + QStringLiteral(" · ") + meta
                                   : preview + QStringLiteral(" · ") + tag_text +
                                         QStringLiteral(" · ") + meta;

            auto* item = new QListWidgetItem(list_);
            item->setData(Qt::UserRole,
                          QStringLiteral("%1:%2")
                              .arg(remote ? 1 : 0)
                              .arg(entry.value(QStringLiteral("id")).toString()));
            item->setData(Qt::UserRole + 1, pinned);
            item->setText(accessible);
            item->setToolTip(preview + QStringLiteral("\n") + accessible);
            item->setSizeHint(QSize(0, 44));

            auto* row = new QFrame(list_);
            row->setObjectName(QStringLiteral("negoneHostClipboardRow"));
            row->setFrameShape(QFrame::NoFrame);
            row->setAttribute(Qt::WA_TransparentForMouseEvents);
            auto* row_layout = new QHBoxLayout(row);
            row_layout->setContentsMargins(0, 3, 6, 3);
            row_layout->setSpacing(7);
            if (pinned) {
                auto* pin_mark = new QFrame(row);
                pin_mark->setObjectName(QStringLiteral("negoneHostClipboardPinMark"));
                pin_mark->setFrameShape(QFrame::NoFrame);
                pin_mark->setFixedWidth(2);
                pin_mark->setMinimumHeight(20);
                row_layout->addWidget(pin_mark, 0, Qt::AlignVCenter);
            } else {
                row_layout->addSpacing(2);
            }
            QPixmap thumb;
            if (image && cached) thumb = thumbnail_for(remote ? 1 : 0, entry);
            if (!thumb.isNull()) {
                auto* thumb_label = new QLabel(row);
                thumb_label->setObjectName(QStringLiteral("negoneHostClipThumb"));
                thumb_label->setAccessibleName(QStringLiteral("图片缩略图"));
                thumb_label->setFixedSize(32, 32);
                thumb_label->setAlignment(Qt::AlignCenter);
                thumb_label->setPixmap(thumb);
                row_layout->addWidget(thumb_label, 0, Qt::AlignVCenter);
            } else {
                auto* badge = make_label(image ? QStringLiteral("图") : QStringLiteral("文"),
                                         image ? QStringLiteral("negoneHostClipBadgeImage")
                                               : QStringLiteral("negoneHostClipBadgeText"),
                                         row);
                badge->setAlignment(Qt::AlignCenter);
                badge->setFixedSize(22, 22);
                row_layout->addWidget(badge, 0, Qt::AlignVCenter);
            }
            auto* text_col = new QWidget(row);
            text_col->setAttribute(Qt::WA_TransparentForMouseEvents);
            auto* text_layout = new QVBoxLayout(text_col);
            text_layout->setContentsMargins(0, 0, 0, 0);
            text_layout->setSpacing(1);
            auto* line = new ElideLabel(text_col);
            line->setObjectName(QStringLiteral("negoneHostClipboardPreview"));
            line->setMinimumHeight(15);
            line->setFullText(preview);
            auto* sub = new QWidget(text_col);
            sub->setAttribute(Qt::WA_TransparentForMouseEvents);
            auto* sub_layout = new QHBoxLayout(sub);
            sub_layout->setContentsMargins(0, 0, 0, 0);
            sub_layout->setSpacing(5);
            auto* tag_label = make_label(tag_text, QStringLiteral("negoneHostClipTag"), sub);
            tag_label->setFixedHeight(14);
            tag_label->setVisible(!tag_text.isEmpty());
            auto* detail = make_label(meta, QStringLiteral("negoneHostDetail"), sub);
            sub_layout->addWidget(tag_label, 0, Qt::AlignVCenter);
            sub_layout->addWidget(detail, 1);
            text_layout->addWidget(line);
            text_layout->addWidget(sub);
            row_layout->addWidget(text_col, 1);
            list_->setItemWidget(item, row);
            ++shown;
        }

        if (shown == 0) {
            auto* empty = new QListWidgetItem(list_);
            empty->setFlags(Qt::NoItemFlags);
            empty->setSizeHint(QSize(0, 52));
            QString hint;
            if (rows_limit_ == 0) {
                hint = QStringLiteral("历史行已隐藏\n在组件配置中调整“历史行数”");
            } else if (entries.isEmpty()) {
                hint = remote ? QStringLiteral("手机同步的记录会显示在这里")
                              : QStringLiteral("复制过的内容会显示在这里");
            } else if (!show_images_) {
                hint = QStringLiteral("暂无文本记录\n在组件配置中开启“显示图片条目”");
            } else {
                hint = QStringLiteral("该表暂无记录");
            }
            empty->setText(hint);
            auto* empty_label = make_label(hint, QStringLiteral("negoneHostClipboardEmpty"), list_);
            empty_label->setAlignment(Qt::AlignCenter);
            empty_label->setWordWrap(true);
            list_->setItemWidget(empty, empty_label);
        }

        list_->setCursor(shown > 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
        if (!newest_id.isEmpty() && newest_id != last_newest_id_ && at_top) {
            list_->scrollToTop();
        } else if (old_scroll > 0) {
            list_->verticalScrollBar()->setValue(old_scroll);
        }
        last_newest_id_ = newest_id;
    }

    void show_status_error(const QJsonObject& status) {
        list_->clear();
        auto* item = new QListWidgetItem(list_);
        item->setFlags(Qt::NoItemFlags);
        item->setSizeHint(QSize(0, 52));
        QString hint = QStringLiteral("数据暂不可用");
        const QString error = status.value(QStringLiteral("error")).toString();
        if (!error.isEmpty()) hint += QStringLiteral("\n") + error;
        item->setText(hint);
        auto* label = make_label(hint, QStringLiteral("negoneHostClipboardEmpty"), list_);
        label->setAlignment(Qt::AlignCenter);
        label->setWordWrap(true);
        list_->setItemWidget(item, label);
        list_->setCursor(Qt::ArrowCursor);
    }

    QJsonObject config_;
    WidgetConfigUpdate update_;
    QPushButton* pc_tab_ = nullptr;
    QPushButton* android_tab_ = nullptr;
    QPushButton* manage_ = nullptr;
    QListWidget* list_ = nullptr;
    QHash<QString, QPixmap> thumb_cache_;
    int table_ = 0;
    int rows_limit_ = 6;
    bool show_images_ = true;
    bool show_time_ = false;
    QString last_newest_id_;
};

class MessagesContent final : public HostWidget {
public:
    explicit MessagesContent(WidgetEnvironment environment, QWidget* parent)
        : HostWidget(std::move(environment), parent) {
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(2);
        unread_ = make_label({}, QStringLiteral("negoneHostSecondary"), this);
        layout->addWidget(unread_);
        rows_ = new QVBoxLayout();
        rows_->setContentsMargins(0, 0, 0, 0);
        rows_->setSpacing(1);
        layout->addLayout(rows_);
        layout->addStretch(1);
        listen({QStringLiteral("messages")}, [this]() { refresh(); });
        refresh();
    }

private:
    void refresh() {
        clear_layout(rows_);
        const auto result = query(QStringLiteral("messages.recent"),
                                  QJsonObject{{QStringLiteral("limit"), 3}});
        if (!result.value(QStringLiteral("ok")).toBool()) {
            unread_->setStyleSheet(QStringLiteral("color:#FF3B30;"));
            unread_->setVisible(true);
            unread_->setText(result.value(QStringLiteral("error")).toString());
            rows_->addWidget(make_label(QStringLiteral("消息不可用"),
                                        QStringLiteral("negoneEmptyHint"), this));
            return;
        }
        unread_->setStyleSheet({});
        const int unread_total = result.value(QStringLiteral("unreadTotal")).toInt();
        unread_->setVisible(unread_total > 0);
        if (unread_total > 0) {
            unread_->setText(QStringLiteral("%1 条未读").arg(unread_total));
        }
        const auto conversations =
            result.value(QStringLiteral("conversations")).toArray();
        if (conversations.isEmpty()) {
            rows_->addWidget(make_label(QStringLiteral("暂无消息"),
                                        QStringLiteral("negoneEmptyHint"), this));
            return;
        }
        for (const auto& value : conversations) {
            const auto conversation = value.toObject();
            QString text = conversation.value(QStringLiteral("peerName")).toString();
            if (text.isEmpty()) text = conversation.value(QStringLiteral("peerKey")).toString();
            const QString preview = conversation.value(QStringLiteral("preview")).toString();
            if (!preview.isEmpty()) text += QStringLiteral("  ") + preview;
            const int unread = conversation.value(QStringLiteral("unread")).toInt();
            if (unread > 0) text += QStringLiteral("  (%1)").arg(unread);
            auto* row = make_button(text, QStringLiteral("negoneMessageRow"),
                                    QStringLiteral("打开会话"), this);
            row->setToolTip(conversation.value(QStringLiteral("time")).toString());
            const QString peer = conversation.value(QStringLiteral("peerKey")).toString();
            connect(row, &QPushButton::clicked, this, [this, peer]() {
                invoke(QStringLiteral("app.openChat"),
                       QJsonObject{{QStringLiteral("peerKey"), peer}});
            });
            rows_->addWidget(row);
        }
    }

    QLabel* unread_ = nullptr;
    QVBoxLayout* rows_ = nullptr;
};

class TransferContent final : public HostWidget {
public:
    explicit TransferContent(WidgetEnvironment environment, QWidget* parent)
        : HostWidget(std::move(environment), parent) {
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(3);
        status_ = make_label({}, QStringLiteral("negoneHostPrimary"), this);
        bar_ = new QProgressBar(this);
        bar_->setObjectName(QStringLiteral("negoneTransferBar"));
        bar_->setTextVisible(false);
        bar_->setFixedHeight(6);
        bar_->setRange(0, 1);
        detail_ = make_label({}, QStringLiteral("negoneHostDetail"), this);
        history_ = make_label({}, QStringLiteral("negoneHostDetail"), this);
        history_->setWordWrap(true);
        layout->addWidget(status_);
        layout->addWidget(bar_);
        layout->addWidget(detail_);
        layout->addWidget(history_, 1);
        auto* actions = new QHBoxLayout();
        actions->setContentsMargins(0, 0, 0, 0);
        actions->setSpacing(4);
        cancel_ = make_button(QStringLiteral("取消"), QStringLiteral("negoneHostButton"),
                              QStringLiteral("取消文件传输"), this);
        auto* folder = make_button(QStringLiteral("接收文件夹"),
                                   QStringLiteral("negoneHostButton"),
                                   QStringLiteral("打开接收文件夹"), this);
        connect(cancel_, &QPushButton::clicked, this, [this]() {
            invoke(QStringLiteral("transfer.cancel"), {}, QStringLiteral("已请求取消"));
        });
        connect(folder, &QPushButton::clicked, this, [this]() {
            invoke(QStringLiteral("file.openReceiveDir"));
        });
        actions->addWidget(cancel_);
        actions->addWidget(folder);
        actions->addStretch(1);
        layout->addLayout(actions);
        listen({QStringLiteral("transfer")}, [this]() { refresh(); });
        refresh();
    }

private:
    void refresh() {
        const auto result = query(QStringLiteral("transfer.status"));
        if (!result.value(QStringLiteral("ok")).toBool()) {
            show_unavailable(status_, result);
            bar_->setRange(0, 1);
            bar_->setValue(0);
            cancel_->setEnabled(false);
            return;
        }
        status_->setStyleSheet({});
        const bool active = result.value(QStringLiteral("active")).toBool();
        if (active) {
            const QString direction = result.value(QStringLiteral("direction")).toString();
            const QString name = result.value(QStringLiteral("name")).toString();
            status_->setText(QStringLiteral("%1 · %2").arg(direction, name));
            const qint64 done = result.value(QStringLiteral("done")).toInteger();
            const qint64 total = std::max<qint64>(1, result.value(QStringLiteral("total")).toInteger());
            bar_->setRange(0, static_cast<int>(std::min<qint64>(total, INT_MAX)));
            bar_->setValue(static_cast<int>(std::min<qint64>(done, total)));
            detail_->setText(QStringLiteral("%1 / %2").arg(format_bytes(done),
                                                            format_bytes(total)));
        } else {
            status_->setText(QStringLiteral("暂无传输"));
            bar_->setRange(0, 1);
            bar_->setValue(0);
            detail_->setText(QStringLiteral("空闲"));
        }
        cancel_->setEnabled(active);

        QStringList lines;
        for (const auto& value : result.value(QStringLiteral("history")).toArray()) {
            const auto entry = value.toObject();
            const QString direction = entry.value(QStringLiteral("direction")).toString();
            const QString name = entry.value(QStringLiteral("name")).toString();
            const QString state = entry.value(QStringLiteral("result")).toString();
            if (name.isEmpty()) continue;
            lines.push_front(QStringLiteral("%1 %2").arg(direction, name));
            if (lines.size() >= 2) break;
        }
        history_->setText(lines.isEmpty() ? QString() : lines.join(QStringLiteral(" · ")));
    }

    QLabel* status_ = nullptr;
    QProgressBar* bar_ = nullptr;
    QLabel* detail_ = nullptr;
    QLabel* history_ = nullptr;
    QPushButton* cancel_ = nullptr;
};

class SharedContent final : public HostWidget {
public:
    explicit SharedContent(WidgetEnvironment environment, QWidget* parent)
        : HostWidget(std::move(environment), parent) {
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(3);
        auto* scroll = new QScrollArea(this);
        scroll->setObjectName(QStringLiteral("negoneHostScroll"));
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        rows_ = new QWidget(scroll);
        rows_->setObjectName(QStringLiteral("negoneHostRows"));
        rows_layout_ = new QVBoxLayout(rows_);
        rows_layout_->setContentsMargins(0, 0, 0, 0);
        rows_layout_->setSpacing(2);
        scroll->setWidget(rows_);
        layout->addWidget(scroll, 1);
        auto* folder = make_button(QStringLiteral("接收文件夹"),
                                   QStringLiteral("negoneHostButton"),
                                   QStringLiteral("打开接收文件夹"), this);
        connect(folder, &QPushButton::clicked, this, [this]() {
            invoke(QStringLiteral("file.openReceiveDir"));
        });
        layout->addWidget(folder, 0, Qt::AlignRight);
        listen({QStringLiteral("shared")}, [this]() { refresh(); });
        refresh();
    }

private:
    void refresh() {
        clear_layout(rows_layout_);
        const auto result = query(QStringLiteral("shared.roots"));
        if (!result.value(QStringLiteral("ok")).toBool()) {
            rows_layout_->addWidget(make_label(
                result.value(QStringLiteral("error")).toString(),
                QStringLiteral("negoneHostError"), rows_));
            return;
        }
        const auto roots = result.value(QStringLiteral("roots")).toArray();
        if (roots.isEmpty()) {
            rows_layout_->addWidget(make_label(QStringLiteral("未配置共享目录"),
                                               QStringLiteral("negoneEmptyHint"), rows_));
        }
        for (const auto& value : roots) {
            const auto root = value.toObject();
            const QString name = root.value(QStringLiteral("name")).toString();
            const bool available = root.value(QStringLiteral("available")).toBool();
            auto* button = make_button(
                available ? name : QStringLiteral("%1（不可用）").arg(name),
                QStringLiteral("negoneMessageRow"),
                QStringLiteral("打开共享目录"), rows_);
            button->setToolTip(root.value(QStringLiteral("path")).toString());
            button->setEnabled(available);
            const QString id = root.value(QStringLiteral("id")).toString();
            connect(button, &QPushButton::clicked, this, [this, id]() {
                invoke(QStringLiteral("shared.openRoot"),
                       QJsonObject{{QStringLiteral("id"), id}});
            });
            rows_layout_->addWidget(button);
        }
        rows_layout_->addStretch(1);
    }

    QWidget* rows_ = nullptr;
    QVBoxLayout* rows_layout_ = nullptr;
};

class CommandsContent final : public HostWidget {
public:
    explicit CommandsContent(WidgetEnvironment environment, QWidget* parent)
        : HostWidget(std::move(environment), parent) {
        grid_ = new QGridLayout(this);
        grid_->setContentsMargins(0, 0, 0, 0);
        grid_->setSpacing(3);
        listen({QStringLiteral("device"), QStringLiteral("clipboard"),
                QStringLiteral("transfer"), QStringLiteral("shared")},
               [this]() { refresh(); });
        refresh();
    }

private:
    void refresh() {
        clear_layout(grid_);
        const auto result = query(QStringLiteral("commands.list"));
        if (!result.value(QStringLiteral("ok")).toBool()) {
            grid_->addWidget(make_label(result.value(QStringLiteral("error")).toString(),
                                        QStringLiteral("negoneHostError"), this),
                             0, 0, 1, 2);
            return;
        }
        int row = 0;
        int column = 0;
        for (const auto& value : result.value(QStringLiteral("commands")).toArray()) {
            const auto command = value.toObject();
            auto* button = make_button(command.value(QStringLiteral("title")).toString(),
                                       QStringLiteral("negoneCommandButton"),
                                       command.value(QStringLiteral("title")).toString(),
                                       this);
            button->setEnabled(command.value(QStringLiteral("enabled")).toBool());
            button->setToolTip(command.value(QStringLiteral("group")).toString());
            const QString id = command.value(QStringLiteral("id")).toString();
            const QJsonObject args = command.value(QStringLiteral("args")).toObject();
            connect(button, &QPushButton::clicked, this, [this, id, args]() {
                invoke(id, args);
            });
            grid_->addWidget(button, row, column);
            ++column;
            if (column >= 2) {
                column = 0;
                ++row;
            }
        }
    }

    QGridLayout* grid_ = nullptr;
};

}  // namespace

bool is_host_widget_type(const QString& type) {
    return type == QStringLiteral("device") || type == QStringLiteral("clipboard") ||
           type == QStringLiteral("messages") || type == QStringLiteral("transfer") ||
           type == QStringLiteral("shared") || type == QStringLiteral("commands");
}

QWidget* create_host_widget_content(const QString& type, const QJsonObject& config,
                                    const WidgetEnvironment& environment,
                                    WidgetConfigUpdate update, QWidget* parent) {
    if (type == QStringLiteral("device")) return new DeviceContent(environment, parent);
    if (type == QStringLiteral("clipboard")) {
        return new ClipboardContent(environment, config, std::move(update), parent);
    }
    if (type == QStringLiteral("messages")) {
        return new MessagesContent(environment, parent);
    }
    if (type == QStringLiteral("transfer")) {
        return new TransferContent(environment, parent);
    }
    if (type == QStringLiteral("shared")) return new SharedContent(environment, parent);
    if (type == QStringLiteral("commands")) {
        return new CommandsContent(environment, parent);
    }
    return nullptr;
}

}  // namespace fennec::negone
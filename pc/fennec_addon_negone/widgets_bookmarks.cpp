#include "widgets_bookmarks.h"

#include <QAction>
#include <QApplication>
#include <QColor>
#include <QFontMetrics>
#include <QFrame>
#include <QHash>
#include <QHBoxLayout>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMenu>
#include <QPainter>
#include <QPaintEvent>
#include <QPixmap>
#include <QPoint>
#include <QResizeEvent>
#include <QScrollBar>
#include <QSet>
#include <QShowEvent>
#include <QSizePolicy>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

#include "fennec/addon/addon_api.h"
#include "bookmark_model.h"
#include "bookmark_sources.h"
#include "browser_catalog.h"

namespace fennec::negone {
namespace {

constexpr int kBookmarkMaxVisibleTreeRows = 2000;
constexpr int kBookmarkMaxVisualDepth = 5;
constexpr int kBookmarkIndentStep = 14;

class NoTextDelegate final : public QStyledItemDelegate {
public:
    explicit NoTextDelegate(QObject* parent = nullptr)
        : QStyledItemDelegate(parent) {}

    void initStyleOption(QStyleOptionViewItem* option,
                         const QModelIndex& index) const override {
        QStyledItemDelegate::initStyleOption(option, index);
        option->text.clear();
    }
};

class ElideLabel final : public QLabel {
public:
    ElideLabel(QString text, QWidget* parent = nullptr) : QLabel(parent) {
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        setMinimumWidth(0);
        setText(text);
    }

    void setText(const QString& text) {
        full_text_ = text;
        setToolTip(full_text_);
        apply_elide();
    }

protected:
    void resizeEvent(QResizeEvent* event) override {
        QLabel::resizeEvent(event);
        apply_elide();
    }

private:
    void apply_elide() {
        const int available = std::max(11, width() - 4);
        const QString elided =
            fontMetrics().elidedText(full_text_, Qt::ElideRight, available);
        if (text() != elided) QLabel::setText(elided);
    }

    QString full_text_;
};

// A small left gutter that draws the vertical/horizontal guides of the
// bookmark tree. A neutral translucent color keeps it readable in both themes.
class TreeGuide final : public QWidget {
public:
    explicit TreeGuide(int levels, QWidget* parent = nullptr)
        : QWidget(parent), levels_(std::max(1, levels)) {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    }

protected:
    void paintEvent(QPaintEvent* event) override {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, false);
        painter.setPen(QPen(QColor(127, 131, 141, 72), 1));
        const int mid = height() / 2;
        for (int level = 0; level < levels_; ++level) {
            const int x = 6 + level * kBookmarkIndentStep;
            painter.drawLine(x, 0, x, height());
        }
        const int x = 6 + (levels_ - 1) * kBookmarkIndentStep;
        painter.drawLine(x, mid, x + 8, mid);
    }

private:
    int levels_;
};

enum class BookmarkView {
    AllBrowsers,
    Profiles,
    Bookmarks,
};

enum class RowRole {
    BrowserGroup,
    Profile,
    Folder,
    TreeFolder,
    Url,
};

QIcon generic_browser_icon() {
    return QApplication::style()->standardIcon(QStyle::SP_DriveNetIcon);
}

QIcon favicon_icon_from_png(const QByteArray& png) {
    if (png.isEmpty()) return {};
    QPixmap pixmap;
    if (!pixmap.loadFromData(png)) return {};
    return QIcon(pixmap);
}

QIcon clear_search_icon() {
    QPixmap pixmap(12, 12);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QPen pen(QColor(138, 141, 150), 1.4);
    pen.setCapStyle(Qt::RoundCap);
    painter.setPen(pen);
    painter.drawLine(QPointF(3.5, 3.5), QPointF(8.5, 8.5));
    painter.drawLine(QPointF(8.5, 3.5), QPointF(3.5, 8.5));
    painter.end();
    return QIcon(pixmap);
}

QIcon list_view_icon() {
    return QIcon(QStringLiteral(":/negone/icons/bookmark-list.svg"));
}

QIcon tree_view_icon() {
    return QIcon(QStringLiteral(":/negone/icons/bookmark-tree.svg"));
}

// Keep the source dropdown chevron in its own slot instead of letting
// QToolButton paint a menu indicator over the browser icon.
QIcon source_icon_with_chevron(const QIcon& browser_icon) {
    QPixmap pixmap(22, 16);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QPixmap browser = browser_icon.pixmap(15, 15);
    if (!browser.isNull()) painter.drawPixmap(0, 0, browser);
    QPen pen(QColor(138, 141, 150), 1.3);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter.setPen(pen);
    painter.drawLine(QPointF(17.5, 6.7), QPointF(19.5, 8.7));
    painter.drawLine(QPointF(19.5, 8.7), QPointF(21.5, 6.7));
    painter.end();
    return QIcon(pixmap);
}

struct BookmarkRowSpec {
    QIcon icon;
    QString site_url;
    QString title;
    QString meta;
    QString badge;
    QString leading;
    QString trailing;
    int height = 28;
    int indent = 0;
    bool reserve_leading = false;
    bool guides = false;
    bool strong = false;
};

QFrame* make_bookmark_row(QWidget* parent, const BookmarkRowSpec& spec) {
    auto* row = new QFrame(parent);
    row->setObjectName(QStringLiteral("negoneBookmarkRow"));
    row->setAttribute(Qt::WA_Hover, true);
    row->setCursor(Qt::PointingHandCursor);
    row->setFixedHeight(spec.height);

    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(6, 1, 6, 1);
    layout->setSpacing(6);

    if (spec.guides && spec.indent > 0) {
        auto* guide = new TreeGuide(spec.indent, row);
        guide->setFixedWidth(spec.indent * kBookmarkIndentStep);
        layout->addWidget(guide, 0);
    }

    if (spec.reserve_leading || !spec.leading.isEmpty()) {
        auto* leading = new QLabel(spec.leading, row);
        leading->setObjectName(QStringLiteral("negoneBookmarkChevron"));
        leading->setFixedWidth(12);
        leading->setAlignment(Qt::AlignCenter);
        leading->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        layout->addWidget(leading, 0, Qt::AlignVCenter);
    }

    auto* icon_label = new QLabel(row);
    icon_label->setObjectName(QStringLiteral("negoneBookmarkIcon"));
    icon_label->setFixedSize(16, 16);
    icon_label->setAlignment(Qt::AlignCenter);
    icon_label->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    if (!spec.site_url.isEmpty()) {
        icon_label->setProperty("negoneSiteUrl", spec.site_url);
    }
    if (!spec.icon.isNull()) {
        icon_label->setPixmap(spec.icon.pixmap(14, 14));
    }
    layout->addWidget(icon_label, 0, Qt::AlignVCenter);

    auto* texts = new QVBoxLayout();
    texts->setContentsMargins(0, 0, 0, 0);
    texts->setSpacing(0);
    texts->addStretch(1);
    auto* title_label = new ElideLabel(spec.title, row);
    title_label->setObjectName(
        spec.strong ? QStringLiteral("negoneBookmarkTitleStrong")
                    : QStringLiteral("negoneBookmarkTitle"));
    title_label->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    texts->addWidget(title_label);
    if (!spec.meta.isEmpty()) {
        auto* meta_label = new ElideLabel(spec.meta, row);
        meta_label->setObjectName(QStringLiteral("negoneBookmarkMeta"));
        meta_label->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        texts->addWidget(meta_label);
    }
    texts->addStretch(1);
    layout->addLayout(texts, 1);

    if (!spec.badge.isEmpty()) {
        auto* badge_label = new QLabel(spec.badge, row);
        badge_label->setObjectName(QStringLiteral("negoneBookmarkBadge"));
        badge_label->setAlignment(Qt::AlignCenter);
        badge_label->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        layout->addWidget(badge_label, 0, Qt::AlignVCenter);
    }
    if (!spec.trailing.isEmpty()) {
        auto* trailing = new QLabel(spec.trailing, row);
        trailing->setObjectName(QStringLiteral("negoneBookmarkChevron"));
        trailing->setFixedWidth(12);
        trailing->setAlignment(Qt::AlignCenter);
        trailing->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        layout->addWidget(trailing, 0, Qt::AlignVCenter);
    }
    return row;
}

int bookmark_configured_height(const QJsonObject& config) {
    const QString size = config.value(QStringLiteral("size")).toString();
    const int separator = size.indexOf(QChar(0x00D7));  // ×
    if (separator <= 0) return 4;
    bool ok = false;
    const int height = size.mid(separator + 1).toInt(&ok);
    return ok && height >= 2 ? height : 4;
}

QString bookmark_host_meta(const QString& url) {
    const QUrl parsed(url);
    if (!parsed.isValid()) return {};
    const QString host = parsed.host();
    if (!host.isEmpty()) return host;
    const QString scheme = parsed.scheme();
    if (scheme == QStringLiteral("file")) return QStringLiteral("本地文件");
    return scheme;
}

class BookmarksContent final : public QWidget {
public:
    BookmarksContent(QJsonObject config, WidgetEnvironment environment,
                     WidgetConfigUpdate update, QWidget* parent)
        : QWidget(parent),
          config_(std::move(config)),
          environment_(std::move(environment)),
          update_(std::move(update)) {
        setObjectName(QStringLiteral("negoneBookmarksContent"));
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

        tree_mode_ = config_.value(QStringLiteral("viewMode")).toString() ==
                     QStringLiteral("树状图");
        configured_height_ = bookmark_configured_height(config_);
        url_meta_visible_ = !tree_mode_ && configured_height_ >= 3;

        auto* root = new QVBoxLayout(this);
        root->setContentsMargins(0, 0, 0, 0);
        root->setSpacing(4);

        auto* header = new QHBoxLayout();
        header->setContentsMargins(0, 0, 0, 0);
        header->setSpacing(3);

        back_ = new QToolButton(this);
        back_->setObjectName(QStringLiteral("negoneBookmarkNav"));
        back_->setAccessibleName(QStringLiteral("返回"));
        back_->setText(QStringLiteral("‹"));
        back_->setCursor(Qt::PointingHandCursor);
        back_->setFixedSize(22, 22);
        connect(back_, &QToolButton::clicked, this, [this]() { go_back(); });
        header->addWidget(back_, 0);

        crumb_ = new ElideLabel(QStringLiteral("全部"), this);
        crumb_->setObjectName(QStringLiteral("negoneBookmarkCrumb"));
        header->addWidget(crumb_, 1);

        source_ = new QToolButton(this);
        source_->setObjectName(QStringLiteral("negoneBookmarkSource"));
        source_->setAccessibleName(QStringLiteral("书签来源"));
        source_->setCursor(Qt::PointingHandCursor);
        source_->setToolButtonStyle(Qt::ToolButtonIconOnly);
        source_->setArrowType(Qt::NoArrow);
        source_->setIconSize(QSize(22, 16));
        source_->setFixedSize(26, 22);
        source_menu_ = new QMenu(source_);
        connect(source_menu_, &QMenu::aboutToShow, this,
                [this]() { rebuild_source_menu(); });
        connect(source_, &QToolButton::clicked, this,
                [this]() { show_source_menu(); });
        header->addWidget(source_, 0);

        mode_toggle_ = new QToolButton(this);
        mode_toggle_->setObjectName(QStringLiteral("negoneBookmarkViewToggle"));
        mode_toggle_->setCursor(Qt::PointingHandCursor);
        mode_toggle_->setToolButtonStyle(Qt::ToolButtonIconOnly);
        mode_toggle_->setArrowType(Qt::NoArrow);
        mode_toggle_->setIconSize(QSize(15, 15));
        mode_toggle_->setFixedSize(24, 22);
        connect(mode_toggle_, &QToolButton::clicked, this, [this]() {
            set_tree_mode(!tree_mode_, true);
        });
        header->addWidget(mode_toggle_, 0);

        refresh_ = new QToolButton(this);
        refresh_->setObjectName(QStringLiteral("negoneBookmarkNav"));
        refresh_->setAccessibleName(QStringLiteral("刷新书签"));
        refresh_->setText(QStringLiteral("↻"));
        refresh_->setCursor(Qt::PointingHandCursor);
        refresh_->setFixedSize(22, 22);
        connect(refresh_, &QToolButton::clicked, this, [this]() { refresh_all(); });
        header->addWidget(refresh_, 0);

        root->addLayout(header);

        filter_ = new QLineEdit(this);
        filter_->setObjectName(QStringLiteral("negoneBookmarkSearch"));
        filter_->setAccessibleName(QStringLiteral("筛选书签"));
        filter_->setClearButtonEnabled(false);
        filter_->setMaxLength(128);
        filter_->setFixedHeight(24);
        filter_->setPlaceholderText(QStringLiteral("筛选书签…"));
        clear_action_ = filter_->addAction(clear_search_icon(),
                                           QLineEdit::TrailingPosition);
        clear_action_->setText(QStringLiteral("清空搜索"));
        clear_action_->setToolTip(QStringLiteral("清空搜索"));
        clear_action_->setVisible(false);
        connect(clear_action_, &QAction::triggered, this,
                [this]() { filter_->clear(); });
        connect(filter_, &QLineEdit::textChanged, this, [this]() {
            update_clear_action();
            filter_timer_->start();
        });
        root->addWidget(filter_);

        list_ = new QListWidget(this);
        list_->setObjectName(QStringLiteral("negoneBookmarkList"));
        list_->setAccessibleName(QStringLiteral("书签列表"));
        list_->setItemDelegate(new NoTextDelegate(list_));
        list_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        list_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        list_->setSelectionMode(QAbstractItemView::SingleSelection);
        list_->setUniformItemSizes(false);
        list_->setSpacing(0);
        list_->setMinimumHeight(46);
        list_->verticalScrollBar()->setStyleSheet(QStringLiteral(
            "QScrollBar:vertical { background:transparent; width:6px; margin:0; }"
            "QScrollBar::handle:vertical { background:rgba(127,131,141,0.35);"
            " border-radius:3px; min-height:20px; }"
            "QScrollBar::handle:vertical:hover { background:rgba(127,131,141,0.55); }"
            "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {"
            " height:0; background:none; border:none; }"
            "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {"
            " background:none; }"));
        connect(list_, &QListWidget::itemClicked, this,
                &BookmarksContent::on_item_clicked);
        connect(list_->verticalScrollBar(), &QScrollBar::valueChanged, this,
                [this](int) {
                    QTimer::singleShot(0, this,
                                       [this]() { request_visible_site_icons(); });
                });
        connect(list_->verticalScrollBar(), &QScrollBar::rangeChanged, this,
                [this](int, int) {
                    QTimer::singleShot(0, this,
                                       [this]() { request_visible_site_icons(); });
                });
        root->addWidget(list_, 1);

        filter_timer_ = new QTimer(this);
        filter_timer_->setSingleShot(true);
        filter_timer_->setInterval(140);
        connect(filter_timer_, &QTimer::timeout, this, [this]() {
            rebuild_list();
            update_header();
        });

        browser_catalog_ = detect_browsers();
        source_id_ = config_.value(QStringLiteral("sourceId")).toString();
        view_ = BookmarkView::AllBrowsers;
        reload_sources(source_id_);
    }

protected:
    void showEvent(QShowEvent* event) override {
        QWidget::showEvent(event);
        QTimer::singleShot(0, this, [this]() { request_visible_site_icons(); });
    }

    void resizeEvent(QResizeEvent* event) override {
        QWidget::resizeEvent(event);
        QTimer::singleShot(0, this, [this]() { request_visible_site_icons(); });
    }

private:
    QWidget* parent_widget() const { return const_cast<BookmarksContent*>(this); }

    QStyle* style_() const { return QApplication::style(); }

    QIcon icon_for_url(const QString& url) {
        if (!site_icons_active()) {
            return style_()->standardIcon(QStyle::SP_DriveNetIcon);
        }
        const auto cached = site_icon_cache_.constFind(url);
        if (cached != site_icon_cache_.constEnd()) return cached.value();
        const QIcon icon = favicon_icon_from_png(
            environment_.favicons->cached_png(QUrl(url)));
        if (!icon.isNull()) {
            site_icon_cache_.insert(url, icon);
            return icon;
        }
        return style_()->standardIcon(QStyle::SP_DriveNetIcon);
    }
    QIcon icon_for_folder(bool open = false) const {
        return style_()->standardIcon(open ? QStyle::SP_DirOpenIcon
                                           : QStyle::SP_DirIcon);
    }
    QIcon icon_for_browser(const QString& exe) const {
        const QIcon icon = browser_icon(exe);
        return icon.isNull() ? generic_browser_icon() : icon;
    }

    bool site_icons_active() const {
        return environment_.site_icons_enabled && environment_.favicons != nullptr;
    }

    void request_site_icon(const QString& url) {
        if (!site_icons_active() || url.isEmpty() ||
            requested_site_icons_.contains(url)) {
            return;
        }
        const QUrl page(url);
        const QString scheme = page.scheme().toLower();
        if (scheme != QStringLiteral("http") && scheme != QStringLiteral("https")) {
            return;
        }
        requested_site_icons_.insert(url);
        environment_.favicons->request(
            page, this, [this, url](const QByteArray& png) {
                update_site_icon(url, png);
            });
    }

    void update_site_icon(const QString& url, const QByteArray& png) {
        const QIcon icon = favicon_icon_from_png(png);
        if (icon.isNull()) return;
        site_icon_cache_.insert(url, icon);
        if (list_ == nullptr) return;
        const QPixmap pixmap = icon.pixmap(14, 14);
        const auto labels = list_->findChildren<QLabel*>(
            QStringLiteral("negoneBookmarkIcon"));
        for (QLabel* label : labels) {
            if (label == nullptr ||
                label->property("negoneSiteUrl").toString() != url) {
                continue;
            }
            label->setPixmap(pixmap);
        }
    }

    void request_visible_site_icons() {
        if (!site_icons_active() || list_ == nullptr || !isVisible()) return;
        const QRect viewport = list_->viewport()->rect();
        for (int index = 0; index < list_->count(); ++index) {
            QListWidgetItem* item = list_->item(index);
            if (item == nullptr ||
                item->data(Qt::UserRole).toInt() !=
                    static_cast<int>(RowRole::Url)) {
                continue;
            }
            const QRect rect = list_->visualItemRect(item);
            if (!viewport.intersects(rect.adjusted(0, -32, 0, 32))) continue;
            request_site_icon(item->data(Qt::UserRole + 1).toString());
        }
    }

    bool tree_mode() const { return tree_mode_; }

    int list_url_height() const { return url_meta_visible_ ? 32 : 24; }
    int list_folder_height() const { return url_meta_visible_ ? 30 : 28; }

    void reset_tree_expansion() {
        expanded_paths_.clear();
        if (!source_loaded_) return;
        for (int index = 0;
             index < static_cast<int>(current_tree_.root.children.size());
             ++index) {
            const BookmarkNode& child = current_tree_.root.children.at(index);
            if (child.kind == BookmarkNodeKind::Folder &&
                !child.children.isEmpty()) {
                expanded_paths_.insert(QString::number(index));
            }
        }
    }

    const BookmarkNode* node_for_tree_path(const QString& path) const {
        if (path.isEmpty()) return &current_tree_.root;
        const BookmarkNode* node = &current_tree_.root;
        const QStringList parts =
            path.split(QChar('/'), Qt::SkipEmptyParts);
        for (const QString& part : parts) {
            bool ok = false;
            const int index = part.toInt(&ok);
            if (!ok || index < 0 ||
                index >= static_cast<int>(node->children.size())) {
                return nullptr;
            }
            node = &node->children.at(index);
        }
        return node;
    }

    void update_source_config(const QString& id) {
        if (id.isEmpty()) {
            if (config_.contains(QStringLiteral("sourceId"))) {
                config_.remove(QStringLiteral("sourceId"));
                if (update_) update_(config_);
            }
        } else if (config_.value(QStringLiteral("sourceId")).toString() != id) {
            config_.insert(QStringLiteral("sourceId"), id);
            if (update_) update_(config_);
        }
    }

    const BookmarkBrowserGroup* find_group(const QString& id) const {
        for (const auto& group : groups_) {
            if (group.id == id) return &group;
        }
        return nullptr;
    }

    const BookmarkProfileSource* find_source(const QString& id) const {
        for (const auto& group : groups_) {
            for (const auto& source : group.profiles) {
                if (source.id == id) return &source;
            }
        }
        return nullptr;
    }

    const BookmarkBrowserGroup* current_group() const {
        if (current_source_.browser_id.isEmpty()) return nullptr;
        return find_group(current_source_.browser_id);
    }

    QString search_text() const { return filter_->text().trimmed(); }

    void update_clear_action() {
        if (clear_action_ != nullptr) {
            clear_action_->setVisible(!filter_->text().isEmpty());
        }
    }

    void clear_filter() {
        filter_timer_->stop();
        if (!filter_->text().isEmpty()) {
            const QSignalBlocker blocker(filter_);
            filter_->clear();
        }
        update_clear_action();
    }

    void update_header() {
        const bool search =
            view_ == BookmarkView::Bookmarks && !search_text().isEmpty();
        filter_->setEnabled(view_ == BookmarkView::Bookmarks);
        filter_->setPlaceholderText(view_ == BookmarkView::Bookmarks
                                       ? QStringLiteral("搜索书签…")
                                       : QStringLiteral("先选择书签来源"));
        back_->setEnabled(view_ != BookmarkView::AllBrowsers ||
                          !search_text().isEmpty() ||
                          !current_source_.id.isEmpty());
        if (view_ == BookmarkView::AllBrowsers) {
            crumb_->setText(QStringLiteral("全部"));
            source_->setIcon(source_icon_with_chevron(generic_browser_icon()));
            source_->setToolTip(QStringLiteral("选择书签来源（全部浏览器）"));
        } else if (view_ == BookmarkView::Profiles) {
            const BookmarkBrowserGroup* group = find_group(profile_group_id_);
            crumb_->setText(bookmark_join_path(
                QStringLiteral("全部"), group != nullptr ? group->name : QString()));
            const QString exe = group != nullptr ? group->exe : QString();
            source_->setIcon(source_icon_with_chevron(icon_for_browser(exe)));
            source_->setToolTip(
                group != nullptr
                    ? QStringLiteral("选择书签来源（%1）").arg(group->name)
                    : QStringLiteral("选择书签来源"));
        } else {
            QString path = current_source_.browser_name;
            if (!tree_mode_) {
                const BookmarkNode* node = &current_tree_.root;
                for (int index : folder_stack_) {
                    if (node == nullptr || index < 0 ||
                        index >= static_cast<int>(node->children.size())) {
                        break;
                    }
                    const BookmarkNode& child = node->children.at(index);
                    if (child.kind == BookmarkNodeKind::Folder) {
                        path = bookmark_join_path(path, child.title);
                    }
                    node = &child;
                }
            }
            crumb_->setText(search ? QStringLiteral("搜索 · %1").arg(path) : path);
            source_->setIcon(
                source_icon_with_chevron(icon_for_browser(current_source_.browser_exe)));
            source_->setToolTip(
                QStringLiteral("选择书签来源（%1 · %2）")
                    .arg(current_source_.browser_name,
                         current_source_.profile_name));
        }

        const bool show_mode =
            view_ == BookmarkView::Bookmarks && !search && mode_toggle_ != nullptr;
        mode_toggle_->setVisible(show_mode);
        if (show_mode) {
            mode_toggle_->setIcon(tree_mode_ ? list_view_icon()
                                             : tree_view_icon());
            mode_toggle_->setAccessibleName(
                tree_mode_ ? QStringLiteral("切换为列表")
                            : QStringLiteral("切换为树状图"));
            mode_toggle_->setToolTip(
                tree_mode_ ? QStringLiteral("切换为列表模式")
                            : QStringLiteral("切换为树状图模式"));
        }
        back_->setVisible(back_->isEnabled());
    }

    void refresh_all() {
        const QString wanted =
            current_source_.id.isEmpty() ? source_id_ : current_source_.id;
        reload_sources(wanted);
    }

    void reload_sources(const QString& wanted_source) {
        browser_catalog_ = detect_browsers();
        const BookmarkSourceCatalog catalog =
            discover_bookmark_sources(browser_catalog_);
        groups_ = catalog.groups;
        groups_error_ = catalog.error;
        current_source_ = BookmarkProfileSource{};
        current_tree_ = BookmarkTree{};
        source_loaded_ = false;
        source_error_.clear();
        folder_stack_.clear();
        expanded_paths_.clear();
        clear_filter();

        if (!wanted_source.isEmpty()) {
            const BookmarkProfileSource* source = find_source(wanted_source);
            if (source != nullptr) {
                select_source(*source, false);
                return;
            }
            update_source_config({});
        }
        source_id_.clear();
        profile_group_id_.clear();
        view_ = BookmarkView::AllBrowsers;
        rebuild_list();
        update_header();
    }

    void rebuild_list() {
        if (list_ == nullptr) return;
        requested_site_icons_.clear();
        list_->clear();
        if (view_ == BookmarkView::AllBrowsers) {
            rebuild_all_browsers();
        } else if (view_ == BookmarkView::Profiles) {
            rebuild_profiles();
        } else {
            rebuild_bookmarks();
        }
        QTimer::singleShot(0, this, [this]() { request_visible_site_icons(); });
    }

    void rebuild_all_browsers() {
        if (groups_.isEmpty()) {
            add_empty(groups_error_.isEmpty()
                          ? QStringLiteral("未找到可读取的浏览器书签")
                          : groups_error_,
                      QStringLiteral("安装浏览器并保存书签后点击刷新"));
            return;
        }
        for (const auto& group : groups_) {
            const QString meta =
                QStringLiteral("%1 个配置文件")
                    .arg(static_cast<int>(group.profiles.size()));
            auto* item = new QListWidgetItem(list_);
            item->setText(QStringLiteral("浏览器：%1，%2").arg(group.name, meta));
            item->setData(Qt::UserRole, static_cast<int>(RowRole::BrowserGroup));
            item->setData(Qt::UserRole + 1, group.id);
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
            BookmarkRowSpec spec;
            spec.icon = icon_for_browser(group.exe);
            spec.title = group.name;
            spec.meta = meta;
            spec.trailing = QStringLiteral("›");
            spec.height = 30;
            spec.strong = true;
            auto* row = make_bookmark_row(list_, spec);
            row->setAccessibleName(item->text());
            item->setSizeHint(QSize(0, spec.height));
            list_->setItemWidget(item, row);
        }
    }

    void rebuild_profiles() {
        const BookmarkBrowserGroup* group = find_group(profile_group_id_);
        if (group == nullptr) {
            add_empty(QStringLiteral("未找到该浏览器的配置文件"),
                      QStringLiteral("点击来源重新选择"));
            return;
        }
        for (const auto& source : group->profiles) {
            QString badge;
            if (source.active) {
                badge = QStringLiteral("当前");
            } else if (!source.registered) {
                badge = QStringLiteral("未登记");
            }
            auto* item = new QListWidgetItem(list_);
            item->setText(
                QStringLiteral("配置文件：%1").arg(source.profile_name));
            item->setData(Qt::UserRole, static_cast<int>(RowRole::Profile));
            item->setData(Qt::UserRole + 1, source.id);
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
            BookmarkRowSpec spec;
            spec.icon = icon_for_browser(source.icon_exe);
            spec.title = source.profile_name;
            spec.badge = badge;
            spec.trailing = QStringLiteral("›");
            spec.height = 30;
            auto* row = make_bookmark_row(list_, spec);
            row->setAccessibleName(item->text());
            item->setSizeHint(QSize(0, spec.height));
            list_->setItemWidget(item, row);
        }
    }

    void rebuild_bookmarks() {
        if (current_source_.id.isEmpty()) {
            add_empty(QStringLiteral("先选择书签来源"),
                      QStringLiteral("点击来源选择浏览器或配置文件"));
            return;
        }
        if (!source_loaded_) {
            if (!source_error_.isEmpty()) {
                add_empty(QStringLiteral("读取失败：%1").arg(source_error_),
                          QStringLiteral("点击刷新重试，或切换其他来源"));
            } else {
                add_empty(QStringLiteral("正在读取书签…"),
                          QStringLiteral("%1 · %2")
                              .arg(current_source_.browser_name,
                                   current_source_.profile_name));
            }
            return;
        }
        const QString text = search_text();
        if (!text.isEmpty()) {
            rebuild_search(text);
            return;
        }
        if (tree_mode_) {
            rebuild_tree();
            return;
        }
        rebuild_folder_list();
    }

    void rebuild_search(const QString& text) {
        const auto hits =
            search_bookmark_tree(current_tree_.root, text, kBookmarkSearchLimit);
        if (hits.isEmpty()) {
            add_empty(QStringLiteral("没有匹配的书签"),
                      QStringLiteral("试试其他关键词"));
            return;
        }
        for (const auto& hit : hits) {
            QString meta = current_source_.browser_name;
            if (!hit.folder_path.isEmpty()) {
                meta += QStringLiteral(" · ") + hit.folder_path;
            }
            auto* item = new QListWidgetItem(list_);
            item->setText(QStringLiteral("书签：%1").arg(hit.title));
            item->setData(Qt::UserRole, static_cast<int>(RowRole::Url));
            item->setData(Qt::UserRole + 1, hit.url);
            item->setToolTip(hit.url);
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
            BookmarkRowSpec spec;
            spec.icon = icon_for_url(hit.url);
            spec.site_url = hit.url;
            spec.title = hit.title;
            spec.meta = meta;
            spec.height = 34;
            auto* row = make_bookmark_row(list_, spec);
            row->setAccessibleName(item->text());
            item->setSizeHint(QSize(0, spec.height));
            list_->setItemWidget(item, row);
        }
        if (static_cast<int>(hits.size()) >= kBookmarkSearchLimit) {
            add_empty(QStringLiteral("仅显示前 %1 条结果")
                          .arg(kBookmarkSearchLimit),
                      QStringLiteral("输入更具体的关键词以缩小范围"));
        }
    }

    void rebuild_folder_list() {
        const BookmarkNode* folder = current_folder();
        if (folder == nullptr || folder->children.isEmpty()) {
            add_empty(QStringLiteral("此文件夹为空"),
                      QStringLiteral("返回上一级或切换文件夹"));
            return;
        }
        for (int index = 0; index < static_cast<int>(folder->children.size());
             ++index) {
            const BookmarkNode& child = folder->children.at(index);
            if (child.kind == BookmarkNodeKind::Folder) {
                const int count = bookmark_direct_child_count(child);
                auto* item = new QListWidgetItem(list_);
                item->setText(QStringLiteral("文件夹：%1").arg(child.title));
                item->setData(Qt::UserRole, static_cast<int>(RowRole::Folder));
                item->setData(Qt::UserRole + 1, index);
                item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
                BookmarkRowSpec spec;
                spec.icon = icon_for_folder(false);
                spec.title = child.title;
                spec.meta = QStringLiteral("%1 项").arg(count);
                spec.trailing = QStringLiteral("›");
                spec.height = list_folder_height();
                spec.strong = folder_stack_.isEmpty();
                auto* row = make_bookmark_row(list_, spec);
                row->setAccessibleName(item->text());
                item->setSizeHint(QSize(0, spec.height));
                list_->setItemWidget(item, row);
                continue;
            }
            auto* item = new QListWidgetItem(list_);
            item->setText(QStringLiteral("书签：%1").arg(child.title));
            item->setData(Qt::UserRole, static_cast<int>(RowRole::Url));
            item->setData(Qt::UserRole + 1, child.url);
            item->setToolTip(child.url);
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
            BookmarkRowSpec spec;
            spec.icon = icon_for_url(child.url);
            spec.site_url = child.url;
            spec.title = child.title;
            if (url_meta_visible_) spec.meta = bookmark_host_meta(child.url);
            spec.height = list_url_height();
            auto* row = make_bookmark_row(list_, spec);
            row->setAccessibleName(item->text());
            item->setSizeHint(QSize(0, spec.height));
            list_->setItemWidget(item, row);
        }
    }

    void rebuild_tree() {
        int rows = 0;
        bool capped = false;
        const auto& children = current_tree_.root.children;
        for (int index = 0; index < static_cast<int>(children.size()); ++index) {
            add_tree_node(children.at(index), 0, QString::number(index),
                          &rows, &capped);
            if (capped) break;
        }
        if (rows == 0) {
            add_empty(QStringLiteral("暂无书签"),
                      QStringLiteral("该书签来源中没有可显示的内容"));
            return;
        }
        if (capped) {
            add_empty(QStringLiteral("树状图节点过多"),
                      QStringLiteral("仅显示前 %1 个节点，请折叠文件夹或使用搜索")
                          .arg(kBookmarkMaxVisibleTreeRows));
        }
    }

    void add_tree_node(const BookmarkNode& node, int depth, const QString& path,
                       int* rows, bool* capped) {
        if (*rows >= kBookmarkMaxVisibleTreeRows) {
            *capped = true;
            return;
        }
        const int visual_depth = std::min(depth, kBookmarkMaxVisualDepth);
        if (node.kind == BookmarkNodeKind::Folder) {
            const bool has_children = !node.children.isEmpty();
            const bool expanded = has_children && expanded_paths_.contains(path);
            auto* item = new QListWidgetItem(list_);
            item->setText(QStringLiteral("文件夹：%1").arg(node.title));
            item->setData(Qt::UserRole, static_cast<int>(RowRole::TreeFolder));
            item->setData(Qt::UserRole + 1, path);
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
            BookmarkRowSpec spec;
            spec.icon = icon_for_folder(expanded);
            spec.title = node.title;
            spec.meta = QStringLiteral("%1 项")
                            .arg(bookmark_direct_child_count(node));
            spec.leading = has_children
                               ? (expanded ? QStringLiteral("▾")
                                           : QStringLiteral("▸"))
                               : QString();
            spec.reserve_leading = true;
            spec.guides = true;
            spec.indent = visual_depth;
            spec.height = 28;
            spec.strong = depth == 0;
            auto* row = make_bookmark_row(list_, spec);
            row->setAccessibleName(item->text());
            item->setSizeHint(QSize(0, spec.height));
            list_->setItemWidget(item, row);
            ++*rows;
            if (!expanded) return;
            const auto& nested = node.children;
            for (int index = 0; index < static_cast<int>(nested.size()); ++index) {
                if (*rows >= kBookmarkMaxVisibleTreeRows) {
                    *capped = true;
                    return;
                }
                add_tree_node(nested.at(index), depth + 1,
                              path + QLatin1Char('/') + QString::number(index),
                              rows, capped);
                if (*capped) return;
            }
            return;
        }

        auto* item = new QListWidgetItem(list_);
        item->setText(QStringLiteral("书签：%1").arg(node.title));
        item->setData(Qt::UserRole, static_cast<int>(RowRole::Url));
        item->setData(Qt::UserRole + 1, node.url);
        item->setToolTip(node.url);
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        BookmarkRowSpec spec;
        spec.icon = icon_for_url(node.url);
        spec.site_url = node.url;
        spec.title = node.title;
        spec.reserve_leading = true;
        spec.guides = true;
        spec.indent = visual_depth;
        spec.height = 26;
        auto* row = make_bookmark_row(list_, spec);
        row->setAccessibleName(item->text());
        item->setSizeHint(QSize(0, spec.height));
        list_->setItemWidget(item, row);
        ++*rows;
    }

    void add_empty(const QString& title, const QString& hint = {}) {
        auto* item = new QListWidgetItem(list_);
        item->setText(title);
        item->setFlags(Qt::NoItemFlags);
        auto* host = new QWidget(list_);
        host->setObjectName(QStringLiteral("negoneBookmarkEmptyHost"));
        host->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        auto* layout = new QVBoxLayout(host);
        layout->setContentsMargins(8, 3, 8, 3);
        layout->setSpacing(1);
        layout->addStretch(1);
        auto* title_label = new QLabel(title, host);
        title_label->setObjectName(QStringLiteral("negoneBookmarkEmpty"));
        title_label->setAlignment(Qt::AlignHCenter | Qt::AlignVCenter);
        title_label->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        layout->addWidget(title_label);
        if (!hint.isEmpty()) {
            auto* hint_label = new QLabel(hint, host);
            hint_label->setObjectName(QStringLiteral("negoneBookmarkEmptyHint"));
            hint_label->setAlignment(Qt::AlignHCenter | Qt::AlignVCenter);
            hint_label->setWordWrap(true);
            hint_label->setAttribute(Qt::WA_TransparentForMouseEvents, true);
            layout->addWidget(hint_label);
        }
        layout->addStretch(1);
        item->setSizeHint(QSize(0, hint.isEmpty() ? 32 : 48));
        list_->setItemWidget(item, host);
    }

    const BookmarkNode* current_folder() const {
        if (!source_loaded_ || current_source_.id.isEmpty()) return nullptr;
        const BookmarkNode* node = &current_tree_.root;
        for (int index : folder_stack_) {
            if (node == nullptr || index < 0 ||
                index >= static_cast<int>(node->children.size())) {
                return nullptr;
            }
            const BookmarkNode& child = node->children.at(index);
            if (child.kind != BookmarkNodeKind::Folder) return nullptr;
            node = &child;
        }
        return node;
    }

    void select_source(const BookmarkProfileSource& source, bool persist) {
        current_source_ = source;
        source_id_ = source.id;
        profile_group_id_ = source.browser_id;
        view_ = BookmarkView::Bookmarks;
        folder_stack_.clear();
        clear_filter();
        load_current_source();
        reset_tree_expansion();
        if (persist) update_source_config(source.id);
        rebuild_list();
        update_header();
    }

    void load_current_source() {
        source_loaded_ = false;
        source_error_.clear();
        current_tree_ = BookmarkTree{};
        if (current_source_.id.isEmpty()) return;
        const QString cache_dir =
            environment_.services != nullptr
                ? environment_.services->hostInfo().cache_dir
                : QString();
        source_loaded_ = load_bookmark_source(current_source_, cache_dir,
                                              &current_tree_, &source_error_);
    }

    void go_back() {
        if (!search_text().isEmpty()) {
            clear_filter();
            rebuild_list();
            update_header();
            return;
        }
        if (view_ == BookmarkView::Profiles) {
            source_id_.clear();
            profile_group_id_.clear();
            view_ = BookmarkView::AllBrowsers;
            update_source_config({});
            rebuild_list();
            update_header();
            return;
        }
        if (view_ != BookmarkView::Bookmarks) return;
        if (!folder_stack_.isEmpty()) {
            folder_stack_.removeLast();
            rebuild_list();
            update_header();
            return;
        }
        const BookmarkBrowserGroup* group = current_group();
        source_id_.clear();
        update_source_config({});
        current_source_ = BookmarkProfileSource{};
        current_tree_ = BookmarkTree{};
        source_loaded_ = false;
        expanded_paths_.clear();
        if (group != nullptr && group->profiles.size() > 1) {
            view_ = BookmarkView::Profiles;
            profile_group_id_ = group->id;
        } else {
            view_ = BookmarkView::AllBrowsers;
            profile_group_id_.clear();
        }
        rebuild_list();
        update_header();
    }

    void set_tree_mode(bool tree, bool persist) {
        if (tree_mode_ == tree && persist) {
            // Still persist explicitly, e.g. when the config dialog wrote a
            // stale value before the content was recreated.
            if (config_.value(QStringLiteral("viewMode")).toString() !=
                (tree ? QStringLiteral("树状图") : QStringLiteral("列表"))) {
                config_.insert(QStringLiteral("viewMode"),
                               tree ? QStringLiteral("树状图")
                                    : QStringLiteral("列表"));
                if (update_) update_(config_);
            }
            return;
        }
        tree_mode_ = tree;
        url_meta_visible_ = !tree_mode_ && configured_height_ >= 3;
        folder_stack_.clear();
        clear_filter();
        reset_tree_expansion();
        if (persist) {
            config_.insert(QStringLiteral("viewMode"),
                           tree ? QStringLiteral("树状图")
                                : QStringLiteral("列表"));
            if (update_) update_(config_);
        }
        rebuild_list();
        update_header();
    }

    void toggle_tree_path(const QString& path) {
        const BookmarkNode* node = node_for_tree_path(path);
        if (node == nullptr || node->kind != BookmarkNodeKind::Folder ||
            node->children.isEmpty()) {
            return;
        }
        const int scroll = list_->verticalScrollBar()->value();
        if (expanded_paths_.contains(path)) {
            expanded_paths_.remove(path);
        } else {
            expanded_paths_.insert(path);
        }
        rebuild_list();
        list_->verticalScrollBar()->setValue(scroll);
    }

    void on_item_clicked(QListWidgetItem* item) {
        if (item == nullptr) return;
        const int role = item->data(Qt::UserRole).toInt();
        const QString value = item->data(Qt::UserRole + 1).toString();
        if (role == static_cast<int>(RowRole::BrowserGroup)) {
            const BookmarkBrowserGroup* group = find_group(value);
            if (group == nullptr) return;
            if (group->profiles.size() == 1) {
                select_source(group->profiles.first(), true);
            } else {
                clear_filter();
                source_id_.clear();
                update_source_config({});
                profile_group_id_ = group->id;
                view_ = BookmarkView::Profiles;
                rebuild_list();
                update_header();
            }
            return;
        }
        if (role == static_cast<int>(RowRole::Profile)) {
            const BookmarkProfileSource* source = find_source(value);
            if (source != nullptr) select_source(*source, true);
            return;
        }
        if (role == static_cast<int>(RowRole::TreeFolder)) {
            toggle_tree_path(value);
            return;
        }
        if (role == static_cast<int>(RowRole::Folder)) {
            bool ok = false;
            const int index = value.toInt(&ok);
            if (!ok) return;
            const BookmarkNode* folder = current_folder();
            if (folder == nullptr || index < 0 ||
                index >= static_cast<int>(folder->children.size())) {
                return;
            }
            folder_stack_.push_back(index);
            clear_filter();
            rebuild_list();
            update_header();
            return;
        }
        if (role == static_cast<int>(RowRole::Url)) {
            open_bookmark(value);
        }
    }

    QString browser_exe_for_open() const {
        const QString mode =
            config_.value(QStringLiteral("openMode")).toString();
        if (mode == QStringLiteral("指定浏览器")) {
            return config_.value(QStringLiteral("browserPath")).toString();
        }
        if (mode == QStringLiteral("书签所属浏览器")) {
            return current_source_.browser_exe;
        }
        return {};
    }

    void open_bookmark(const QString& url) {
        if (!is_web_bookmark_url(url)) {
            if (environment_.toast) {
                environment_.toast(QStringLiteral("此书签协议暂不支持打开"));
            }
            return;
        }
        const OpenExternalResult result =
            open_external_url(url, browser_exe_for_open());
        if (!result.ok) {
            if (environment_.toast) environment_.toast(result.error);
            return;
        }
        if (!result.warning.isEmpty() && environment_.toast) {
            environment_.toast(result.warning);
        }
    }

    void show_source_menu() {
        if (source_menu_ == nullptr || source_ == nullptr) return;
        source_menu_->popup(
            source_->mapToGlobal(QPoint(0, source_->height() + 2)));
    }

    void rebuild_source_menu() {
        source_menu_->clear();
        auto* all = source_menu_->addAction(QStringLiteral("全部来源"));
        all->setCheckable(true);
        all->setChecked(current_source_.id.isEmpty());
        connect(all, &QAction::triggered, this, [this]() {
            source_id_.clear();
            profile_group_id_.clear();
            current_source_ = BookmarkProfileSource{};
            current_tree_ = BookmarkTree{};
            source_loaded_ = false;
            expanded_paths_.clear();
            view_ = BookmarkView::AllBrowsers;
            update_source_config({});
            clear_filter();
            rebuild_list();
            update_header();
        });
        source_menu_->addSeparator();
        for (const auto& group : groups_) {
            const QIcon icon = icon_for_browser(group.exe);
            if (group.profiles.size() == 1) {
                const auto& source = group.profiles.first();
                auto* action = source_menu_->addAction(icon, group.name);
                action->setCheckable(true);
                action->setChecked(current_source_.id == source.id);
                connect(action, &QAction::triggered, this,
                        [this, source]() { select_source(source, true); });
                continue;
            }
            QMenu* submenu = source_menu_->addMenu(icon, group.name);
            for (const auto& source : group.profiles) {
                auto* action = submenu->addAction(source.profile_name);
                action->setCheckable(true);
                action->setChecked(current_source_.id == source.id);
                connect(action, &QAction::triggered, this,
                        [this, source]() { select_source(source, true); });
            }
        }
        source_menu_->addSeparator();
        QMenu* display = source_menu_->addMenu(QStringLiteral("显示方式"));
        auto* list_action = display->addAction(QStringLiteral("列表"));
        list_action->setCheckable(true);
        list_action->setChecked(!tree_mode_);
        connect(list_action, &QAction::triggered, this,
                [this]() { set_tree_mode(false, true); });
        auto* tree_action = display->addAction(QStringLiteral("树状图"));
        tree_action->setCheckable(true);
        tree_action->setChecked(tree_mode_);
        connect(tree_action, &QAction::triggered, this,
                [this]() { set_tree_mode(true, true); });
        source_menu_->addSeparator();
        auto* refresh = source_menu_->addAction(QStringLiteral("重新检测"));
        connect(refresh, &QAction::triggered, this, [this]() { refresh_all(); });
    }

    QJsonObject config_;
    WidgetEnvironment environment_;
    WidgetConfigUpdate update_;
    QVector<BrowserEntry> browser_catalog_;
    QVector<BookmarkBrowserGroup> groups_;
    QString groups_error_;
    QString source_id_;
    QString profile_group_id_;
    BookmarkView view_ = BookmarkView::AllBrowsers;
    BookmarkProfileSource current_source_;
    BookmarkTree current_tree_;
    bool source_loaded_ = false;
    QString source_error_;
    QVector<int> folder_stack_;
    QSet<QString> expanded_paths_;
    bool tree_mode_ = false;
    int configured_height_ = 4;
    bool url_meta_visible_ = false;
    QToolButton* back_ = nullptr;
    ElideLabel* crumb_ = nullptr;
    QToolButton* source_ = nullptr;
    QMenu* source_menu_ = nullptr;
    QToolButton* mode_toggle_ = nullptr;
    QToolButton* refresh_ = nullptr;
    QLineEdit* filter_ = nullptr;
    QAction* clear_action_ = nullptr;
    QTimer* filter_timer_ = nullptr;
    QListWidget* list_ = nullptr;
    QHash<QString, QIcon> site_icon_cache_;
    QSet<QString> requested_site_icons_;
};

}  // namespace

bool is_bookmarks_widget_type(const QString& type) {
    return type == QStringLiteral("bookmarks");
}

QWidget* create_bookmarks_widget_content(const QString& type,
                                         const QJsonObject& config,
                                         const WidgetEnvironment& environment,
                                         WidgetConfigUpdate update, QWidget* parent) {
    if (!is_bookmarks_widget_type(type)) return nullptr;
    return new BookmarksContent(config, environment, std::move(update), parent);
}

}  // namespace fennec::negone
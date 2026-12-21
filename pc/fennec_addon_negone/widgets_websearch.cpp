#include "widgets_websearch.h"

#include <QApplication>
#include <QCompleter>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHash>
#include <QHideEvent>
#include <QIcon>
#include <QJsonArray>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMenu>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPair>
#include <QPixmap>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QResizeEvent>
#include <QSet>
#include <QShowEvent>
#include <QSizePolicy>
#include <QStyle>
#include <QStringListModel>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <string>
#include <utility>

#include "fennec/addon/addon_api.h"
#include "browser_catalog.h"
#include "web_search.h"

namespace fennec::negone {
namespace {

QString history_path(const WidgetEnvironment& environment) {
    if (environment.services == nullptr) return {};
    const QString data_dir = environment.services->hostInfo().data_dir;
    if (data_dir.isEmpty()) return {};
    return QDir(data_dir).filePath(QStringLiteral("websearch-recents.json"));
}

QIcon icon_from_favicon_png(const QByteArray& png) {
    if (png.isEmpty()) return {};
    QPixmap pixmap;
    if (!pixmap.loadFromData(png)) return {};
    return QIcon(pixmap);
}

bool websearch_is_dark(const QWidget* widget) {
    const QWidget* top = widget != nullptr ? widget->window() : nullptr;
    return top != nullptr && top->property("negoneDark").toBool();
}

QString suggestion_popup_style(bool dark) {
    if (dark) {
        return QStringLiteral(
                   "#negoneWebSearchSuggestPopup {"
                   " background:#24262B; color:#ECEDF0;"
                   " border:1px solid rgba(255,255,255,0.12);"
                   " border-radius:8px; padding:4px; outline:0; }"
                   "#negoneWebSearchSuggestPopup::item {"
                   " padding:3px 8px; border-radius:6px; min-height:18px; }"
                   "#negoneWebSearchSuggestPopup::item:selected {"
                   " background:rgba(52,130,255,0.30); color:#DCEAFF; }"
                   "#negoneWebSearchSuggestPopup QScrollBar:vertical {"
                   " background:transparent; width:6px; margin:0; }"
                   "#negoneWebSearchSuggestPopup QScrollBar::handle:vertical {"
                   " background:rgba(255,255,255,0.22); border-radius:3px;"
                   " min-height:20px; }"
                   "#negoneWebSearchSuggestPopup QScrollBar::add-line:vertical,"
                   "#negoneWebSearchSuggestPopup QScrollBar::sub-line:vertical {"
                   " height:0; background:none; border:none; }"
                   "#negoneWebSearchSuggestPopup QScrollBar::add-page:vertical,"
                   "#negoneWebSearchSuggestPopup QScrollBar::sub-page:vertical {"
                   " background:none; }");
    }
    return QStringLiteral(
        "#negoneWebSearchSuggestPopup {"
        " background:#FFFFFF; color:#17181C;"
        " border:1px solid #D9DEE8;"
        " border-radius:8px; padding:4px; outline:0; }"
        "#negoneWebSearchSuggestPopup::item {"
        " padding:3px 8px; border-radius:6px; min-height:18px; }"
        "#negoneWebSearchSuggestPopup::item:selected {"
        " background:#EAF3FF; color:#2569D9; }"
        "#negoneWebSearchSuggestPopup QScrollBar:vertical {"
        " background:transparent; width:6px; margin:0; }"
        "#negoneWebSearchSuggestPopup QScrollBar::handle:vertical {"
        " background:rgba(127,131,141,0.35); border-radius:3px;"
        " min-height:20px; }"
        "#negoneWebSearchSuggestPopup QScrollBar::add-line:vertical,"
        "#negoneWebSearchSuggestPopup QScrollBar::sub-line:vertical {"
        " height:0; background:none; border:none; }"
        "#negoneWebSearchSuggestPopup QScrollBar::add-page:vertical,"
        "#negoneWebSearchSuggestPopup QScrollBar::sub-page:vertical {"
        " background:none; }");
}

void clear_layout(QLayout* layout) {
    if (layout == nullptr) return;
    while (QLayoutItem* item = layout->takeAt(0)) {
        if (QWidget* widget = item->widget()) {
            widget->hide();
            widget->deleteLater();
        } else if (QLayout* child = item->layout()) {
            clear_layout(child);
            // A sub-layout is normally the QLayoutItem itself; only delete a
            // separate wrapper once.
            if (static_cast<QLayoutItem*>(child) != item) delete child;
        }
        delete item;
    }
}

class ElidedButton final : public QPushButton {
public:
    explicit ElidedButton(QString text, QWidget* parent = nullptr)
        : QPushButton(parent), full_text_(std::move(text)) {
        setText(full_text_);
        setToolTip(full_text_);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        setMinimumWidth(0);
    }

    void set_leading_icon(const QIcon& icon) {
        setIcon(icon);
        setIconSize(QSize(14, 14));
        update_elided_text();
        updateGeometry();
        update();
    }

protected:
    void resizeEvent(QResizeEvent* event) override {
        QPushButton::resizeEvent(event);
        update_elided_text();
    }

private:
    void update_elided_text() {
        int reserved = 12;
        if (!icon().isNull()) reserved += iconSize().width() + 3;
        const int available = std::max(8, width() - reserved);
        const QString elided =
            fontMetrics().elidedText(full_text_, Qt::ElideRight, available);
        if (text() != elided) setText(elided);
    }

    QString full_text_;
};

enum class SearchExtra {
    None,
    Recent,
    Sites,
    Both,
};

SearchExtra extra_from_layout(const QString& layout) {
    const QString value = layout.trimmed();
    if (value.contains(QStringLiteral("最近")) && value.contains(QStringLiteral("常用"))) {
        return SearchExtra::Both;
    }
    if (value.contains(QStringLiteral("最近"))) return SearchExtra::Recent;
    if (value.contains(QStringLiteral("常用"))) return SearchExtra::Sites;
    return SearchExtra::None;
}

class WebSearchContent final : public QWidget {
public:
    WebSearchContent(QJsonObject config, WidgetEnvironment environment,
                     WidgetConfigUpdate update, QWidget* parent)
        : QWidget(parent),
          config_(std::move(config)),
          environment_(std::move(environment)),
          update_(std::move(update)),
          history_(history_path(environment_), kWebSearchMaxHistory) {
        setObjectName(QStringLiteral("negoneWebSearchContent"));
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        engine_ = web_search_engine_from_value(
            config_.value(QStringLiteral("engine")).toString());
        custom_template_ =
            config_.value(QStringLiteral("searchTemplate")).toString();
        suggestions_enabled_ =
            config_.value(QStringLiteral("suggestions")).toBool(true);
        browser_path_ =
            config_.value(QStringLiteral("browserPath")).toString().trimmed();
        extra_ = extra_from_layout(config_.value(QStringLiteral("layout")).toString());
        sites_ = parse_web_site_entries(config_.value(QStringLiteral("sites")).toString());
        history_.load();

        auto* root = new QVBoxLayout(this);
        root->setContentsMargins(0, 0, 0, 0);
        root->setSpacing(3);

        auto* search_row = new QHBoxLayout();
        search_row->setContentsMargins(0, 0, 0, 0);
        search_row->setSpacing(4);

        browser_ = new QToolButton(this);
        browser_->setObjectName(QStringLiteral("negoneWebSearchBrowser"));
        browser_->setAccessibleName(QStringLiteral("选择浏览器"));
        browser_->setCursor(Qt::PointingHandCursor);
        browser_->setFixedSize(26, 26);
        browser_->setIconSize(QSize(16, 16));
        browser_->setToolButtonStyle(Qt::ToolButtonIconOnly);
        browser_->setArrowType(Qt::NoArrow);
        browser_->setPopupMode(QToolButton::InstantPopup);
        menu_ = new QMenu(browser_);
        menu_->setObjectName(QStringLiteral("negoneWebSearchBrowserMenu"));
        browser_->setMenu(menu_);
        connect(menu_, &QMenu::aboutToShow, this, [this]() { rebuild_browser_menu(); });
        search_row->addWidget(browser_, 0);

        input_ = new QLineEdit(this);
        input_->setObjectName(QStringLiteral("negoneWebSearchInput"));
        input_->setAccessibleName(QStringLiteral("网页搜索输入框"));
        input_->setClearButtonEnabled(true);
        input_->setMaxLength(2048);
        input_->setFixedHeight(28);
        input_->setPlaceholderText(
            QStringLiteral("在 %1 搜索或输入网址")
                .arg(web_search_engine_value(engine_)));
        connect(input_, &QLineEdit::returnPressed, this, [this]() { submit(); });

        suggestions_model_ = new QStringListModel(this);
        completer_ = new QCompleter(suggestions_model_, this);
        completer_->setCompletionMode(QCompleter::UnfilteredPopupCompletion);
        completer_->setCaseSensitivity(Qt::CaseInsensitive);
        completer_->setMaxVisibleItems(6);
        completer_->setWrapAround(false);
        completer_->setModelSorting(QCompleter::UnsortedModel);
        auto* popup = completer_->popup();
        popup->setObjectName(QStringLiteral("negoneWebSearchSuggestPopup"));
        popup->setAccessibleName(QStringLiteral("搜索建议"));
        popup->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        popup->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        popup->setMouseTracking(true);
        if (auto* list = qobject_cast<QListView*>(popup)) {
            list->setFrameShape(QFrame::NoFrame);
            list->setUniformItemSizes(true);
            list->setSelectionBehavior(QAbstractItemView::SelectRows);
            list->setEditTriggers(QAbstractItemView::NoEditTriggers);
            list->setTextElideMode(Qt::ElideRight);
            list->setWordWrap(false);
        }
        input_->setCompleter(completer_);
        input_->installEventFilter(this);
        connect(input_, &QLineEdit::textEdited, this,
                [this](const QString&) { schedule_suggestions(); });
        connect(input_, &QLineEdit::textChanged, this,
                [this](const QString& text) {
                    if (text.trimmed().isEmpty()) {
                        if (suggestions_timer_ != nullptr) {
                            suggestions_timer_->stop();
                        }
                        abort_suggestion_request();
                        hide_suggestions();
                    }
                });
        connect(completer_, QOverload<const QString&>::of(&QCompleter::activated),
                this, [this](const QString& text) { activate_suggestion(text); });

        suggestions_timer_ = new QTimer(this);
        suggestions_timer_->setSingleShot(true);
        suggestions_timer_->setInterval(250);
        connect(suggestions_timer_, &QTimer::timeout, this,
                [this]() { fetch_suggestions(); });
        suggestions_network_ = new QNetworkAccessManager(this);

        search_row->addWidget(input_, 1);

        go_ = new QPushButton(QStringLiteral("搜索"), this);
        go_->setObjectName(QStringLiteral("negoneWebSearchGo"));
        go_->setAccessibleName(QStringLiteral("搜索"));
        go_->setCursor(Qt::PointingHandCursor);
        go_->setFlat(true);
        go_->setFixedSize(46, 28);
        connect(go_, &QPushButton::clicked, this, [this]() { submit(); });
        search_row->addWidget(go_, 0);
        root->addLayout(search_row);

        body_ = new QWidget(this);
        body_->setObjectName(QStringLiteral("negoneWebSearchBody"));
        body_layout_ = new QVBoxLayout(body_);
        body_layout_->setContentsMargins(0, 1, 0, 0);
        body_layout_->setSpacing(3);
        root->addWidget(body_, 1);

        hint_ = new QLabel(this);
        hint_->setObjectName(QStringLiteral("negoneWebSearchHint"));
        hint_->setText(QStringLiteral("扩展内容需要 4×2 高度"));
        hint_->setVisible(false);
        root->addWidget(hint_);

        rebuild_body();
        update_browser_button();
        update_extra_visibility();
    }

protected:
    void resizeEvent(QResizeEvent* event) override {
        QWidget::resizeEvent(event);
        update_extra_visibility();
        if (completer_ != nullptr && completer_->popup()->isVisible()) {
            completer_->popup()->setFixedWidth(input_->width());
        }
    }

    void showEvent(QShowEvent* event) override {
        QWidget::showEvent(event);
        update_extra_visibility();
        request_site_icons();
    }

    void hideEvent(QHideEvent* event) override {
        suggestions_timer_->stop();
        abort_suggestion_request();
        hide_suggestions();
        QWidget::hideEvent(event);
    }

    bool eventFilter(QObject* watched, QEvent* event) override {
        if (watched == input_ && event->type() == QEvent::KeyPress) {
            auto* key_event = static_cast<QKeyEvent*>(event);
            const bool popup_visible = completer_->popup()->isVisible();
            if (key_event->key() == Qt::Key_Escape && popup_visible) {
                suggestions_timer_->stop();
                abort_suggestion_request();
                hide_suggestions();
                return true;
            }
            if (key_event->key() == Qt::Key_Return ||
                key_event->key() == Qt::Key_Enter) {
                // Enter without an explicitly navigated suggestion must search
                // the text the user typed, not the first suggestion.
                if (popup_visible && suggestion_navigated_) {
                    const QString completion = completer_->currentCompletion();
                    if (!completion.isEmpty()) {
                        activate_suggestion(completion);
                        return true;
                    }
                }
                suggestions_timer_->stop();
                abort_suggestion_request();
                hide_suggestions();
                submit();
                return true;
            }
            if ((key_event->key() == Qt::Key_Down ||
                 key_event->key() == Qt::Key_Up) &&
                popup_visible) {
                suggestion_navigated_ = true;
            }
        }
        return QWidget::eventFilter(watched, event);
    }

private:
    bool has_recent() const {
        return extra_ == SearchExtra::Recent || extra_ == SearchExtra::Both;
    }
    bool has_sites() const {
        return extra_ == SearchExtra::Sites || extra_ == SearchExtra::Both;
    }

    bool site_icons_active() const {
        return environment_.site_icons_enabled && environment_.favicons != nullptr;
    }

    void request_site_icons() {
        if (!site_icons_active() || !isVisible()) return;
        for (const WebSiteEntry& entry : sites_) {
            if (!site_chip_views_.contains(entry.url) ||
                requested_site_icons_.contains(entry.url)) {
                continue;
            }
            requested_site_icons_.insert(entry.url);
            const QUrl page(entry.url);
            environment_.favicons->request(
                page, this, [this, url = entry.url](const QByteArray& png) {
                    update_site_icon(url, png);
                });
        }
    }

    void update_site_icon(const QString& url, const QByteArray& png) {
        const QIcon icon = icon_from_favicon_png(png);
        if (icon.isNull()) return;
        const auto it = site_chip_views_.find(url);
        if (it == site_chip_views_.end()) return;
        for (const QPointer<ElidedButton>& chip : it.value()) {
            if (chip != nullptr) chip->set_leading_icon(icon);
        }
    }

    bool suggestions_active() const {
        return suggestions_enabled_ &&
               web_search_engine_supports_suggestions(engine_);
    }

    void schedule_suggestions() {
        suggestion_navigated_ = false;
        if (suggestions_timer_ != nullptr) suggestions_timer_->stop();
        abort_suggestion_request();
        hide_suggestions();
        const QString query = input_->text().trimmed();
        if (!suggestions_active() || query.isEmpty() || query.size() > 200 ||
            is_direct_web_input(query)) {
            return;
        }
        suggestions_timer_->start();
    }

    void fetch_suggestions() {
        const QString query = input_->text().trimmed();
        if (!suggestions_active() || query.isEmpty() || query.size() > 200 ||
            is_direct_web_input(query)) {
            return;
        }
        const QUrl url = web_search_suggestion_url(engine_, query);
        if (!url.isValid()) return;

        abort_suggestion_request();
        QNetworkRequest request(url);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                             QNetworkRequest::NoLessSafeRedirectPolicy);
        request.setMaximumRedirectsAllowed(2);
        request.setTransferTimeout(3000);
        request.setHeader(QNetworkRequest::UserAgentHeader,
                          QStringLiteral("FennecTools-Agent-WebSearch/1.0"));
        request.setRawHeader("Accept", "application/json,text/javascript,*/*;q=0.1");
        QNetworkReply* reply = suggestions_network_->get(request);
        suggestions_reply_ = reply;
        reply->setProperty("suggestQuery", query);
        connect(reply, &QNetworkReply::downloadProgress, this,
                [reply](qint64 received, qint64 total) {
                    if (received > 256 * 1024 || total > 256 * 1024) reply->abort();
                });
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            if (reply != suggestions_reply_) {
                reply->deleteLater();
                return;
            }
            suggestions_reply_ = nullptr;
            const QString expected = reply->property("suggestQuery").toString();
            const int status =
                reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const bool ok = reply->error() == QNetworkReply::NoError &&
                            status >= 200 && status < 300;
            const QByteArray payload = reply->readAll();
            reply->deleteLater();
            if (!ok || expected != input_->text().trimmed() ||
                !input_->hasFocus()) {
                return;
            }
            const QStringList items = parse_web_search_suggestions(engine_, payload);
            if (items.isEmpty()) {
                hide_suggestions();
                return;
            }
            apply_suggestions(expected, items);
        });
    }

    void abort_suggestion_request() {
        if (suggestions_reply_ == nullptr) return;
        QNetworkReply* reply = suggestions_reply_;
        suggestions_reply_ = nullptr;
        reply->abort();
    }

    void hide_suggestions() {
        suggestion_navigated_ = false;
        if (suggestions_model_ != nullptr) suggestions_model_->setStringList({});
        if (completer_ != nullptr && completer_->popup()->isVisible()) {
            completer_->popup()->hide();
        }
    }

    void apply_suggestions(const QString& query, const QStringList& items) {
        if (!suggestions_active() || !input_->hasFocus()) return;
        suggestion_navigated_ = false;
        suggestions_model_->setStringList(items);
        apply_suggestion_popup_style();
        completer_->setCompletionPrefix(query);
        completer_->complete();
        QTimer::singleShot(0, this, [this]() {
            if (completer_ != nullptr && completer_->popup()->isVisible()) {
                completer_->popup()->setFixedWidth(input_->width());
            }
        });
    }

    void apply_suggestion_popup_style() {
        if (completer_ == nullptr) return;
        completer_->popup()->setStyleSheet(
            suggestion_popup_style(websearch_is_dark(this)));
    }

    void activate_suggestion(const QString& text) {
        if (text.isEmpty()) return;
        if (suggestions_timer_ != nullptr) suggestions_timer_->stop();
        abort_suggestion_request();
        suggestion_navigated_ = false;
        {
            const QSignalBlocker blocker(input_);
            input_->setText(text);
            input_->setCursorPosition(text.size());
        }
        hide_suggestions();
        submit();
        input_->setFocus();
    }

    void update_extra_visibility() {
        const bool wants_extra = extra_ != SearchExtra::None;
        const bool enough_height = height() >= 108;
        const bool show = wants_extra && enough_height;
        if (body_ != nullptr) body_->setVisible(show);
        if (hint_ != nullptr) hint_->setVisible(wants_extra && !enough_height);
    }

    void rebuild_body() {
        if (body_layout_ == nullptr) return;
        site_chip_views_.clear();
        requested_site_icons_.clear();
        clear_layout(body_layout_);
        if (extra_ == SearchExtra::None) return;

        if (extra_ == SearchExtra::Both) {
            auto* columns = new QHBoxLayout();
            columns->setContentsMargins(0, 0, 0, 0);
            columns->setSpacing(8);
            auto* recent_column = new QVBoxLayout();
            recent_column->setContentsMargins(0, 0, 0, 0);
            recent_column->setSpacing(2);
            auto* sites_column = new QVBoxLayout();
            sites_column->setContentsMargins(0, 0, 0, 0);
            sites_column->setSpacing(2);
            add_recent_section(recent_column, 2);
            add_sites_section(sites_column, 4, 2);
            columns->addLayout(recent_column, 1);
            columns->addLayout(sites_column, 1);
            body_layout_->addLayout(columns, 1);
            return;
        }
        if (has_recent()) {
            add_recent_section(body_layout_, 4);
            return;
        }
        add_sites_section(body_layout_, 6, 3);
    }

    QWidget* section_header(const QString& title, bool with_clear, QWidget* parent) {
        auto* row = new QWidget(parent);
        auto* layout = new QHBoxLayout(row);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(4);
        auto* label = new QLabel(title, row);
        label->setObjectName(QStringLiteral("negoneWebSearchSection"));
        layout->addWidget(label, 0);
        layout->addStretch(1);
        if (with_clear) {
            auto* clear = new QPushButton(QStringLiteral("清空"), row);
            clear->setObjectName(QStringLiteral("negoneWebSearchClear"));
            clear->setAccessibleName(QStringLiteral("清空最近搜索"));
            clear->setCursor(Qt::PointingHandCursor);
            clear->setFlat(true);
            clear->setFixedHeight(16);
            connect(clear, &QPushButton::clicked, this, [this]() {
                history_.clear();
                rebuild_body();
            });
            layout->addWidget(clear, 0);
        }
        return row;
    }

    void add_recent_section(QVBoxLayout* layout, int max_rows) {
        layout->addWidget(section_header(QStringLiteral("最近搜索"), true, body_));
        const int count =
            std::min(max_rows, static_cast<int>(history_.entries().size()));
        if (count <= 0) {
            auto* empty = new QLabel(QStringLiteral("暂无最近搜索（仅保存在本机）"), body_);
            empty->setObjectName(QStringLiteral("negoneWebSearchEmpty"));
            layout->addWidget(empty);
        } else {
            for (int i = 0; i < count; ++i) {
                const QString entry = history_.entries().at(i);
                auto* row = new ElidedButton(entry, body_);
                row->setObjectName(QStringLiteral("negoneWebSearchRecentRow"));
                row->setAccessibleName(QStringLiteral("最近搜索：%1").arg(entry));
                row->setCursor(Qt::PointingHandCursor);
                row->setFlat(true);
                row->setFixedHeight(19);
                connect(row, &QPushButton::clicked, this, [this, entry]() {
                    input_->setText(entry);
                    input_->setFocus();
                    submit();
                });
                layout->addWidget(row);
            }
        }
        layout->addStretch(1);
    }

    void add_sites_section(QVBoxLayout* layout, int max_sites, int columns) {
        layout->addWidget(section_header(QStringLiteral("常用网站"), false, body_));
        if (sites_.isEmpty()) {
            auto* empty =
                new QLabel(QStringLiteral("未配置常用网站，点击组件右上角设置"), body_);
            empty->setObjectName(QStringLiteral("negoneWebSearchEmpty"));
            layout->addWidget(empty);
            layout->addStretch(1);
            return;
        }
        auto* grid = new QGridLayout();
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setHorizontalSpacing(3);
        grid->setVerticalSpacing(3);
        const int count = std::min(max_sites, static_cast<int>(sites_.size()));
        for (int i = 0; i < count; ++i) {
            const WebSiteEntry entry = sites_.at(i);
            auto* chip = new ElidedButton(entry.name, body_);
            chip->setObjectName(QStringLiteral("negoneWebSearchSiteChip"));
            chip->setAccessibleName(QStringLiteral("打开站点：%1").arg(entry.name));
            chip->setToolTip(entry.url);
            chip->setCursor(Qt::PointingHandCursor);
            chip->setFlat(true);
            chip->setFixedHeight(20);
            if (site_icons_active()) {
                QIcon icon =
                    icon_from_favicon_png(environment_.favicons->cached_png(
                        QUrl(entry.url)));
                if (icon.isNull()) {
                    icon = style()->standardIcon(QStyle::SP_DriveNetIcon);
                }
                chip->set_leading_icon(icon);
                chip->setProperty("negoneSiteIconUrl", entry.url);
                site_chip_views_[entry.url].append(chip);
            }
            connect(chip, &QPushButton::clicked, this, [this, entry]() {
                QString error;
                if (!open_url(entry.url, &error) && environment_.toast) {
                    environment_.toast(error);
                }
            });
            grid->addWidget(chip, i / columns, i % columns);
        }
        for (int column = 0; column < columns; ++column) {
            grid->setColumnStretch(column, 1);
        }
        layout->addLayout(grid);
        if (count < max_sites) layout->addStretch(1);
        if (site_icons_active() && isVisible()) {
            QTimer::singleShot(0, this, [this]() { request_site_icons(); });
        }
    }

    void submit() {
        if (suggestions_timer_ != nullptr) suggestions_timer_->stop();
        abort_suggestion_request();
        hide_suggestions();
        const QString text = input_->text().trimmed();
        if (text.isEmpty()) {
            input_->setFocus();
            return;
        }
        const QString url = resolve_web_search_input(text, engine_, custom_template_);
        if (url.isEmpty()) return;
        if (engine_ == WebSearchEngine::Custom &&
            !valid_web_search_template(custom_template_) &&
            !is_direct_web_input(text) && environment_.toast) {
            environment_.toast(
                QStringLiteral("自定义搜索模板无效，已使用 Google 搜索"));
        }
        QString error;
        if (!open_url(url, &error)) {
            if (environment_.toast) environment_.toast(error);
            return;
        }
        if (has_recent()) {
            history_.add(text);
            rebuild_body();
        }
        input_->selectAll();
    }

    bool open_url(const QString& url, QString* error) {
        if (url.isEmpty()) {
            if (error != nullptr) *error = QStringLiteral("链接为空");
            return false;
        }
        if (!browser_path_.isEmpty()) {
            const QFileInfo info(browser_path_);
            if (!info.exists() || !info.isFile() ||
                info.suffix().compare(QStringLiteral("exe"), Qt::CaseInsensitive) != 0) {
                if (environment_.toast) {
                    environment_.toast(QStringLiteral("指定的浏览器不可用，已使用系统默认"));
                }
            } else if (QProcess::startDetached(info.absoluteFilePath(),
                                                 QStringList{url})) {
                return true;
            } else if (environment_.toast) {
                environment_.toast(
                    QStringLiteral("指定的浏览器启动失败，已使用系统默认"));
            }
        }
        if (QDesktopServices::openUrl(QUrl(url, QUrl::TolerantMode))) return true;
        if (error != nullptr) {
            *error = QStringLiteral("无法打开链接（系统默认浏览器不可用）");
        }
        return false;
    }

    void set_browser(const QString& path) {
        const QString normalized = path.trimmed();
        if (normalized == browser_path_) return;
        browser_path_ = normalized;
        config_[QStringLiteral("browserPath")] = browser_path_;
        if (update_) update_(config_);
        update_browser_button();
    }

    void update_browser_button() {
        if (browser_path_.isEmpty()) {
            browser_->setIcon(style()->standardIcon(QStyle::SP_DriveNetIcon));
            browser_->setToolTip(QStringLiteral("打开方式：系统默认浏览器（点击切换）"));
            browser_->setAccessibleName(QStringLiteral("选择浏览器（当前：系统默认）"));
            return;
        }
        const QFileInfo info(browser_path_);
        if (!info.exists()) {
            browser_->setIcon(style()->standardIcon(QStyle::SP_DriveNetIcon));
            browser_->setToolTip(
                QStringLiteral("指定浏览器不可用，将使用系统默认（点击切换）"));
            browser_->setAccessibleName(QStringLiteral("选择浏览器（指定程序不可用）"));
            return;
        }
        const QIcon icon = browser_icon(browser_path_);
        browser_->setIcon(icon.isNull() ? style()->standardIcon(QStyle::SP_DriveNetIcon)
                                        : icon);
        const QString name = info.completeBaseName();
        browser_->setToolTip(QStringLiteral("打开方式：%1\n%2（点击切换）")
                                 .arg(name, QDir::toNativeSeparators(browser_path_)));
        browser_->setAccessibleName(
            QStringLiteral("选择浏览器（当前：%1）").arg(name));
    }

    void rebuild_browser_menu() {
        menu_->clear();
        auto* system = menu_->addAction(style()->standardIcon(QStyle::SP_DriveNetIcon),
                                        QStringLiteral("系统默认浏览器"));
        system->setCheckable(true);
        system->setChecked(browser_path_.isEmpty());
        connect(system, &QAction::triggered, this, [this]() { set_browser({}); });

        const auto browsers = detect_browsers();
        bool current_found = browser_path_.isEmpty();
        if (!browsers.isEmpty()) menu_->addSeparator();
        for (const auto& entry : browsers) {
            auto* action = menu_->addAction(entry.name);
            action->setCheckable(true);
            action->setIcon(browser_icon(entry.exe));
            const bool checked = browser_paths_equal(entry.exe, browser_path_);
            action->setChecked(checked);
            if (checked) current_found = true;
            connect(action, &QAction::triggered, this, [this, path = entry.exe]() {
                set_browser(path);
            });
        }
        if (!browser_path_.isEmpty() && !current_found) {
            menu_->addSeparator();
            const QFileInfo info(browser_path_);
            auto* current = menu_->addAction(
                QStringLiteral("当前指定：%1").arg(info.completeBaseName()));
            current->setCheckable(true);
            current->setChecked(true);
            current->setIcon(browser_icon(browser_path_));
        }
        menu_->addSeparator();
        auto* choose = menu_->addAction(style()->standardIcon(QStyle::SP_DirOpenIcon),
                                        QStringLiteral("选择浏览器程序…"));
        connect(choose, &QAction::triggered, this, [this]() {
            const QString path = QFileDialog::getOpenFileName(
                this, QStringLiteral("选择浏览器程序"), browser_path_,
                QStringLiteral("浏览器程序 (*.exe);;所有文件 (*)"));
            if (path.isEmpty()) return;
            if (!path.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive) ||
                !QFileInfo(path).isFile()) {
                if (environment_.toast) {
                    environment_.toast(QStringLiteral("请选择有效的 .exe 浏览器程序"));
                }
                return;
            }
            set_browser(path);
        });
    }

    QJsonObject config_;
    WidgetEnvironment environment_;
    WidgetConfigUpdate update_;
    WebSearchHistory history_;
    WebSearchEngine engine_ = WebSearchEngine::Google;
    QString custom_template_;
    QString browser_path_;
    SearchExtra extra_ = SearchExtra::None;
    QVector<WebSiteEntry> sites_;
    QToolButton* browser_ = nullptr;
    QMenu* menu_ = nullptr;
    QLineEdit* input_ = nullptr;
    QPushButton* go_ = nullptr;
    QWidget* body_ = nullptr;
    QVBoxLayout* body_layout_ = nullptr;
    QLabel* hint_ = nullptr;
    QHash<QString, QVector<QPointer<ElidedButton>>> site_chip_views_;
    QSet<QString> requested_site_icons_;
    QCompleter* completer_ = nullptr;
    QStringListModel* suggestions_model_ = nullptr;
    QTimer* suggestions_timer_ = nullptr;
    QNetworkAccessManager* suggestions_network_ = nullptr;
    QNetworkReply* suggestions_reply_ = nullptr;
    bool suggestions_enabled_ = true;
    bool suggestion_navigated_ = false;
};

}  // namespace

bool is_websearch_widget_type(const QString& type) {
    return type == QStringLiteral("websearch");
}

QWidget* create_websearch_widget_content(const QString& type, const QJsonObject& config,
                                         const WidgetEnvironment& environment,
                                         WidgetConfigUpdate update, QWidget* parent) {
    if (!is_websearch_widget_type(type)) return nullptr;
    return new WebSearchContent(config, environment, std::move(update), parent);
}

}  // namespace fennec::negone
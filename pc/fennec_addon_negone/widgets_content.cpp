#include "widgets_content.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>

#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHideEvent>
#include <QHBoxLayout>
#include <QImage>
#include <QImageReader>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QFontMetrics>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QPolygonF>
#include <QPixmap>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QShowEvent>
#include <QStyle>
#include <QThread>
#include <QTimer>
#include <QUrlQuery>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <utility>

#include "github_contrib.h"
#include "widgets_resources.h"
#include "widgets_websearch.h"
#include "widgets_bookmarks.h"
#include "media_worker.h"

namespace fennec::negone {
namespace {

QLabel* label(const QString& text, const QString& object_name, QWidget* parent) {
    auto* value = new QLabel(text, parent);
    value->setObjectName(object_name);
    return value;
}

QPushButton* button(const QString& text, const QString& accessible, QWidget* parent,
                    const QString& object_name = QStringLiteral("negoneHostButton")) {
    auto* value = new QPushButton(text, parent);
    value->setObjectName(object_name);
    value->setAccessibleName(accessible);
    value->setCursor(Qt::PointingHandCursor);
    value->setFlat(true);
    return value;
}

void clear_layout(QLayout* layout) {
    if (layout == nullptr) return;
    while (QLayoutItem* item = layout->takeAt(0)) {
        if (QWidget* widget = item->widget()) widget->deleteLater();
        delete item;
    }
}

QString recent_directory() {
    PWSTR path = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_Recent, 0, nullptr, &path)) ||
        path == nullptr) {
        return {};
    }
    QString out = QString::fromWCharArray(path);
    CoTaskMemFree(path);
    return out;
}

QString weather_text(int code) {
    if (code == 0) return QStringLiteral("晴");
    if (code <= 3) return QStringLiteral("多云");
    if (code == 45 || code == 48) return QStringLiteral("雾");
    if (code >= 51 && code <= 57) return QStringLiteral("毛毛雨");
    if (code >= 61 && code <= 67) return QStringLiteral("雨");
    if (code >= 71 && code <= 77) return QStringLiteral("雪");
    if (code >= 80 && code <= 82) return QStringLiteral("阵雨");
    if (code == 85 || code == 86) return QStringLiteral("阵雪");
    if (code >= 95) return QStringLiteral("雷雨");
    return QStringLiteral("未知");
}

class RecentContent final : public QWidget {
public:
    explicit RecentContent(WidgetEnvironment environment, QWidget* parent)
        : QWidget(parent), environment_(std::move(environment)) {
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(2);
        auto* scroll = new QScrollArea(this);
        scroll->setObjectName(QStringLiteral("negoneHostScroll"));
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        rows_ = new QWidget(scroll);
        rows_->setObjectName(QStringLiteral("negoneHostRows"));
        rows_layout_ = new QVBoxLayout(rows_);
        rows_layout_->setContentsMargins(0, 0, 0, 0);
        rows_layout_->setSpacing(1);
        scroll->setWidget(rows_);
        layout->addWidget(scroll, 1);
        refresh();
    }

protected:
    void showEvent(QShowEvent* event) override {
        QWidget::showEvent(event);
        refresh();
    }

private:
    void refresh() {
        clear_layout(rows_layout_);
        const QString dir_path = recent_directory();
        QVector<QFileInfo> files;
        if (!dir_path.isEmpty()) {
            const QDir dir(dir_path);
            files = dir.entryInfoList({QStringLiteral("*.lnk")}, QDir::Files, QDir::Time);
        }
        if (files.isEmpty()) {
            rows_layout_->addWidget(label(QStringLiteral("暂无最近文件"),
                                          QStringLiteral("negoneEmptyHint"), rows_));
            return;
        }
        int count = 0;
        for (const auto& info : files) {
            if (count++ >= 6) break;
            auto* row = button(info.completeBaseName(), QStringLiteral("打开最近文件"),
                               rows_, QStringLiteral("negoneMessageRow"));
            row->setToolTip(info.absoluteFilePath());
            const QString path = info.absoluteFilePath();
            connect(row, &QPushButton::clicked, this, [this, path]() {
                const auto result = ShellExecuteW(
                    nullptr, L"open", reinterpret_cast<LPCWSTR>(path.utf16()), nullptr,
                    nullptr, SW_SHOWNORMAL);
                if (reinterpret_cast<qintptr>(result) <= 32) {
                    if (environment_.toast) environment_.toast(QStringLiteral("无法打开该文件"));
                }
            });
            rows_layout_->addWidget(row);
        }
        rows_layout_->addStretch(1);
    }

    WidgetEnvironment environment_;
    QWidget* rows_ = nullptr;
    QVBoxLayout* rows_layout_ = nullptr;
};

class PhotoContent final : public QWidget {
public:
    PhotoContent(QJsonObject config, WidgetConfigUpdate update, QWidget* parent)
        : QWidget(parent), config_(std::move(config)), update_(std::move(update)) {
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(3);
        image_ = new QLabel(this);
        image_->setObjectName(QStringLiteral("negonePhotoImage"));
        image_->setAlignment(Qt::AlignCenter);
        image_->setMinimumHeight(40);
        layout->addWidget(image_, 1);
        auto* controls = new QHBoxLayout();
        controls->setContentsMargins(0, 0, 0, 0);
        controls->setSpacing(3);
        auto* choose = button(QStringLiteral("选择文件夹"), QStringLiteral("选择照片文件夹"),
                              this);
        auto* next = button(QStringLiteral("下一张"), QStringLiteral("下一张照片"), this);
        controls->addWidget(choose);
        controls->addWidget(next);
        controls->addStretch(1);
        layout->addLayout(controls);
        connect(choose, &QPushButton::clicked, this, [this]() { choose_folder(); });
        connect(next, &QPushButton::clicked, this, [this]() { show_next(); });
        timer_ = new QTimer(this);
        timer_->setInterval(5000);
        connect(timer_, &QTimer::timeout, this, [this]() { show_next(); });
        load_images();
    }

protected:
    void showEvent(QShowEvent* event) override {
        QWidget::showEvent(event);
        if (images_.size() > 1) timer_->start();
    }
    void hideEvent(QHideEvent* event) override {
        timer_->stop();
        QWidget::hideEvent(event);
    }
    void resizeEvent(QResizeEvent* event) override {
        QWidget::resizeEvent(event);
        apply_current();
    }

private:
    QString folder() const { return config_.value(QStringLiteral("folder")).toString(); }

    void choose_folder() {
        const QString path = QFileDialog::getExistingDirectory(
            this, QStringLiteral("选择照片文件夹"), folder());
        if (path.isEmpty()) return;
        config_[QStringLiteral("folder")] = path;
        if (update_) update_(config_);
        load_images();
    }

    void load_images() {
        images_.clear();
        current_ = 0;
        timer_->stop();
        const QString path = folder();
        if (!path.isEmpty()) {
            const QDir dir(path);
            const auto files = dir.entryInfoList(
                {QStringLiteral("*.jpg"), QStringLiteral("*.jpeg"), QStringLiteral("*.png"),
                 QStringLiteral("*.webp"), QStringLiteral("*.bmp")},
                QDir::Files, QDir::Name);
            for (const auto& info : files) {
                if (images_.size() >= 50) break;
                QImageReader reader(info.absoluteFilePath());
                reader.setAutoTransform(true);
                const QSize size = reader.size();
                if (size.isValid()) {
                    const double scale = std::min(1.0, 900.0 / std::max(size.width(),
                                                                        size.height()));
                    reader.setScaledSize(
                        QSize(std::max(1, static_cast<int>(size.width() * scale)),
                              std::max(1, static_cast<int>(size.height() * scale))));
                }
                const QImage image = reader.read();
                if (!image.isNull()) images_.push_back(image);
            }
        }
        if (images_.isEmpty()) {
            image_->setPixmap({});
            image_->setText(folder().isEmpty() ? QStringLiteral("点击选择照片文件夹")
                                               : QStringLiteral("文件夹中没有图片"));
        } else {
            apply_current();
            if (images_.size() > 1 && isVisible()) timer_->start();
        }
    }

    void show_next() {
        if (images_.isEmpty()) return;
        current_ = (current_ + 1) % images_.size();
        apply_current();
    }

    void apply_current() {
        if (images_.isEmpty() || image_ == nullptr) return;
        const QPixmap pixmap = QPixmap::fromImage(images_.at(current_)).scaled(
            image_->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
        image_->setPixmap(pixmap);
    }

    QJsonObject config_;
    WidgetConfigUpdate update_;
    QLabel* image_ = nullptr;
    QTimer* timer_ = nullptr;
    QVector<QImage> images_;
    int current_ = 0;
};

class WeatherIcon final : public QWidget {
public:
    explicit WeatherIcon(QWidget* parent = nullptr) : QWidget(parent) {
        setObjectName(QStringLiteral("negoneWeatherIcon"));
        setFixedSize(52, 52);
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
    }

    void setCode(int code) {
        if (code_ == code) return;
        code_ = code;
        update();
    }

protected:
    void paintEvent(QPaintEvent* event) override {
        static_cast<void>(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const QColor sun(QStringLiteral("#F5B301"));
        const QColor cloud(QStringLiteral("#9AA0AB"));
        const QColor rain(QStringLiteral("#3482FF"));
        const QColor snow(QStringLiteral("#9CC3FF"));

        auto draw_sun = [&painter, sun](const QPointF& center, qreal radius) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(sun);
            painter.drawEllipse(center, radius, radius);
            painter.setPen(QPen(sun, 1.6, Qt::SolidLine, Qt::RoundCap));
            for (int i = 0; i < 8; ++i) {
                const qreal angle = i * 3.14159265358979323846 / 4.0;
                const QPointF dir(std::cos(angle), std::sin(angle));
                painter.drawLine(center + dir * (radius + 2.5),
                                 center + dir * (radius + 5.5));
            }
        };
        auto draw_cloud = [&painter, cloud]() {
            painter.setPen(Qt::NoPen);
            painter.setBrush(cloud);
            painter.drawEllipse(QPointF(17, 29), 8, 8);
            painter.drawEllipse(QPointF(28, 27), 10, 10);
            painter.drawRoundedRect(QRectF(12, 27, 28, 11), 5.5, 5.5);
        };
        auto draw_rain = [&painter, rain](int count) {
            painter.setPen(QPen(rain, 2.0, Qt::SolidLine, Qt::RoundCap));
            for (int i = 0; i < count; ++i) {
                const qreal x = 17 + i * 7;
                painter.drawLine(QPointF(x, 41), QPointF(x - 2, 47));
            }
        };
        auto draw_snow = [&painter, snow]() {
            painter.setPen(Qt::NoPen);
            painter.setBrush(snow);
            for (int i = 0; i < 3; ++i) {
                painter.drawEllipse(QPointF(17 + i * 7, 44), 1.8, 1.8);
            }
        };
        auto draw_fog = [&painter, cloud]() {
            painter.setPen(QPen(cloud, 1.8, Qt::SolidLine, Qt::RoundCap));
            painter.drawLine(QPointF(14, 42), QPointF(38, 42));
            painter.drawLine(QPointF(18, 47), QPointF(34, 47));
        };
        auto draw_bolt = [&painter, sun]() {
            painter.setPen(Qt::NoPen);
            painter.setBrush(sun);
            QPolygonF bolt;
            bolt << QPointF(27, 33) << QPointF(19, 44) << QPointF(24, 44)
                 << QPointF(21, 52) << QPointF(32, 40) << QPointF(26, 40);
            painter.drawPolygon(bolt);
        };

        if (code_ < 0) {
            draw_cloud();
        } else if (code_ == 0) {
            draw_sun(QPointF(26, 25), 9);
        } else if (code_ <= 3) {
            draw_sun(QPointF(21, 20), 7);
            draw_cloud();
        } else if (code_ == 45 || code_ == 48) {
            draw_cloud();
            draw_fog();
        } else if (code_ <= 57) {
            draw_cloud();
            draw_rain(2);
        } else if (code_ <= 67) {
            draw_cloud();
            draw_rain(3);
        } else if (code_ <= 77) {
            draw_cloud();
            draw_snow();
        } else if (code_ <= 82) {
            draw_sun(QPointF(21, 20), 6);
            draw_cloud();
            draw_rain(2);
        } else if (code_ <= 86) {
            draw_cloud();
            draw_snow();
        } else if (code_ >= 95) {
            draw_cloud();
            draw_bolt();
        } else {
            draw_cloud();
        }
    }

private:
    int code_ = -1;
};

class WeatherContent final : public QWidget {
public:
    WeatherContent(QJsonObject config, WidgetConfigUpdate update, QWidget* parent)
        : QWidget(parent), config_(std::move(config)), update_(std::move(update)) {
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(4);

        auto* header = new QHBoxLayout();
        header->setContentsMargins(0, 0, 0, 0);
        header->setSpacing(6);
        city_ = label(config_.value(QStringLiteral("city")).toString(),
                      QStringLiteral("negoneWeatherCity"), this);
        condition_ = label(QStringLiteral("设置城市后获取天气"),
                           QStringLiteral("negoneWeatherDetail"), this);
        condition_->setAlignment(Qt::AlignCenter);
        header->addWidget(city_);
        header->addStretch(1);
        header->addWidget(condition_, 0, Qt::AlignRight);
        layout->addLayout(header);

        auto* hero = new QHBoxLayout();
        hero->setContentsMargins(0, 0, 0, 0);
        hero->setSpacing(8);
        auto* values = new QVBoxLayout();
        values->setContentsMargins(0, 0, 0, 0);
        values->setSpacing(0);
        temp_ = label(QStringLiteral("--°"), QStringLiteral("negoneWeatherTemp"), this);
        range_ = label({}, QStringLiteral("negoneWeatherDetail"), this);
        values->addWidget(temp_);
        values->addWidget(range_);
        hero->addLayout(values, 1);
        details_ = new QWidget(this);
        auto* details_layout = new QVBoxLayout(details_);
        details_layout->setContentsMargins(0, 0, 0, 0);
        details_layout->setSpacing(1);
        details_feels_ = label(QStringLiteral("体感 —"),
                               QStringLiteral("negoneWeatherDetail"), details_);
        details_humidity_ = label(QStringLiteral("湿度 —"),
                                  QStringLiteral("negoneWeatherDetail"), details_);
        details_wind_ = label(QStringLiteral("风速 —"),
                              QStringLiteral("negoneWeatherDetail"), details_);
        details_layout->addWidget(details_feels_);
        details_layout->addWidget(details_humidity_);
        details_layout->addWidget(details_wind_);
        details_->setVisible(false);
        hero->addWidget(details_, 0);
        icon_ = new WeatherIcon(this);
        hero->addWidget(icon_, 0, Qt::AlignTop | Qt::AlignRight);
        layout->addLayout(hero);

        auto* forecast = new QGridLayout();
        forecast->setContentsMargins(0, 2, 0, 0);
        forecast->setHorizontalSpacing(6);
        forecast->setVerticalSpacing(2);
        forecast->setColumnStretch(0, 1);
        forecast->setColumnStretch(1, 1);
        forecast->setColumnStretch(2, 1);
        for (int i = 0; i < 3; ++i) {
            auto* date = label({}, QStringLiteral("negoneWeatherDate"), this);
            auto* day = label({}, QStringLiteral("negoneWeatherDay"), this);
            day->setAlignment(Qt::AlignCenter);
            auto* temperature = label({}, QStringLiteral("negoneWeatherRange"), this);
            temperature->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
            forecast->addWidget(date, i, 0);
            forecast->addWidget(day, i, 1);
            forecast->addWidget(temperature, i, 2);
            forecast_dates_.push_back(date);
            forecast_days_.push_back(day);
            forecast_ranges_.push_back(temperature);
        }
        layout->addLayout(forecast, 1);

        auto* controls = new QHBoxLayout();
        controls->setContentsMargins(0, 0, 0, 0);
        controls->setSpacing(2);
        auto* refresh = button(QStringLiteral("更新"), QStringLiteral("更新天气"), this,
                               QStringLiteral("negoneWeatherButton"));
        auto* choose = button(QStringLiteral("城市"), QStringLiteral("设置天气城市"), this,
                              QStringLiteral("negoneWeatherButton"));
        controls->addWidget(refresh);
        controls->addWidget(choose);
        controls->addStretch(1);
        layout->addLayout(controls);

        network_ = new QNetworkAccessManager(this);
        connect(refresh, &QPushButton::clicked, this, [this]() { fetch_forecast(); });
        connect(choose, &QPushButton::clicked, this, [this]() { choose_city(); });
        const QString lat = config_.value(QStringLiteral("latitude")).toString();
        const QString lon = config_.value(QStringLiteral("longitude")).toString();
        if (!lat.isEmpty() && !lon.isEmpty()) {
            fetch_forecast();
        } else if (!config_.value(QStringLiteral("city")).toString().isEmpty()) {
            geocode(config_.value(QStringLiteral("city")).toString());
        }
    }

protected:
    void resizeEvent(QResizeEvent* event) override {
        QWidget::resizeEvent(event);
        const bool wide = width() >= 300;
        if (details_ != nullptr && details_visible_ != wide) {
            details_visible_ = wide;
            details_->setVisible(wide);
        }
    }

    void showEvent(QShowEvent* event) override {
        QWidget::showEvent(event);
        const QString lat = config_.value(QStringLiteral("latitude")).toString();
        const QString lon = config_.value(QStringLiteral("longitude")).toString();
        if (!lat.isEmpty() && !lon.isEmpty() && last_fetch_ms_ > 0 &&
            QDateTime::currentMSecsSinceEpoch() - last_fetch_ms_ > 30 * 60 * 1000) {
            fetch_forecast();
        }
    }

private:
    void set_condition_text(const QString& text, bool chip) {
        condition_->setText(text);
        const QString name = chip ? QStringLiteral("negoneWeatherCondition")
                                  : QStringLiteral("negoneWeatherDetail");
        if (condition_->objectName() == name) return;
        condition_->setObjectName(name);
        condition_->style()->unpolish(condition_);
        condition_->style()->polish(condition_);
    }

    void choose_city() {
        bool ok = false;
        const QString city = QInputDialog::getText(
            this, QStringLiteral("天气城市"), QStringLiteral("城市名称（联网获取）"),
            QLineEdit::Normal, config_.value(QStringLiteral("city")).toString(), &ok);
        if (!ok || city.trimmed().isEmpty()) return;
        config_[QStringLiteral("city")] = city.trimmed();
        config_[QStringLiteral("latitude")] = QString();
        config_[QStringLiteral("longitude")] = QString();
        if (update_) update_(config_);
        city_->setText(city.trimmed());
        geocode(city.trimmed());
    }

    void geocode(const QString& city) {
        if (city.isEmpty()) return;
        set_condition_text(QStringLiteral("正在查找城市…"), false);
        QUrl url(QStringLiteral("https://geocoding-api.open-meteo.com/v1/search"));
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("name"), city);
        query.addQueryItem(QStringLiteral("count"), QStringLiteral("1"));
        query.addQueryItem(QStringLiteral("language"), QStringLiteral("zh"));
        query.addQueryItem(QStringLiteral("format"), QStringLiteral("json"));
        url.setQuery(query);
        QNetworkRequest request(url);
        request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("FennecTools"));
        request.setTransferTimeout(8000);
        auto* reply = network_->get(request);
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError) {
                set_condition_text(QStringLiteral("城市查询失败"), false);
                return;
            }
            const auto results = QJsonDocument::fromJson(reply->readAll())
                                     .object()
                                     .value(QStringLiteral("results"))
                                     .toArray();
            if (results.isEmpty()) {
                set_condition_text(QStringLiteral("未找到该城市"), false);
                return;
            }
            const auto result = results.first().toObject();
            config_[QStringLiteral("latitude")] =
                QString::number(result.value(QStringLiteral("latitude")).toDouble(), 'f', 4);
            config_[QStringLiteral("longitude")] =
                QString::number(result.value(QStringLiteral("longitude")).toDouble(), 'f', 4);
            const QString name = result.value(QStringLiteral("name")).toString();
            if (!name.isEmpty()) {
                config_[QStringLiteral("city")] = name;
                city_->setText(name);
            }
            if (update_) update_(config_);
            fetch_forecast();
        });
    }

    void fetch_forecast() {
        const QString lat = config_.value(QStringLiteral("latitude")).toString();
        const QString lon = config_.value(QStringLiteral("longitude")).toString();
        if (lat.isEmpty() || lon.isEmpty()) {
            set_condition_text(QStringLiteral("设置城市后获取天气"), false);
            return;
        }
        set_condition_text(QStringLiteral("正在获取天气…"), false);
        QUrl url(QStringLiteral("https://api.open-meteo.com/v1/forecast"));
        QUrlQuery query;
        query.addQueryItem(QStringLiteral("latitude"), lat);
        query.addQueryItem(QStringLiteral("longitude"), lon);
        query.addQueryItem(
            QStringLiteral("current"),
            QStringLiteral("temperature_2m,weather_code,relative_humidity_2m,"
                           "apparent_temperature,wind_speed_10m"));
        query.addQueryItem(QStringLiteral("daily"),
                           QStringLiteral("weather_code,temperature_2m_max,"
                                          "temperature_2m_min"));
        query.addQueryItem(QStringLiteral("timezone"), QStringLiteral("auto"));
        query.addQueryItem(QStringLiteral("forecast_days"), QStringLiteral("3"));
        url.setQuery(query);
        QNetworkRequest request(url);
        request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("FennecTools"));
        request.setTransferTimeout(8000);
        auto* reply = network_->get(request);
        connect(reply, &QNetworkReply::finished, this, [this, reply]() {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError) {
                set_condition_text(QStringLiteral("天气获取失败（网络不可用）"), false);
                details_feels_->setText(QStringLiteral("体感 —"));
                details_humidity_->setText(QStringLiteral("湿度 —"));
                details_wind_->setText(QStringLiteral("风速 —"));
                return;
            }
            const auto root = QJsonDocument::fromJson(reply->readAll()).object();
            const auto current = root.value(QStringLiteral("current")).toObject();
            const auto daily = root.value(QStringLiteral("daily")).toObject();
            const double now =
                current.value(QStringLiteral("temperature_2m")).toDouble();
            const int code = current.value(QStringLiteral("weather_code")).toInt();
            temp_->setText(QStringLiteral("%1°").arg(QString::number(now, 'f', 0)));
            set_condition_text(weather_text(code), true);
            icon_->setCode(code);
            details_feels_->setText(
                QStringLiteral("体感 %1°")
                    .arg(QString::number(
                        current.value(QStringLiteral("apparent_temperature")).toDouble(),
                        'f', 0)));
            details_humidity_->setText(
                QStringLiteral("湿度 %1%")
                    .arg(QString::number(
                        current.value(QStringLiteral("relative_humidity_2m")).toDouble(),
                        'f', 0)));
            details_wind_->setText(
                QStringLiteral("风速 %1 km/h")
                    .arg(QString::number(
                        current.value(QStringLiteral("wind_speed_10m")).toDouble(),
                        'f', 0)));
            const auto highs = daily.value(QStringLiteral("temperature_2m_max")).toArray();
            const auto lows = daily.value(QStringLiteral("temperature_2m_min")).toArray();
            if (!highs.isEmpty() && !lows.isEmpty()) {
                range_->setText(QStringLiteral("最高 %1° / 最低 %2°")
                                    .arg(QString::number(highs.first().toDouble(), 'f', 0),
                                         QString::number(lows.first().toDouble(), 'f', 0)));
            }
            const auto dates = daily.value(QStringLiteral("time")).toArray();
            const auto codes = daily.value(QStringLiteral("weather_code")).toArray();
            for (int i = 0; i < forecast_dates_.size(); ++i) {
                if (i >= dates.size()) {
                    forecast_dates_[i]->clear();
                    forecast_days_[i]->clear();
                    forecast_ranges_[i]->clear();
                    continue;
                }
                forecast_dates_[i]->setText(dates.at(i).toString().mid(5));
                const int day_code = i < codes.size() ? codes.at(i).toInt() : 0;
                forecast_days_[i]->setText(weather_text(day_code));
                const double high = i < highs.size() ? highs.at(i).toDouble() : 0.0;
                const double low = i < lows.size() ? lows.at(i).toDouble() : 0.0;
                forecast_ranges_[i]->setText(
                    QStringLiteral("%1°~%2°")
                        .arg(QString::number(low, 'f', 0),
                             QString::number(high, 'f', 0)));
            }
            last_fetch_ms_ = QDateTime::currentMSecsSinceEpoch();
        });
    }

    QJsonObject config_;
    WidgetConfigUpdate update_;
    QLabel* city_ = nullptr;
    QLabel* temp_ = nullptr;
    QLabel* condition_ = nullptr;
    QLabel* range_ = nullptr;
    WeatherIcon* icon_ = nullptr;
    QWidget* details_ = nullptr;
    QLabel* details_feels_ = nullptr;
    QLabel* details_humidity_ = nullptr;
    QLabel* details_wind_ = nullptr;
    bool details_visible_ = false;
    QVector<QLabel*> forecast_dates_;
    QVector<QLabel*> forecast_days_;
    QVector<QLabel*> forecast_ranges_;
    QNetworkAccessManager* network_ = nullptr;
    qint64 last_fetch_ms_ = 0;
};

class GithubGraph final : public QWidget {
public:
    explicit GithubGraph(QWidget* parent = nullptr) : QWidget(parent) {
        setObjectName(QStringLiteral("negoneGithubGraph"));
        setAccessibleName(QStringLiteral("GitHub 贡献热力图"));
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        setMinimumHeight(56);
    }

    void set_data(const GithubContributions& contributions) {
        columns_ = 0;
        levels_.clear();
        column_dates_.clear();
        if (!contributions.days.isEmpty()) {
            const QDate first = contributions.days.first().date;
            const QDate last = contributions.days.last().date;
            const QDate first_sunday = first.addDays(-(first.dayOfWeek() % 7));
            columns_ = static_cast<int>(first_sunday.daysTo(last) / 7) + 1;
            levels_.fill(0, columns_ * 7);
            column_dates_.reserve(columns_);
            for (int column = 0; column < columns_; ++column) {
                column_dates_.push_back(first_sunday.addDays(column * 7));
            }
            for (const auto& day : contributions.days) {
                const int column = static_cast<int>(first_sunday.daysTo(day.date) / 7);
                const int row = day.date.dayOfWeek() % 7;
                if (column >= 0 && column < columns_ && row >= 0 && row < 7) {
                    levels_[row * columns_ + column] = day.level;
                }
            }
        }
        update();
    }

    void clear_data() {
        columns_ = 0;
        levels_.clear();
        column_dates_.clear();
        update();
    }

protected:
    void paintEvent(QPaintEvent* event) override {
        static_cast<void>(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        if (columns_ <= 0 || levels_.isEmpty()) {
            painter.setPen(QColor(QStringLiteral("#8A8D96")));
            painter.drawText(rect(), Qt::AlignCenter, QStringLiteral("暂无贡献数据"));
            return;
        }

        const int rows = 7;
        const int cols = columns_;
        const int left = 2;
        const int gap = 1;
        const int available_width = std::max(1, width() - left - 4);
        const int available_height = std::max(1, height() - 16);
        int cell = (available_width - (cols - 1) * gap) / cols;
        const int height_cell = (available_height - (rows - 1) * gap) / rows;
        cell = std::clamp(std::min(cell, height_cell), 3, 12);
        const int grid_width = cols * cell + (cols - 1) * gap;
        const int grid_height = rows * cell + (rows - 1) * gap;
        const int x0 = left + std::max(0, (available_width - grid_width) / 2);
        const int y0 = 14 + std::max(0, (available_height - 14 - grid_height) / 2);

        QFont label_font = font();
        label_font.setFamilies({QStringLiteral("Segoe UI"),
                                QStringLiteral("Microsoft YaHei UI")});
        label_font.setPixelSize(8);
        painter.setFont(label_font);
        painter.setPen(QColor(QStringLiteral("#8A8D96")));

        static const char* kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
        int last_month_x = -100;
        for (int column = 0; column < cols; ++column) {
            const QDate date = column_dates_.at(column);
            if (column > 0 && date.month() == column_dates_.at(column - 1).month()) continue;
            if (column == 0 && cols > 1 &&
                column_dates_.at(1).month() != date.month()) {
                continue;  // skip a leading partial month such as Dec 29..31
            }
            const int x = x0 + column * (cell + gap);
            if (x - last_month_x < 22) continue;
            painter.drawText(QPointF(x, y0 - 3), QString::fromLatin1(kMonths[date.month() - 1]));
            last_month_x = x;
        }

        painter.setPen(Qt::NoPen);
        for (int row = 0; row < rows; ++row) {
            for (int column = 0; column < cols; ++column) {
                const int level = levels_.at(row * cols + column);
                QColor color;
                if (level <= 0) {
                    color = QColor(127, 127, 127, 36);
                } else {
                    static const int alpha[] = {0, 72, 130, 190, 255};
                    color = QColor(64, 196, 99);
                    color.setAlpha(alpha[std::clamp(level, 1, 4)]);
                }
                painter.setBrush(color);
                painter.drawRoundedRect(
                    QRectF(x0 + column * (cell + gap), y0 + row * (cell + gap), cell,
                           cell),
                    1.2, 1.2);
            }
        }

        const QDate today = QDate::currentDate();
        if (!column_dates_.isEmpty() && today >= column_dates_.first() &&
            today <= column_dates_.last().addDays(6)) {
            const int column = static_cast<int>(column_dates_.first().daysTo(today) / 7);
            const int row = today.dayOfWeek() % 7;
            if (column >= 0 && column < cols) {
                painter.setPen(QPen(QColor(QStringLiteral("#8A8D96")), 1));
                painter.setBrush(Qt::NoBrush);
                painter.drawRoundedRect(
                    QRectF(x0 + column * (cell + gap) - 0.5,
                           y0 + row * (cell + gap) - 0.5, cell + 1, cell + 1),
                    1.6, 1.6);
            }
        }

        if (height() >= 92) {
            label_font.setPixelSize(8);
            painter.setFont(label_font);
            const QFontMetrics metrics(label_font);
            const int square = std::min(7, cell + 1);
            const int legend_row = std::max(10, square + 2);
            const int legend_y = height() - legend_row - 4;
            const int square_y = legend_y + (legend_row - square) / 2;
            const QString less = QStringLiteral("Less");
            const QString more = QStringLiteral("More");
            const int less_width = metrics.horizontalAdvance(less);
            const int more_width = metrics.horizontalAdvance(more);
            const int block_width = less_width + 4 + 4 * square + 3 * 2 + more_width + 2;
            int x = std::max(4, width() - 4 - block_width);
            painter.setPen(QColor(QStringLiteral("#8A8D96")));
            painter.drawText(QRectF(x, legend_y, less_width, legend_row),
                             Qt::AlignLeft | Qt::AlignVCenter, less);
            x += less_width + 4;
            for (int level = 1; level <= 4; ++level) {
                QColor color(64, 196, 99);
                static const int alpha[] = {0, 72, 130, 190, 255};
                color.setAlpha(alpha[level]);
                painter.setPen(Qt::NoPen);
                painter.setBrush(color);
                painter.drawRoundedRect(QRectF(x, square_y, square, square), 1.2, 1.2);
                x += square + 2;
            }
            painter.setPen(QColor(QStringLiteral("#8A8D96")));
            painter.drawText(QRectF(x + 2, legend_y, more_width, legend_row),
                             Qt::AlignLeft | Qt::AlignVCenter, more);
        }
    }

private:
    int columns_ = 0;
    QVector<int> levels_;
    QVector<QDate> column_dates_;
};

class GithubContent final : public QWidget {
public:
    GithubContent(QJsonObject config, WidgetConfigUpdate update, QWidget* parent)
        : QWidget(parent), config_(std::move(config)), update_(std::move(update)) {
        username_ = config_.value(QStringLiteral("username")).toString().trimmed();
        if (username_.startsWith(QLatin1Char('@'))) username_.remove(0, 1);
        const int current_year = QDate::currentDate().year();
        year_ = config_.value(QStringLiteral("year")).toInt(current_year);
        if (year_ < 2008 || year_ > current_year) year_ = current_year;

        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(4);

        auto* header = new QHBoxLayout();
        header->setContentsMargins(0, 0, 0, 0);
        header->setSpacing(2);
        title_ = label(QStringLiteral("GitHub · 设置用户名"),
                       QStringLiteral("negoneGithubTitle"), this);
        title_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        year_label_ = label(QString::number(year_), QStringLiteral("negoneGithubYear"),
                            this);
        year_label_->setAlignment(Qt::AlignCenter);
        auto* previous = button(QStringLiteral("‹"), QStringLiteral("上一年"), this,
                                QStringLiteral("negoneGithubArrow"));
        auto* next = button(QStringLiteral("›"), QStringLiteral("下一年"), this,
                            QStringLiteral("negoneGithubArrow"));
        header->addWidget(title_, 1);
        header->addWidget(previous);
        header->addWidget(year_label_);
        header->addWidget(next);
        layout->addLayout(header);

        graph_ = new GithubGraph(this);
        layout->addWidget(graph_, 1);

        auto* controls = new QHBoxLayout();
        controls->setContentsMargins(0, 0, 0, 0);
        controls->setSpacing(2);
        auto* refresh = button(QStringLiteral("刷新"), QStringLiteral("刷新 GitHub 贡献"),
                               this, QStringLiteral("negoneGithubButton"));
        auto* choose = button(QStringLiteral("用户"),
                              QStringLiteral("设置 GitHub 用户名"), this,
                              QStringLiteral("negoneGithubButton"));
        controls->addWidget(refresh);
        controls->addWidget(choose);
        controls->addStretch(1);
        layout->addLayout(controls);

        network_ = new QNetworkAccessManager(this);
        connect(previous, &QPushButton::clicked, this, [this]() { set_year(year_ - 1); });
        connect(next, &QPushButton::clicked, this, [this]() { set_year(year_ + 1); });
        connect(refresh, &QPushButton::clicked, this, [this]() { fetch(); });
        connect(choose, &QPushButton::clicked, this, [this]() { choose_user(); });
        update_nav();
        if (username_.isEmpty()) {
            set_title(QStringLiteral("GitHub · 设置用户名"));
        } else {
            fetch();
        }
    }

private:
    void set_title(const QString& text) {
        title_->setText(text);
        title_->setToolTip(username_.isEmpty()
                               ? QString()
                               : QStringLiteral("%1 年 · @%2").arg(year_).arg(username_));
    }

    void update_nav() {
        const int current_year = QDate::currentDate().year();
        for (QPushButton* button :
             findChildren<QPushButton*>(QStringLiteral("negoneGithubArrow"))) {
            if (button->accessibleName() == QStringLiteral("上一年")) {
                button->setEnabled(year_ > 2008);
            } else if (button->accessibleName() == QStringLiteral("下一年")) {
                button->setEnabled(year_ < current_year);
            }
        }
        year_label_->setText(QString::number(year_));
    }

    void set_year(int year) {
        const int current_year = QDate::currentDate().year();
        year = std::clamp(year, 2008, current_year);
        if (year == year_) return;
        year_ = year;
        config_[QStringLiteral("year")] = year_;
        if (update_) update_(config_);
        update_nav();
        fetch();
    }

    void choose_user() {
        bool ok = false;
        QString name = QInputDialog::getText(
            this, QStringLiteral("GitHub 用户名"),
            QStringLiteral("用户名（仅读取公开贡献）"), QLineEdit::Normal, username_, &ok);
        name = name.trimmed();
        if (!ok || name.isEmpty()) return;
        if (name.startsWith(QLatin1Char('@'))) name.remove(0, 1);
        if (name == username_) return;
        username_ = name;
        config_[QStringLiteral("username")] = username_;
        if (update_) update_(config_);
        fetch();
    }

    void fetch() {
        ++generation_;
        const int generation = generation_;
        if (username_.isEmpty()) {
            set_title(QStringLiteral("GitHub · 设置用户名"));
            graph_->clear_data();
            return;
        }
        set_title(QStringLiteral("GitHub · 正在获取…"));
        const QString encoded =
            QString::fromLatin1(QUrl::toPercentEncoding(username_));
        const QString url_text =
            QStringLiteral("https://github.com/users/%1/contributions"
                           "?from=%2-01-01&to=%2-12-31")
                .arg(encoded)
                .arg(year_);
        QNetworkRequest request{QUrl(url_text)};
        request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("FennecTools"));
        request.setRawHeader("Accept-Language", "en-US,en;q=0.9");
        request.setTransferTimeout(12000);
        auto* reply = network_->get(request);
        connect(reply, &QNetworkReply::finished, this, [this, reply, generation]() {
            reply->deleteLater();
            if (generation != generation_) return;
            const int status =
                reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (status == 404) {
                set_title(QStringLiteral("GitHub · 用户不存在"));
                graph_->clear_data();
                return;
            }
            if (reply->error() != QNetworkReply::NoError) {
                set_title(QStringLiteral("GitHub · 获取失败"));
                graph_->clear_data();
                return;
            }
            GithubContributions data;
            QString parse_error;
            if (!parse_github_contributions(reply->readAll(), &data, &parse_error)) {
                set_title(QStringLiteral("GitHub · 数据解析失败"));
                graph_->clear_data();
                return;
            }
            set_title(QStringLiteral("GitHub · %1 次贡献")
                          .arg(QLocale().toString(data.total)));
            graph_->set_data(data);
        });
    }

    QJsonObject config_;
    WidgetConfigUpdate update_;
    QString username_;
    int year_ = 0;
    int generation_ = 0;
    QLabel* title_ = nullptr;
    QLabel* year_label_ = nullptr;
    GithubGraph* graph_ = nullptr;
    QNetworkAccessManager* network_ = nullptr;
};

class MediaContent final : public QWidget {
public:
    explicit MediaContent(QWidget* parent) : QWidget(parent) {
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(2);
        title_ = label(QStringLiteral("未在播放"),
                       QStringLiteral("negoneHostPrimary"), this);
        artist_ = label(QStringLiteral("打开播放器后自动识别"),
                        QStringLiteral("negoneHostSecondary"), this);
        status_ = label({}, QStringLiteral("negoneHostDetail"), this);
        layout->addWidget(title_);
        layout->addWidget(artist_);
        layout->addWidget(status_);
        auto* controls = new QHBoxLayout();
        controls->setContentsMargins(0, 0, 0, 0);
        controls->setSpacing(3);
        auto* previous = button(QStringLiteral("上一首"),
                                QStringLiteral("上一首"), this);
        play_ = button(QStringLiteral("播放"),
                       QStringLiteral("播放或暂停"), this);
        auto* next = button(QStringLiteral("下一首"),
                            QStringLiteral("下一首"), this);
        connect(previous, &QPushButton::clicked, this, [this]() {
            QMetaObject::invokeMethod(worker_, "previous", Qt::QueuedConnection);
        });
        connect(play_, &QPushButton::clicked, this, [this]() {
            QMetaObject::invokeMethod(worker_, "playPause", Qt::QueuedConnection);
        });
        connect(next, &QPushButton::clicked, this, [this]() {
            QMetaObject::invokeMethod(worker_, "next", Qt::QueuedConnection);
        });
        controls->addWidget(previous);
        controls->addWidget(play_);
        controls->addWidget(next);
        controls->addStretch(1);
        layout->addLayout(controls);

        thread_ = new QThread(this);
        worker_ = new MediaWorker();
        worker_->moveToThread(thread_);
        connect(thread_, &QThread::started, worker_, &MediaWorker::start);
        connect(worker_, &MediaWorker::nowPlaying, this,
                [this](const QString& title, const QString& artist, bool playing) {
                    title_->setText(title.isEmpty() ? QStringLiteral("未在播放") : title);
                    artist_->setText(artist.isEmpty()
                                         ? QStringLiteral("打开播放器后自动识别")
                                         : artist);
                    status_->setText(playing ? QStringLiteral("播放中")
                                             : QStringLiteral("已暂停 / 空闲"));
                    play_->setText(playing ? QStringLiteral("暂停")
                                           : QStringLiteral("播放"));
                });
        thread_->start();
    }

    ~MediaContent() override {
        if (worker_ != nullptr) {
            QMetaObject::invokeMethod(worker_, "stop", Qt::BlockingQueuedConnection);
            thread_->quit();
            thread_->wait(2500);
            delete worker_;
            worker_ = nullptr;
        }
    }

private:
    QLabel* title_ = nullptr;
    QLabel* artist_ = nullptr;
    QLabel* status_ = nullptr;
    QPushButton* play_ = nullptr;
    QThread* thread_ = nullptr;
    MediaWorker* worker_ = nullptr;
};

}  // namespace

bool is_content_widget_type(const QString& type) {
    return type == QStringLiteral("recent") || type == QStringLiteral("photo") ||
           type == QStringLiteral("weather") || type == QStringLiteral("media") ||
           type == QStringLiteral("github") || type == QStringLiteral("resources") ||
           is_websearch_widget_type(type) || is_bookmarks_widget_type(type);
}

QWidget* create_content_widget_content(const QString& type, const QJsonObject& config,
                                       const WidgetEnvironment& environment,
                                       WidgetConfigUpdate update, QWidget* parent) {
    if (type == QStringLiteral("recent")) {
        return new RecentContent(environment, parent);
    }
    if (type == QStringLiteral("photo")) {
        return new PhotoContent(config, std::move(update), parent);
    }
    if (type == QStringLiteral("weather")) {
        return new WeatherContent(config, std::move(update), parent);
    }
    if (type == QStringLiteral("github")) {
        return new GithubContent(config, std::move(update), parent);
    }
    if (type == QStringLiteral("media")) return new MediaContent(parent);
    if (type == QStringLiteral("resources")) {
        return create_resource_widget_content(type, config, environment, std::move(update),
                                              parent);
    }
    if (is_websearch_widget_type(type)) {
        return create_websearch_widget_content(type, config, environment,
                                               std::move(update), parent);
    }
    if (is_bookmarks_widget_type(type)) {
        return create_bookmarks_widget_content(type, config, environment,
                                               std::move(update), parent);
    }
    return nullptr;
}

}  // namespace fennec::negone
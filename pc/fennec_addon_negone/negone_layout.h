// Persistent widget grid: 3 pages, free x/y cell placement, dynamic 4..12
// columns derived from panel width; column count persists with the layout.
// This module is UI-free so the collision/slot/density rules are unit-testable.
#pragma once

#include <QJsonObject>
#include <QString>
#include <QVector>

namespace fennec::negone {

struct WidgetLayout {
    QString id;
    QString type;
    int x = 0;
    int y = 0;
    int w = 1;
    int h = 1;
    QJsonObject config;
    QJsonObject raw;  // unknown item fields preserved on save
};

struct LayoutPage {
    QVector<WidgetLayout> items;
    QJsonObject raw;  // unknown page fields preserved on save
};

class NegoneLayout {
public:
    static constexpr int kMinColumns = 4;
    static constexpr int kMaxColumns = 12;
    static constexpr int kMaxWidgetWidth = 4;  // catalog sizes stay in 1..4 units
    static constexpr int kMaxWidgetHeight = 6; // taller clipboard/detail widgets
    static constexpr int kMinPanelWidth = 360;
    static constexpr int kMaxPanelWidth = 1200;
    static constexpr int kMinCellWidth = 85;
    static constexpr int kCellGap = 8;
    static constexpr int kPanelHorizontalChrome = 44;  // 24 left + 20 right
    static constexpr int kMaxPages = 3;
    static constexpr int kMaxRows = 64;

    int active_page = 0;
    int columns = kMinColumns;
    QVector<LayoutPage> pages;

    [[nodiscard]] static NegoneLayout defaults();
    [[nodiscard]] static bool valid_size(int w, int h);
    [[nodiscard]] static int columns_for_width(int width);
    [[nodiscard]] static int minimum_width_for_columns(int columns);
    [[nodiscard]] int required_columns() const;

    [[nodiscard]] WidgetLayout* find_item(const QString& id, int* page = nullptr);
    [[nodiscard]] const WidgetLayout* find_item(const QString& id,
                                                int* page = nullptr) const;
    [[nodiscard]] WidgetLayout* find_item_at(int page, int x, int y,
                                             const QString& ignore_id = {});
    [[nodiscard]] bool area_free(int page, int x, int y, int w, int h,
                                 const QString& ignore_id = {}) const;
    [[nodiscard]] bool find_slot(int page, int w, int h, int* x, int* y) const;
    [[nodiscard]] bool find_slot_any_page(int preferred_page, int w, int h,
                                          int* page, int* x, int* y) const;

    bool add_item(int page, const QString& type, int w, int h,
                  const QJsonObject& config, QString* id, int* x = nullptr,
                  int* y = nullptr);
    bool add_item_at(int page, const WidgetLayout& item, QString* error = nullptr);
    bool move_item(int page, const QString& id, int x, int y,
                   QString* error = nullptr);
    bool move_item_to_page(int from_page, int to_page, const QString& id, int x, int y,
                           QString* error = nullptr);
    bool resize_item(int page, const QString& id, int w, int h,
                     QString* error = nullptr);
    bool remove_item(int page, const QString& id);

    bool add_page();
    bool remove_page(int index);
    void clamp_active_page();

    [[nodiscard]] QJsonObject& raw() { return raw_; }
    [[nodiscard]] const QJsonObject& raw() const { return raw_; }

    [[nodiscard]] QJsonObject to_json() const;
    bool from_json(const QJsonObject& object, QString* error = nullptr);

private:
    QJsonObject raw_;
};

class NegoneLayoutStore {
public:
    explicit NegoneLayoutStore(QString path);

    bool load(QString* error = nullptr);
    bool save(QString* error = nullptr) const;

    [[nodiscard]] NegoneLayout& data() { return data_; }
    [[nodiscard]] const NegoneLayout& data() const { return data_; }
    [[nodiscard]] const QString& path() const { return path_; }

private:
    QString path_;
    NegoneLayout data_;
};

}  // namespace fennec::negone
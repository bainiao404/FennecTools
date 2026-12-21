// The "clipboard" page (stack index 4): protocol-v3 dual tables (PC / Android),
// current entry, per-table card history with image thumbnails, sync settings and
// operation records.
#pragma once

#include <QHash>
#include <QPair>
#include <QPixmap>
#include <QVector>
#include <QWidget>

#include <cstdint>
#include <functional>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QTableWidget;
class QTimer;

namespace fennec::host {
class ClipboardController;
}

namespace fennec::ui {

class ClipboardPage : public QWidget {
public:
    using LogCallback =
        std::function<void(const QString& event, const QString& result)>;

    explicit ClipboardPage(fennec::host::ClipboardController* controller, LogCallback log,
                           QWidget* parent = nullptr);

    void refresh();
    void requestSnapshot();

private:
    void refreshEntries();
    void refreshRecords();
    void refreshCurrentPreview();
    void refreshHeader();
    void updateActionState();
    void copySelected();
    void deleteSelected();
    void showMenuFor(QListWidgetItem* item, const QPoint& global_pos);
    void showMenuAt(const QPoint& viewport_pos);
    void openImagePreview(std::uint64_t id);
    void queueThumbnail(std::uint64_t id);
    void processThumbnailQueue();
    [[nodiscard]] quint64 selectedId() const;
    [[nodiscard]] int selectedTable() const;
    [[nodiscard]] QString entriesSignature() const;

    fennec::host::ClipboardController* controller_ = nullptr;
    LogCallback log_;
    QCheckBox* text_check_ = nullptr;
    QCheckBox* image_check_ = nullptr;
    QCheckBox* push_check_ = nullptr;
    QComboBox* max_combo_ = nullptr;
    QLabel* status_label_ = nullptr;
    QLabel* meta_label_ = nullptr;
    QLabel* current_label_ = nullptr;
    QPushButton* pc_table_button_ = nullptr;
    QPushButton* android_table_button_ = nullptr;
    QLineEdit* search_edit_ = nullptr;
    QComboBox* kind_filter_ = nullptr;
    QLabel* filter_count_label_ = nullptr;
    QPushButton* copy_button_ = nullptr;
    QPushButton* send_button_ = nullptr;
    QPushButton* pin_button_ = nullptr;
    QPushButton* delete_button_ = nullptr;
    QPushButton* clear_button_ = nullptr;
    QPushButton* sync_button_ = nullptr;
    QListWidget* entries_list_ = nullptr;
    QTableWidget* records_table_ = nullptr;
    QTimer* thumbnail_timer_ = nullptr;
    QVector<QPair<int, qint64>> thumbnail_queue_;
    QHash<QString, QPixmap> thumbnail_cache_;
    QHash<quint64, QListWidgetItem*> row_items_;
    QString last_signature_;
    QString current_preview_key_;
    int table_ = 0;
};

}  // namespace fennec::ui
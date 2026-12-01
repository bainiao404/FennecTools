// The "clipboard" page (stack index 4): PC->phone clipboard sync settings, current
// content preview and push history. Extracted from GateWindow so clipboard widgets
// and refresh state stop living in the shell.
#pragma once

#include <QWidget>

#include <functional>

class QCheckBox;
class QComboBox;
class QLabel;
class QTableWidget;

namespace st::host {
class ClipboardController;
}

namespace st::ui {

class ClipboardPage : public QWidget {
public:
    using LogCallback =
        std::function<void(const QString& event, const QString& result)>;

    explicit ClipboardPage(st::host::ClipboardController* controller, LogCallback log,
                           QWidget* parent = nullptr);

    void refresh();
    void requestSnapshot();

private:
    st::host::ClipboardController* controller_ = nullptr;
    LogCallback log_;
    QCheckBox* text_check_ = nullptr;
    QCheckBox* image_check_ = nullptr;
    QCheckBox* push_check_ = nullptr;
    QComboBox* max_combo_ = nullptr;
    QLabel* status_label_ = nullptr;
    QLabel* meta_label_ = nullptr;
    QLabel* current_label_ = nullptr;
    QTableWidget* records_table_ = nullptr;
};

}  // namespace st::ui
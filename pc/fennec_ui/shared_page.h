// The "shared" page (stack index 3): shared-folder roots, executable/write permissions
// and the received-file save directory. Extracted from GateWindow.
#pragma once

#include <QWidget>

class QCheckBox;
class QLabel;
class QTableWidget;

namespace fennec::host {
class SharedFilesController;
}

namespace fennec::ui {

class SharedPage : public QWidget {
public:
    explicit SharedPage(fennec::host::SharedFilesController* controller,
                        QWidget* parent = nullptr);

    void refresh();

private:
    fennec::host::SharedFilesController* controller_ = nullptr;
    QTableWidget* folder_table_ = nullptr;
    QCheckBox* allow_open_exec_ = nullptr;
    QCheckBox* allow_sync_write_ = nullptr;
    QCheckBox* allow_sync_exec_ = nullptr;
    QLabel* save_dir_label_ = nullptr;
};

}  // namespace fennec::ui
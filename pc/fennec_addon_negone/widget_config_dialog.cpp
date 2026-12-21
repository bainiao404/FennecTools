#include "widget_config_dialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QToolButton>
#include <QVBoxLayout>

#include "widget_package_manifest.h"

namespace fennec::negone {

WidgetConfigDialog::WidgetConfigDialog(const WidgetDescriptor& descriptor,
                                       QJsonObject config, QWidget* parent)
    : QDialog(parent), descriptor_(descriptor), config_(std::move(config)) {
    setObjectName(QStringLiteral("negoneWidgetConfigDialog"));
    const QString title = QStringLiteral("配置 · %1").arg(descriptor_.title);
    setAccessibleName(title);
    setWindowTitle(title);
    setMinimumWidth(420);
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* form_host = new QWidget(scroll);
    form_host->setObjectName(QStringLiteral("negoneConfigForm"));
    form_host->setStyleSheet(
        QStringLiteral("QWidget#negoneConfigForm { background: transparent; }"));
    auto* form = new QFormLayout(form_host);
    form->setContentsMargins(0, 0, 0, 0);
    form->setHorizontalSpacing(12);
    form->setVerticalSpacing(9);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    scroll->setWidget(form_host);
    root->addWidget(scroll, 1);

    QVector<WidgetConfigField> fields;
    QString schema_error;
    if (!parse_widget_config_schema(descriptor_.config_schema, &fields, &schema_error)) {
        auto* error = new QLabel(QStringLiteral("组件配置无效：%1").arg(schema_error), this);
        error->setObjectName(QStringLiteral("negoneEmptyHint"));
        error->setWordWrap(true);
        form->addRow(error);
    } else {
        for (const auto& field : fields) {
            QWidget* editor = nullptr;
            const QJsonValue current =
                config_.contains(field.key) && !config_.value(field.key).isNull()
                    ? config_.value(field.key)
                    : field.default_value;

            if (field.type == QStringLiteral("text")) {
                auto* line = new QLineEdit(current.toString(), form_host);
                line->setAccessibleName(field.label);
                editor = line;
            } else if (field.type == QStringLiteral("textarea")) {
                auto* text = new QPlainTextEdit(form_host);
                text->setPlainText(current.toString());
                text->setFixedHeight(64);
                text->setAccessibleName(field.label);
                editor = text;
            } else if (field.type == QStringLiteral("number")) {
                auto* spin = new QDoubleSpinBox(form_host);
                double minimum = field.has_range ? field.minimum : -999999.0;
                double maximum = field.has_range ? field.maximum : 999999.0;
                spin->setRange(minimum, maximum);
                spin->setDecimals(2);
                spin->setValue(current.toDouble(field.default_value.toDouble(0.0)));
                spin->setAccessibleName(field.label);
                editor = spin;
            } else if (field.type == QStringLiteral("bool")) {
                auto* check = new QCheckBox(QStringLiteral("启用"), form_host);
                check->setChecked(current.toBool(field.default_value.toBool(false)));
                check->setAccessibleName(field.label);
                editor = check;
            } else if (field.type == QStringLiteral("select")) {
                auto* combo = new QComboBox(form_host);
                for (const auto& option : field.options) combo->addItem(option, option);
                const QString value = current.toString(field.default_value.toString());
                const int index = combo->findData(value);
                if (index >= 0) combo->setCurrentIndex(index);
                combo->setAccessibleName(field.label);
                editor = combo;
            } else if (field.type == QStringLiteral("file") ||
                       field.type == QStringLiteral("folder")) {
                auto* row = new QWidget(form_host);
                auto* layout = new QHBoxLayout(row);
                layout->setContentsMargins(0, 0, 0, 0);
                layout->setSpacing(6);
                auto* line = new QLineEdit(current.toString(), row);
                line->setAccessibleName(field.label);
                auto* browse = new QToolButton(row);
                browse->setText(QStringLiteral("…"));
                browse->setAccessibleName(QStringLiteral("浏览 ") + field.label);
                browse->setCursor(Qt::PointingHandCursor);
                layout->addWidget(line, 1);
                layout->addWidget(browse);
                const bool folder = field.type == QStringLiteral("folder");
                connect(browse, &QToolButton::clicked, row, [this, line, folder, field]() {
                    QString selected;
                    if (folder) {
                        selected = QFileDialog::getExistingDirectory(
                            this, QStringLiteral("选择 %1").arg(field.label),
                            line->text());
                    } else {
                        selected = QFileDialog::getOpenFileName(
                            this, QStringLiteral("选择 %1").arg(field.label),
                            line->text(), QStringLiteral("所有文件 (*)"));
                    }
                    if (!selected.isEmpty()) line->setText(selected);
                });
                row->setAccessibleName(field.label);
                editor = row;
            }
            if (editor == nullptr) continue;
            auto* label = new QLabel(field.label, form_host);
            label->setObjectName(QStringLiteral("negoneConfigFieldLabel"));
            label->setBuddy(editor);
            form->addRow(label, editor);
            editors_.insert(field.key, editor);
        }
    }

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         this);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("确定"));
    buttons->button(QDialogButtonBox::Ok)->setAccessibleName(QStringLiteral("确定"));
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    buttons->button(QDialogButtonBox::Cancel)->setAccessibleName(QStringLiteral("取消"));
    connect(buttons, &QDialogButtonBox::accepted, this, &WidgetConfigDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
}

void WidgetConfigDialog::accept() {
    QVector<WidgetConfigField> fields;
    QString error;
    if (!parse_widget_config_schema(descriptor_.config_schema, &fields, &error)) {
        QDialog::reject();
        return;
    }
    QJsonObject result = config_;
    for (const auto& field : fields) {
        QWidget* editor = editors_.value(field.key, nullptr);
        if (editor == nullptr) continue;
        if (field.type == QStringLiteral("text")) {
            result.insert(field.key, static_cast<QLineEdit*>(editor)->text());
        } else if (field.type == QStringLiteral("textarea")) {
            result.insert(field.key,
                          static_cast<QPlainTextEdit*>(editor)->toPlainText());
        } else if (field.type == QStringLiteral("number")) {
            result.insert(field.key, static_cast<QDoubleSpinBox*>(editor)->value());
        } else if (field.type == QStringLiteral("bool")) {
            result.insert(field.key, static_cast<QCheckBox*>(editor)->isChecked());
        } else if (field.type == QStringLiteral("select")) {
            auto* combo = static_cast<QComboBox*>(editor);
            result.insert(field.key, combo->currentData().toString());
        } else if (field.type == QStringLiteral("file") ||
                   field.type == QStringLiteral("folder")) {
            auto* line = editor->findChild<QLineEdit*>();
            if (line != nullptr) result.insert(field.key, line->text());
        }
    }
    config_ = result;
    QDialog::accept();
}

bool WidgetConfigDialog::edit(const WidgetDescriptor& descriptor, QJsonObject* config,
                              QWidget* parent) {
    if (config == nullptr) return false;
    WidgetConfigDialog dialog(descriptor, *config, parent);
    if (dialog.exec() != QDialog::Accepted) return false;
    *config = dialog.config();
    return true;
}

}  // namespace fennec::negone
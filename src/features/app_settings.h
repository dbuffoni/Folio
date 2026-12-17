// Settings dialog (FR-APP-10). Changes apply immediately and are stored in settings::store().
#pragma once
#include <QDialog>

class QComboBox;
class QLineEdit;
class QSpinBox;

namespace folio {
class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit SettingsDialog(QWidget* parent = nullptr);
    void reload();                         // refresh the controls from the stored values
    QComboBox *theme, *zoom, *units;
    QLineEdit* author;
    QSpinBox* recovery;
private:
    void resetAll();
};
}

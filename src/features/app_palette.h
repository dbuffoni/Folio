// Command palette (FR-APP-09): Ctrl+K, fuzzy search over every registered command.
#pragma once
#include <QDialog>
#include <QList>

class QAction;
class QLineEdit;
class QTreeWidget;

namespace folio {
class MainWindow;

class CommandPalette : public QDialog {
    Q_OBJECT
public:
    explicit CommandPalette(MainWindow* w);
    void setQuery(const QString& q);
    QStringList visibleIds() const;           // command ids in list order
    QString currentId() const;
    bool runCurrent();                         // trigger the highlighted command (if enabled) and close
    QLineEdit* input() const { return m_input; }
    QTreeWidget* list() const { return m_list; }
protected:
    bool eventFilter(QObject*, QEvent*) override;
    void showEvent(QShowEvent*) override;
private:
    void refill();
    MainWindow* m_win;
    QLineEdit* m_input;
    QTreeWidget* m_list;
};
}

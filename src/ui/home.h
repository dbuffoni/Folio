#pragma once
#include <QWidget>
#include <functional>

class QGridLayout;
class QListWidget;
class QLineEdit;
class QLabel;

namespace folio {
class HomeWidget : public QWidget {
    Q_OBJECT
public:
    explicit HomeWidget(QWidget* parent = nullptr);
    void addTile(const QString& id, const QString& title, const QString& icon, std::function<void()> run);
    void refreshRecent();
signals:
    void openRequested(const QString& path);
    void openDialogRequested();
protected:
    void dragEnterEvent(QDragEnterEvent*) override;
    void dropEvent(QDropEvent*) override;
    void resizeEvent(QResizeEvent*) override;
private:
    QGridLayout* m_tiles;
    QListWidget* m_recent;
    QLineEdit* m_filter;
    QLabel* m_empty = nullptr;
    int m_tileCount = 0;
};
}

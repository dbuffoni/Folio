// Help: six-slide tutorial (FR-APP-17), About, keyboard shortcuts.
#pragma once
#include <QDialog>

class QLabel;
class QPushButton;
class QStackedWidget;

namespace folio {
class MainWindow;

class TutorialDialog : public QDialog {
    Q_OBJECT
public:
    static constexpr int kSlides = 6;
    explicit TutorialDialog(QWidget* parent = nullptr);
    int slide() const { return m_index; }
    void goTo(int i);
    QString title() const;
    QPushButton *back, *next, *skip;
    bool finishedByUser() const { return m_finished; }
private:
    QStackedWidget* m_stack;
    QLabel* m_dots;
    int m_index = 0;
    bool m_finished = false;
};

class ShortcutsDialog : public QDialog {
    Q_OBJECT
public:
    explicit ShortcutsDialog(MainWindow* w);
    int rowCount() const;
};

QString aboutText();
bool tutorialDone();
}

// Main window: document tabs, mode bar, contextual toolbars, menus, status bar. Features plug in through the
// accessors below (see ui/feature.h); they never need to touch this file.
#pragma once
#include "ui/documentpage.h"
#include <QMainWindow>
#include <QMap>
#include <QMenu>
#include <QStackedWidget>
#include <QTabBar>
#include <QToolBar>
#include <functional>

class QLabel;
class QSpinBox;
class QComboBox;
class QAction;
class QActionGroup;

namespace folio {
class HomeWidget;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    // ---- documents ----
    DocumentPage* openFile(const QString& path, bool quiet = false);       // existing tab if already open; asks for a password when needed
    DocumentPage* addDocument(PdfDoc* doc);                                 // takes ownership
    DocumentPage* current() const;
    QList<DocumentPage*> pages() const;
    bool closeDocument(DocumentPage* p, bool askToSave = true);
    bool saveDocument(DocumentPage* p, bool saveAs = false);
    void showHome();
    bool maybeSaveAll();

    // ---- modes / chrome ----
    Mode mode() const { return m_mode; }
    void setMode(Mode m);
    QToolBar* toolbar(Mode m) const { return m_toolbars.value(m); }
    QToolBar* modeBar() const { return m_modeBar; }
    QMenu* menu(const QString& id) const { return m_menus.value(id); }          // file edit view tools help
    QStatusBar* statusBarWidget() const { return statusBar(); }
    HomeWidget* home() const { return m_home; }

    /// Create and register a command. `id` is a stable dotted id ("file.save"). It is listed in the command palette.
    /// If `needsDoc` the action is enabled only while a document is current.
    QAction* addCommand(const QString& id, const QString& text, const QString& icon, const QKeySequence& shortcut,
                        QMenu* menu, bool needsDoc = true);
    QAction* action(const QString& id) const { return m_actions.value(id); }
    QList<QAction*> allCommands() const { return m_actions.values(); }

    /// Short message with an optional Undo callback (status-bar toast).
    void toast(const QString& text, std::function<void()> undo = {}, int ms = 6000);
    void error(const QString& text, const QString& details = {});

    // Home screen tiles (task shortcuts)
    void addHomeTile(const QString& id, const QString& title, const QString& icon, std::function<void()> run);

signals:
    void currentChanged(DocumentPage* page);       // may be nullptr (Home)
    void modeChanged(Mode m);
    void documentOpened(DocumentPage* page);
    void documentClosing(DocumentPage* page);

protected:
    void closeEvent(QCloseEvent*) override;
    void dragEnterEvent(QDragEnterEvent*) override;
    void dropEvent(QDropEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void showEvent(QShowEvent*) override;

private:
    void onTabChanged(int index);
    void updateTabTitle(DocumentPage* p);
    void refreshActions();
    int tabOf(DocumentPage* p) const;
    void buildMenus();
    void buildStatusBar();
    void updateStatus();
    void updateToolbarLabels();
    void fitTabs();

    QTabBar* m_tabs;
    QStackedWidget* m_stack;
    HomeWidget* m_home;
    QToolBar* m_modeBar;
    QMap<Mode, QToolBar*> m_toolbars;
    QMap<Mode, QAction*> m_modeActions;
    QMap<QString, QMenu*> m_menus;
    QMap<QString, QAction*> m_actions;
    QList<QAction*> m_docActions;
    Mode m_mode = Mode::View;
    QSpinBox* m_pageBox = nullptr;
    QLabel* m_pageCount = nullptr;
    QLabel* m_pageLabel = nullptr;
    QComboBox* m_zoomBox = nullptr;
    QLabel* m_statusInfo = nullptr;
    QList<QWidget*> m_statusTools;
    QMetaObject::Connection m_viewConn[3];
};
} // namespace folio

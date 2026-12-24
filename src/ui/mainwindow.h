// The application shell. Not a widget any more: it owns the QML engine and the Qt Quick window (qml/Main.qml) and
// is exposed to QML as `shell`. Features plug in through the accessors below (see ui/feature.h); they build
// ActionLists (menus/toolbars), controllers and QML panels, and never touch widgets.
#pragma once
#include "ui/actionlist.h"
#include "ui/documentpage.h"
#include <QEventLoop>
#include <QMap>
#include <QMessageBox>
#include <QObject>
#include <QQmlApplicationEngine>
#include <QTimer>
#include <QVariantList>
#include <functional>

class QQuickWindow;

namespace folio {

/// Long-running job state shown by the progress dialog (title, text, 0..1 or -1 = busy, cancel).
class ProgressTask : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString title MEMBER m_title NOTIFY changed)
    Q_PROPERTY(QString text MEMBER m_text NOTIFY changed)
    Q_PROPERTY(double value MEMBER m_value NOTIFY changed)
    Q_PROPERTY(bool cancellable MEMBER m_cancellable NOTIFY changed)
    Q_PROPERTY(bool finished MEMBER m_finished NOTIFY changed)
public:
    using QObject::QObject;
    void setText(const QString& t) { m_text = t; emit changed(); }
    void setValue(double v) { m_value = v; emit changed(); }
    void finish() { m_finished = true; emit changed(); }
    Q_INVOKABLE void cancel() { m_cancelled = true; emit cancelRequested(); }
    bool cancelled() const { return m_cancelled; }
    QString m_title, m_text; double m_value = -1; bool m_cancellable = true, m_finished = false, m_cancelled = false;
signals:
    void changed();
    void cancelRequested();
};

class MainWindow : public QObject {
    Q_OBJECT
    Q_PROPERTY(int mode READ modeInt WRITE setModeInt NOTIFY modeChanged)
    Q_PROPERTY(int modeCount READ modeCount CONSTANT)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentIndexChanged)   // 0 = Home, n = n-th document
    Q_PROPERTY(QVariantList tabs READ tabs NOTIFY tabsChanged)
    Q_PROPERTY(QObject* current READ currentObject NOTIFY currentIndexChanged)
    Q_PROPERTY(QVariantList recent READ recent NOTIFY recentChanged)
    Q_PROPERTY(QVariantList tiles READ tiles NOTIFY tilesChanged)
    Q_PROPERTY(QObject* modeBar READ modeBarObj CONSTANT)
    Q_PROPERTY(QObject* commands READ commandsObj CONSTANT)
    Q_PROPERTY(QObject* appMenu READ appMenuObj CONSTANT)
    Q_PROPERTY(QString toastText READ toastText NOTIFY toastChanged)
    Q_PROPERTY(bool toastCanUndo READ toastCanUndo NOTIFY toastChanged)
    Q_PROPERTY(QObject* progress READ progressObj NOTIFY progressChanged)
    Q_PROPERTY(QString windowTitle READ windowTitle NOTIFY windowTitleChanged)
public:
    explicit MainWindow(QObject* parent = nullptr);
    ~MainWindow() override;

    // ---- window ----
    QQuickWindow* window() const { return m_window; }
    QQmlApplicationEngine* engine() { return &m_engine; }
    void show();
    bool isMinimized() const;
    void activate();                                   // restore, raise and focus
    void resize(int w, int h);
    bool close();                                      // asks to save; returns false if the user cancelled
    QString windowTitle() const;

    // ---- documents ----
    DocumentPage* openFile(const QString& path, bool quiet = false);       // existing tab if already open; asks for a password when needed
    DocumentPage* addDocument(PdfDoc* doc);                                 // takes ownership
    DocumentPage* current() const;
    QList<DocumentPage*> pages() const { return m_pages; }
    bool closeDocument(DocumentPage* p, bool askToSave = true);
    bool saveDocument(DocumentPage* p, bool saveAs = false);
    void showHome() { setCurrentIndex(0); }
    bool maybeSaveAll();
    int currentIndex() const { return m_index; }
    void setCurrentIndex(int i);
    QVariantList tabs() const;
    QObject* currentObject() const { return current(); }

    // ---- modes / chrome ----
    Mode mode() const { return m_mode; }
    int modeInt() const { return int(m_mode); }
    void setModeInt(int m) { setMode(Mode(m)); }
    void setMode(Mode m);
    ActionList* toolbar(Mode m) const { return m_toolbars.value(m); }
    ActionList* modeBar() const { return m_modeBar; }          // the right-hand actions of the mode bar (undo, save, ...)
    ActionList* menu(const QString& id) const { return m_menus.value(id); }          // file edit view tools help
    QObject* modeBarObj() const { return m_modeBar; }
    QObject* commandsObj() const { return m_commands; }
    QObject* appMenuObj() const { return m_appMenu; }
    /// A command that only needs a shortcut (not listed in menus or the palette).
    void addAction(QAction* a) { a->setParent(this); m_commands->addAction(a); }
    Q_INVOKABLE QObject* toolbarFor(int mode) const { return m_toolbars.value(Mode(mode)); }
    Q_INVOKABLE QObject* menuFor(const QString& id) const { return m_menus.value(id); }
    Q_INVOKABLE QStringList menuIds() const { return {"file", "edit", "view", "tools", "help"}; }
    Q_INVOKABLE QString menuTitle(const QString& id) const;
    int modeCount() const;
    Q_INVOKABLE QString modeName(int m) const;
    Q_INVOKABLE QString modeKey(int m) const;     // objectName suffix of the mode's button ("view", "fillsign"...)
    Q_INVOKABLE QString modeIcon(int m) const;
    Q_INVOKABLE bool dark() const;

    /// Create and register a command. `id` is a stable dotted id ("file.save"). It is listed in the command palette and
    /// its shortcut is active window-wide. If `needsDoc` the action is enabled only while a document is current.
    QAction* addCommand(const QString& id, const QString& text, const QString& icon, const QKeySequence& shortcut,
                        ActionList* menu, bool needsDoc = true);
    QAction* action(const QString& id) const { return m_actions.value(id); }
    QList<QAction*> allCommands() const { return m_actions.values(); }

    /// Short message with an optional Undo callback.
    void toast(const QString& text, std::function<void()> undo = {}, int ms = 6000);
    void error(const QString& text, const QString& details = {});
    QString toastText() const { return m_toast; }
    bool toastCanUndo() const { return bool(m_toastUndo); }
    Q_INVOKABLE void toastUndo();
    Q_INVOKABLE void dismissToast();

    // ---- home ----
    void addHomeTile(const QString& id, const QString& title, const QString& icon, std::function<void()> run);
    QVariantList recent() const;
    QVariantList tiles() const { return m_tiles; }
    void refreshRecent() { emit recentChanged(); }
    Q_INVOKABLE void runTile(const QString& id);
    Q_INVOKABLE void openRecent(const QString& path) { openFile(path); }
    Q_INVOKABLE void openUrls(const QVariantList& urls);
    Q_INVOKABLE void removeRecent(const QString& path);
    Q_INVOKABLE void clearRecent();
    Q_INVOKABLE void closeTab(int index);
    Q_INVOKABLE void moveTab(int from, int to);

    // ---- dialogs (all QML; modal; nested event loop so callers can use the result directly) ----
    /// Shows qml/<name>.qml (an FDialog) with `props` (+ `controller`) and returns its result map; `accepted` is set.
    QVariantMap execDialog(const QString& qmlName, const QVariantMap& props = {}, QObject* controller = nullptr);
    int message(const QString& title, const QString& text, QMessageBox::StandardButtons buttons = QMessageBox::Ok,
                QMessageBox::StandardButton def = QMessageBox::NoButton, const QString& icon = QStringLiteral("info"), const QString& details = {});
    bool confirm(const QString& title, const QString& text, const QString& okText = {});
    QString inputText(const QString& title, const QString& label, const QString& text = {}, bool password = false, bool* ok = nullptr);
    QString openFileName(const QString& title, const QString& filter, const QString& dir = {});
    QStringList openFileNames(const QString& title, const QString& filter, const QString& dir = {});
    QString saveFileName(const QString& title, const QString& suggested, const QString& filter);
    QString directoryName(const QString& title, const QString& dir = {});
    /// Runs `body` while a progress dialog is open; returns when the task finishes (task->finish()).
    ProgressTask* beginProgress(const QString& title, const QString& text = {}, bool cancellable = true);
    void endProgress(ProgressTask* t);
    QObject* progressObj() const { return m_progress; }
    Q_INVOKABLE void finishDialog(int id, bool accepted, const QVariantMap& result);

    /// Test seams: answer dialogs without showing them. Return true when handled.
    using DialogHook = std::function<bool(const QString& name, const QVariantMap& props, QVariantMap& result)>;
    using FileHook = std::function<QStringList(const QString& kind, const QString& title, const QString& suggested)>;
    static void setDialogHook(DialogHook h);
    static void setFileHook(FileHook h);

    Q_INVOKABLE bool requestClose() { return maybeSaveAll(); }
    Q_INVOKABLE void triggerCommand(const QString& id) { if (auto* a = action(id)) a->trigger(); }
    Q_INVOKABLE void gotoPage(int page);

signals:
    void currentChanged(DocumentPage* page);       // may be nullptr (Home)
    void modeChanged(Mode m);
    void currentIndexChanged();
    void tabsChanged();
    void recentChanged();
    void tilesChanged();
    void toastChanged();
    void progressChanged();
    void windowTitleChanged();
    void documentOpened(DocumentPage* page);
    void documentClosing(DocumentPage* page);
    void dialogRequested(int id, const QUrl& url, const QVariantMap& props, QObject* controller);
    void openRequested(const QStringList& files);

private:
    void refreshActions();
    int indexOfPage(DocumentPage* p) const { return m_pages.indexOf(p) + 1; }
    void buildMenus();

    QQmlApplicationEngine m_engine;
    QQuickWindow* m_window = nullptr;
    QList<DocumentPage*> m_pages;
    int m_index = 0;
    ActionList* m_modeBar;
    ActionList* m_commands;
    ActionList* m_appMenu;
    QMap<Mode, ActionList*> m_toolbars;
    QMap<QString, ActionList*> m_menus;
    QMap<QString, QAction*> m_actions;
    QList<QAction*> m_docActions;
    QVariantList m_tiles;
    QMap<QString, std::function<void()>> m_tileRun;
    Mode m_mode = Mode::View;
    QString m_toast;
    std::function<void()> m_toastUndo;
    QTimer m_toastTimer;
    int m_nextDialog = 1;
    struct Pending { QEventLoop* loop; bool accepted = false; QVariantMap result; };
    QMap<int, Pending*> m_dialogs;
    ProgressTask* m_progress = nullptr;
};
} // namespace folio

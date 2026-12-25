// One open document: owns the PdfDoc and the DocView item, and describes the panels QML shows around it
// (sidebar tabs, inspector, per-mode canvas). Panels are QML components + a C++ controller object:
//
//   page.addSidebarTab("outline", tr("Outline"), "list-tree", panelUrl("OutlinePanel"), controller);
//
// The component is loaded with `property var controller` and `property var page` set. See docs/QML-UI.md.
#pragma once
#include "ui/docview.h"
#include <QMap>
#include <QObject>
#include <QUrl>
#include <QVariantList>

namespace folio {
class MainWindow;

enum class Mode { View, Organise, Annotate, FillSign, Edit, EditForm };   // Edit = "Edit document"

/// "qrc:/qt/qml/Folio/Ui/<relative>.qml" — where components of the Folio.Ui module live.
QUrl qmlUrl(const QString& relativePath);

class DocumentPage : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString title READ title NOTIFY titleChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY titleChanged)
    Q_PROPERTY(QString path READ path NOTIFY titleChanged)
    Q_PROPERTY(int mode READ modeInt NOTIFY modeChanged)
    Q_PROPERTY(DocView* view READ view CONSTANT)
    Q_PROPERTY(QVariantList sidebarTabs READ sidebarTabs NOTIFY panelsChanged)
    Q_PROPERTY(QString sidebarTab READ sidebarTabId NOTIFY panelsChanged)
    Q_PROPERTY(bool sidebarVisible READ sidebarVisible WRITE setSidebarVisible NOTIFY panelsChanged)
    Q_PROPERTY(QVariantMap inspector READ inspectorInfo NOTIFY inspectorChanged)          // {id,url,controller,title} or empty
    Q_PROPERTY(QVariantMap modeCanvas READ modeCanvasInfo NOTIFY modeChanged)             // {url,controller} or empty (= the page view)
    Q_PROPERTY(QVariantList canvasItems READ canvasItems NOTIFY panelsChanged)            // QML items floated over the canvas
    Q_PROPERTY(bool locked READ locked CONSTANT)                           // password-protected with denied permissions (FR-SEC-07)
    Q_PROPERTY(QString lockText READ lockText CONSTANT)
    Q_PROPERTY(bool editAllowed READ editAllowed CONSTANT)
    Q_PROPERTY(bool signedDoc READ signedDoc CONSTANT)                      // contains digital signatures (FR-APP-11)
    Q_PROPERTY(bool repaired READ repaired CONSTANT)                        // opened in repair mode (FR-APP-13)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY undoChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY undoChanged)
public:
    DocumentPage(PdfDoc* doc, MainWindow* win);
    ~DocumentPage() override;

    PdfDoc* doc() const { return m_doc; }
    DocView* view() const { return m_view; }
    MainWindow* window() const { return m_win; }
    QString title() const;
    bool dirty() const;
    const Permissions& permissions() const { return m_perm; }
    bool locked() const { return m_perm.restricted; }
    bool editAllowed() const { return m_perm.edit && m_perm.annotate; }
    bool signedDoc() const { return m_signed; }
    bool repaired() const { return m_repaired; }
    QString lockText() const;                          // "This file is protected: printing, copying not allowed"
    QString path() const { return m_doc->path(); }
    Mode mode() const { return m_mode; }
    int modeInt() const { return int(m_mode); }
    void setMode(Mode m);
    bool canUndo() const { return m_doc->canUndo(); }
    bool canRedo() const { return m_doc->canRedo(); }

    /// Sidebar tab (thumbnails, outline, ...). `id` is stable; order = insertion order. `icon` is a Lucide name.
    int addSidebarTab(const QString& id, const QString& title, const QString& icon, const QUrl& qml, QObject* controller);
    Q_INVOKABLE void showSidebarTab(const QString& id);
    QString sidebarTabId() const { return m_sideCurrent; }
    QVariantList sidebarTabs() const { return m_sideTabs; }
    void setSidebarVisible(bool v);
    bool sidebarVisible() const { return m_sideVisible && !m_sideTabs.isEmpty(); }
    QObject* sidebarController(const QString& id) const;

    /// Right-hand inspector: one component per id; the pane is shown while `showInspector(id)` is active.
    void addInspector(const QString& id, const QString& title, const QUrl& qml, QObject* controller);
    void showInspector(const QString& id);
    void hideInspector();
    QString activeInspector() const { return m_inspectorId; }
    QVariantMap inspectorInfo() const;

    /// Replace the canvas while `m` is active (e.g. the Organise page grid). The DocView stays alive underneath.
    void addModeCanvas(Mode m, const QUrl& qml, QObject* controller);
    QVariantMap modeCanvasInfo() const;

    /// A QML item floated over the canvas in every mode (inline text editors, popovers, handles...). The component gets
    /// `view` (DocView), `page` and `controller`; position it with view.toViewport() — see DocView. Visible only while
    /// `modes` (list of Mode ints, empty = all) contains the current mode.
    void addCanvasItem(const QString& id, const QUrl& qml, QObject* controller, const QList<int>& modes = {});
    QVariantList canvasItems() const { return m_canvasItems; }

    /// Free-form per-document state for features (e.g. a pointer to a controller).
    void setData(const QString& key, QObject* o);
    template <class T> T* data(const QString& key) const { return qobject_cast<T*>(m_data.value(key)); }

    /// Persist/restore view state (zoom, page) — used by "recent files".
    void applyViewState(int page, double zoom);

signals:
    void modeChanged(Mode m);
    void titleChanged();
    void panelsChanged();
    void inspectorChanged(const QString& id);
    void undoChanged();

private:
    struct Panel { QString id, title, icon; QUrl url; QObject* controller; };
    PdfDoc* m_doc;
    Permissions m_perm;
    bool m_signed = false, m_repaired = false;
    MainWindow* m_win;
    DocView* m_view;
    QMap<Mode, Panel> m_modeCanvas;
    QList<Panel> m_tabsList;
    QVariantList m_sideTabs, m_canvasItems;
    QMap<QString, Panel> m_insp;
    QMap<QString, QObject*> m_data;
    QString m_inspectorId, m_sideCurrent;
    bool m_sideVisible = true;
    Mode m_mode = Mode::View;
};
} // namespace folio

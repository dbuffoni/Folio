// One open document: sidebar | canvas | inspector. Owns the PdfDoc.
#pragma once
#include "ui/docview.h"
#include <QMap>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabWidget>
#include <QWidget>

namespace folio {
class MainWindow;
class Sidebar;

enum class Mode { View, Organise, Annotate, FillSign, Edit };

class DocumentPage : public QWidget {
    Q_OBJECT
public:
    DocumentPage(PdfDoc* doc, MainWindow* win);
    ~DocumentPage() override;

    PdfDoc* doc() const { return m_doc; }
    DocView* view() const { return m_view; }
    MainWindow* window() const { return m_win; }
    QString title() const;
    QString path() const { return m_doc->path(); }
    Mode mode() const { return m_mode; }
    void setMode(Mode m);

    /// Sidebar tab (thumbnails, outline, ...). `id` is stable; order = insertion order.
    int addSidebarTab(const QString& id, QWidget* w, const QIcon& icon, const QString& title);
    void showSidebarTab(const QString& id);
    QWidget* sidebarTab(const QString& id) const;
    void setSidebarVisible(bool v);
    bool sidebarVisible() const;

    /// Right-hand inspector: one stacked widget per id; the splitter pane is shown while `showInspector(id)` is active.
    void addInspector(const QString& id, QWidget* w);
    void showInspector(const QString& id);
    void hideInspector();
    QString activeInspector() const { return m_inspectorId; }

    /// Replace the canvas while `m` is active (e.g. the Organise page grid). The DocView stays alive underneath.
    void addModeCanvas(Mode m, QWidget* w);

    /// Free-form per-document state for features (e.g. a pointer to a controller).
    void setData(const QString& key, QObject* o);
    template <class T> T* data(const QString& key) const { return qobject_cast<T*>(m_data.value(key)); }

    /// Persist/restore view state (zoom, page) — used by "recent files".
    void applyViewState(int page, double zoom);

signals:
    void modeChanged(Mode m);
    void titleChanged();
    void inspectorChanged(const QString& id);

private:
    PdfDoc* m_doc;
    MainWindow* m_win;
    DocView* m_view;
    QSplitter* m_split;
    QStackedWidget* m_canvas;
    QMap<Mode, QWidget*> m_modeCanvas;
    Sidebar* m_sidebar;
    QStackedWidget* m_inspector;
    QMap<QString, QWidget*> m_sideTabs, m_insp;
    QMap<QString, QObject*> m_data;
    QString m_inspectorId;
    Mode m_mode = Mode::View;
};
} // namespace folio

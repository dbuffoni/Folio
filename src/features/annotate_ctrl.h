// Per-document annotation controller (cache, selection, commands) and the shared tool style.
#pragma once
#include "core/annotate_model.h"
#include "ui/documentpage.h"
#include <QHash>
#include <QObject>
#include <QSet>
#include <functional>

namespace folio::annot {

/// Defaults for new annotations; the inspector edits this when nothing is selected.
class StyleState : public QObject {
    Q_OBJECT
public:
    static StyleState& instance();
    QColor markupColor{255, 213, 74};
    double markupOpacity = 0.5;
    QColor strokeColor{211, 47, 47};
    QColor fill;                                   // invalid = none
    double strokeWidth = 2;
    double opacity = 1;
    Dash dash = Dash::Solid;
    QColor textColor{0, 0, 0};
    QColor textFill;                               // invalid = transparent
    QString font = QStringLiteral("Helvetica");
    double fontSize = 14;
    bool bold = false, italic = false, border = false;
    int align = 0;
    QColor penColor{25, 118, 210};
    double penWidth = 2;
    QColor markerColor{255, 213, 74};
    double markerWidth = 14, markerOpacity = 0.4;
    QString noteIcon = QStringLiteral("Comment");
signals:
    void changed();
};
QVector<QColor> markupPalette();                          // the 6 colours of FR-ANN-01
QString author();                                   // settings key "author", default OS user

class TextEditors;
class AnnotController : public QObject {
    Q_OBJECT
public:
    explicit AnnotController(DocumentPage* page);
    static AnnotController* of(DocumentPage* p) { return p ? p->data<AnnotController>("annotate") : nullptr; }

    DocumentPage* page() const { return m_page; }
    PdfDoc* doc() const { return m_doc; }
    DocView* view() const { return m_view; }

    // ---- reading (cached per page; invalidated when the document changes) ----
    const QVector<Spec>& specs(int page);
    const QVector<Spec>* cached(int page) const;
    bool find(Ref r, Spec* out);
    /// Topmost annotation under `pt` (page space); links only when nothing else is hit. `useCacheOnly`: never touch MuPDF.
    Ref hit(int page, const QPointF& pt, double tol, bool useCacheOnly = false);
    static bool hitSpec(const Spec& s, const QPointF& pt, double tol);

    // ---- selection ----
    QVector<Ref> selection() const { return m_sel; }
    QVector<Spec> selectedSpecs();
    bool isSelected(Ref r) const { return m_sel.contains(r); }
    void setSelection(const QVector<Ref>& r);
    void clearSelection() { setSelection({}); }
    void selectAll(int page);

    // ---- changes (each one undo step) ----
    QVector<Spec> create(int page, QVector<Spec> specs, const QString& label);
    void replace(const QVector<Spec>& specs, const QString& label);
    void modifySelected(const std::function<void(Spec&)>& fn, const QString& label);
    void deleteRefs(const QVector<Ref>& refs);
    void deleteSelected();
    void copySelected();
    void cutSelected();
    bool paste();
    void duplicateSelected();
    bool canPaste() const;
    void reorderSelected(ZOrder op);
    void rotateSelected();
    /// Align the selected annotations to each other (2 or more), or spread them evenly (3 or more). Returns false when not applicable.
    bool alignSelected(Align op);
    void nudgeSelected(double dx, double dy);
    void applyMarkup(Type t, const QColor& color, double opacity, const QString& contents = {}, QVector<Spec>* created = nullptr);

    int editSerial() const { return m_serial; }
    TextEditors* editors() const { return m_editors; }
    void setEditors(TextEditors* e) { m_editors = e; }

signals:
    void selectionChanged();
    void annotationsChanged(const QList<int>& pages);   // after the document changed (cache already dropped)
    void noteEditRequested(Ref r);                       // open the note / comment editor for this annotation
    void editTextRequested(const Spec& s, bool isNew);   // inline editing of a free text box (objNum 0 when new)

private:
    void onDocChanged(const QList<int>& pages);
    void prime();
    DocumentPage* m_page;
    PdfDoc* m_doc;
    DocView* m_view;
    QHash<int, QPair<quint64, QVector<Spec>>> m_cache;
    QVector<Ref> m_sel;
    QTimer* m_primeTimer;
    int m_serial = 0;
    TextEditors* m_editors = nullptr;
    bool m_internal = false;
};
} // namespace folio::annot

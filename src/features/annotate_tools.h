// The annotation tool overlay: select/move/resize plus every creation tool (FR-ANN-01..06, 10).
#pragma once
#include "features/annotate_ctrl.h"
#include "ui/docview.h"
#include <QPolygonF>

namespace folio::annot {

enum class Tool { Select, Highlight, Underline, StrikeOut, Squiggly, Note, TextBox, Rect, Ellipse, Line, Arrow, PolyLine, Pen, Marker, Link, Eraser };
inline bool isMarkupTool(Tool t) { return t == Tool::Highlight || t == Tool::Underline || t == Tool::StrikeOut || t == Tool::Squiggly; }
Type markupType(Tool t);

class AnnotTool : public Overlay {
    Q_OBJECT
public:
    explicit AnnotTool(AnnotController* c);
    Tool kind() const { return m_kind; }
    void setKind(Tool t);
    void setActive(bool on);                       // Annotate mode on/off (paints selection, owns input)
    bool active() const { return m_active; }
    /// Fill & Sign pointer: only what the user placed there (stamps: signatures, dates, marks; free text) can be picked.
    void setPlacedOnly(bool on) { m_placedOnly = on; if (on) setKind(Tool::Select); }
    bool placedOnly() const { return m_placedOnly; }
    /// Topmost annotation under the point that this tool may pick (honours placedOnly).
    Ref pick(int page, const QPointF& pt, double tol, bool cacheOnly = false);
    QString toolId() const override { return m_active ? QStringLiteral("annotate") : QString(); }

    void paintPage(QPainter& p, DocView& v, int page) override;
    bool mousePress(DocView&, const PageHit&, QMouseEvent*) override;
    bool mouseMove(DocView&, const PageHit&, QMouseEvent*) override;
    bool mouseRelease(DocView&, const PageHit&, QMouseEvent*) override;
    bool mouseDoubleClick(DocView&, const PageHit&, QMouseEvent*) override;
    bool keyPress(DocView&, QKeyEvent*) override;
    bool contextMenu(DocView&, const PageHit&, const QPointF& viewportPos) override;
    QCursor cursorAt(DocView&, const PageHit&) override;

    /// Test hooks: state of the current gesture.
    bool dragging() const { return m_state != State::Idle; }

signals:
    void kindChanged(Tool t);

private:
    enum class State { Idle, Moving, Resizing, Rubber, Shape, Stroke, Poly, Erase };
    void eraseAt(int page, const QPointF& pt, double tol);   // deletes the freehand stroke under the pointer (own pen / highlighter strokes)
    int handleAt(const QRectF& r, const QPointF& pagePt, double tol) const;
    QRectF resized(const QRectF& r, int handle, const QPointF& delta, bool keepAspect) const;
    void finishShape(bool shift);
    void finishPoly();
    void finishStroke();
    void revertToSelect();
    void applyPendingMarkup();
    Spec baseSpec(Type t) const;
    QPointF constrained(const QPointF& a, const QPointF& b, bool shift) const;
    QPointF clampToPage(int page, QPointF p) const;
    void showLinkDialog(int page, const QRectF& r);

    AnnotController* m_c;
    DocView* m_view;
    Tool m_kind = Tool::Select;
    bool m_active = false;
    bool m_placedOnly = false;
    State m_state = State::Idle;
    int m_page = -1;
    QPointF m_start, m_cur;                        // page space (shape / stroke / poly)
    QPointF m_startVp;                             // viewport px at press (move / resize)
    QPointF m_delta;                               // page-space delta while moving / resizing
    int m_handle = -1;
    bool m_shift = false;
    QVector<Spec> m_orig;
    QVector<QPointF> m_pts;                        // pen stroke / polyline vertices
    QRectF m_rubber;
    bool m_hoverCursorValid = false;
    int m_clickPage = -1;
};
} // namespace folio::annot

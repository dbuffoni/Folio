// Text selection overlay (drag, double-click word, triple-click line) shared by view, annotate and edit features.
#pragma once
#include "ui/docview.h"
#include <QHash>

namespace folio {
struct SelectedPage {
    int page = -1;
    QVector<QRectF> rects;     // one rect per selected line fragment, page space
    QString text;
};

class TextSelection : public Overlay {
    Q_OBJECT
public:
    explicit TextSelection(DocView* v);
    bool hasSelection() const { return m_has; }
    QList<SelectedPage> pages() const;
    QString text() const;
    void clear();
    void selectAll();
    void selectRange(int page, int fromChar, int toChar);   // flat char indices within one page
    void paintPage(QPainter& p, DocView& v, int page) override;
    bool mousePress(DocView&, const PageHit&, QMouseEvent*) override;
    bool mouseMove(DocView&, const PageHit&, QMouseEvent*) override;
    bool mouseRelease(DocView&, const PageHit&, QMouseEvent*) override;
    bool mouseDoubleClick(DocView&, const PageHit&, QMouseEvent*) override;
    QCursor cursorAt(DocView&, const PageHit&) override;
signals:
    void changed();
private:
    struct Pos { int page = -1; int idx = -1; bool operator<(const Pos& o) const { return page != o.page ? page < o.page : idx < o.idx; } bool operator==(const Pos& o) const { return page == o.page && idx == o.idx; } };
    struct PageText { quint64 gen = 0; QVector<TextLine> lines; QVector<int> lineStart; int total = 0; };
    const PageText& pageText(int page);
    Pos charAt(int page, const QPointF& pt);
    QVector<QRectF> rectsFor(int page, int a, int b);
    QString textFor(int page, int a, int b);
    DocView* m_view;
    QHash<int, PageText> m_cache;
    Pos m_anchor, m_head;
    bool m_has = false, m_dragging = false;
    int m_clicks = 0;
    qint64 m_lastClick = 0;
};
} // namespace folio

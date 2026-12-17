// The Organise canvas: a virtualised page-thumbnail grid (FR-ORG-01..06).
#pragma once
#include "core/pdfdoc.h"
#include <QAbstractScrollArea>
#include <QList>
#include <QMimeData>
#include <QPointer>
#include <QUrl>
#include <functional>
#include <QPixmap>
#include <QSet>
#include <QThreadPool>
#include <QTimer>
#include <atomic>
#include <memory>

namespace folio {

class OrganiseGrid : public QAbstractScrollArea {
    Q_OBJECT
public:
    explicit OrganiseGrid(PdfDoc* doc, QWidget* parent = nullptr);
    ~OrganiseGrid() override;
    PdfDoc* doc() const { return m_doc; }

    // ---- appearance ----
    int thumbSize() const { return m_thumb; }              // width of the thumbnail box in logical px (80..320)
    void setThumbSize(int px);
    static constexpr int kMinThumb = 80, kMaxThumb = 320;

    // ---- selection (0-based, ascending) ----
    QList<int> selection() const;
    void setSelection(const QList<int>& pages, bool keepAnchor = false);
    void selectAll();
    void selectNone();
    void selectOdd();
    void selectEven();
    void invertSelection();
    int current() const { return m_current; }
    int pageCount() const { return int(m_items.size()); }

    // ---- operations: each is one undo step and keeps thumbnails/selection in step without re-rendering ----
    bool rotateSelection(int deltaDeg);
    bool deleteSelection();                                // refuses to delete every page
    bool duplicateSelection();
    bool moveSelection(int toIndex);                       // `toIndex` in the ORIGINAL order (before removal)
    bool moveSelectionBy(int pages);                       // keyboard: -1 / +1 (one page), +-columns() (one row)
    bool insertBlankAt(int at, int count, QSizeF size);
    bool importFrom(PdfDoc& src, const QList<int>& srcPages, int at);
    bool reversePages();                                   // whole document, or the selection when >= 2 pages
    bool replaceSelection(PdfDoc& src, const QList<int>& srcPages);

    // ---- geometry (viewport coordinates), also for tests ----
    int columns() const;
    QRect cellRect(int page) const;
    QRect thumbRect(int page) const;                       // the page image inside the cell
    int pageAt(const QPoint& viewportPos) const;           // -1 outside any cell
    int insertionIndexAt(const QPoint& viewportPos) const; // 0..pageCount
    bool isDragging() const { return m_drag == Drag::Items; }
    int dropIndex() const { return m_dropIndex; }
    int pendingThumbs() const { return m_pending.size(); }
    bool sizesDiffer() const { return m_mixed; }
    QString sizeBadge(int page) const;
    bool thumbReady(int page) const { return page >= 0 && page < m_items.size() && !m_items[page].thumb.isNull() && !m_items[page].stale; }
    void ensureVisible(int page);
    QSize sizeHint() const override { return {900, 700}; }

signals:
    void selectionChanged();
    void contextMenuRequested(const QPoint& globalPos);
    void pageActivated(int page);                          // double click / Enter
    void filesDropped(const QStringList& files, int at);   // PDFs dropped from the file manager
    void done(const QString& text);                        // an operation finished (toast with Undo)
    void refused(const QString& text);                     // an operation was not allowed

protected:
    bool event(QEvent*) override;
    void paintEvent(QPaintEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void contextMenuEvent(QContextMenuEvent*) override;
    void dragEnterEvent(QDragEnterEvent*) override;
    void dragMoveEvent(QDragMoveEvent*) override;
    void dragLeaveEvent(QDragLeaveEvent*) override;
    void dropEvent(QDropEvent*) override;
    void scrollContentsBy(int dx, int dy) override;
    void focusInEvent(QFocusEvent*) override { viewport()->update(); }
    void focusOutEvent(QFocusEvent*) override { viewport()->update(); }

private slots:
    void onDocChanged(const QList<int>& pages);
    void onThumb(quint64 epoch, int page, int side, const QImage& img);
    void onSizes(quint64 epoch, const QList<QPair<int, QSizeF>>& sizes);

private:
    struct Item {
        QSizeF size;                 // page space (rotation applied); invalid until known
        QPixmap thumb;
        int side = 0;                // longest side in device px of `thumb`
        bool stale = false;          // `thumb` is an old picture shown until the new one arrives
        bool requested = false;
    };
    enum class Drag { None, Pending, Items, Rubber };

    void relayout();
    int cellW() const;
    int cellH() const;
    int boxH() const;
    int labelH() const;
    int margin() const { return 12; }
    int left() const;
    QRect cellRectContent(int page) const;
    int wantedSide() const;
    void requestVisible();
    void requestSizes();
    void remap(const QVector<int>& newToOld);              // permute items (-1 = new page)
    void select(int page, Qt::KeyboardModifiers mods);
    void setCurrent(int page, bool extend);
    void autoScroll();
    void updateDrop(const QPoint& pos);
    void paintDragGhost(QPainter& p);
    void emitSel() { emit selectionChanged(); viewport()->update(); }
    void rubberSelect();
    void applyOp(const std::function<void()>& op);
    QList<QUrl> pdfUrls(const QMimeData*) const;

    PdfDoc* m_doc;
    QVector<Item> m_items;
    QSet<int> m_sel;
    int m_current = 0, m_anchor = 0;
    int m_thumb = 150;
    double m_aspect = 1.414;             // box height / width
    bool m_mixed = false;
    quint64 m_epoch = 1;
    std::shared_ptr<std::atomic<quint64>> m_wantEpoch;
    QThreadPool m_pool;
    QSet<int> m_pending;
    QTimer m_reqTimer, m_scrollTimer;
    int m_internal = 0;                  // >0 while an operation of ours runs: the changed() signal needs no rebuild
    bool m_sizesRequested = false;

    // interaction
    Drag m_drag = Drag::None;
    QPoint m_press, m_cursor;
    int m_pressPage = -1;
    bool m_pressWasSelected = false;
    int m_dropIndex = -1;
    QRect m_rubber;
    QSet<int> m_rubberBase;
    QPoint m_rubberOrigin;               // content coordinates
};

} // namespace folio

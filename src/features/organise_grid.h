// The Organise canvas controller: the page model behind the QML thumbnail grid (qml/organise/OrganiseGrid.qml).
// All document operations live here (each one undo step); QML only presents and forwards input (FR-ORG-01..06).
#pragma once
#include "core/pdfdoc.h"
#include <QAbstractListModel>
#include <QPointer>
#include <QSet>
#include <QSizeF>
#include <QQuickWindow>
#include <QThreadPool>
#include <QUrl>
#include <QVector>
#include <atomic>
#include <functional>
#include <memory>



namespace folio {
class ActionList;

class OrganiseGrid : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int pageCount READ pageCount NOTIFY countChanged)
    Q_PROPERTY(int selectionCount READ selectionCount NOTIFY selectionChanged)
    Q_PROPERTY(int thumbSize READ thumbSize WRITE setThumbSize NOTIFY thumbSizeChanged)
    Q_PROPERTY(int minThumb READ minThumb CONSTANT)
    Q_PROPERTY(int maxThumb READ maxThumb CONSTANT)
    Q_PROPERTY(double boxAspect READ boxAspect NOTIFY layoutChanged)
    Q_PROPERTY(bool sizesDiffer READ sizesDiffer NOTIFY layoutChanged)
    Q_PROPERTY(int current READ current WRITE setCurrent NOTIFY currentChanged)
    Q_PROPERTY(int docId READ docId CONSTANT)
    Q_PROPERTY(QObject* contextMenu READ contextMenu CONSTANT)
public:
    enum Role { PageRole = Qt::UserRole + 1, SelectedRole, TokenRole, BadgeRole, RotationRole, AspectRole, CurrentRole };

    explicit OrganiseGrid(PdfDoc* doc, int docId, QObject* parent = nullptr);
    ~OrganiseGrid() override;
    PdfDoc* doc() const { return m_doc; }
    int docId() const { return m_docId; }
    void setWindow(QQuickWindow* w) { m_window = w; }
    void setContextMenu(ActionList* m) { m_ctx = m; }
    QObject* contextMenu() const;

    // ---- model ----
    int rowCount(const QModelIndex& = {}) const override { return int(m_items.size()); }
    QVariant data(const QModelIndex& idx, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // ---- appearance ----
    int thumbSize() const { return m_thumb; }              // width of the thumbnail box in logical px
    void setThumbSize(int px);
    static constexpr int kMinThumb = 80, kMaxThumb = 320;
    int minThumb() const { return kMinThumb; }
    int maxThumb() const { return kMaxThumb; }
    double boxAspect() const { return m_aspect; }          // box height / width
    bool sizesDiffer() const { return m_mixed; }
    Q_INVOKABLE QString sizeBadge(int page) const;

    // ---- selection (0-based, ascending) ----
    QList<int> selection() const;
    int selectionCount() const { return int(m_sel.size()); }
    void setSelection(const QList<int>& pages, bool keepAnchor = false);
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void selectNone();
    Q_INVOKABLE void selectOdd();
    Q_INVOKABLE void selectEven();
    Q_INVOKABLE void invertSelection();
    Q_INVOKABLE bool isSelected(int page) const { return m_sel.contains(page); }
    int current() const { return m_current; }
    void setCurrent(int page);
    int pageCount() const { return int(m_items.size()); }

    // ---- input from QML (mods = Qt::KeyboardModifiers as int) ----
    Q_INVOKABLE void press(int page, int mods);            // click on a page: select; a plain click on a selected page keeps the group
    Q_INVOKABLE void clickRelease(int page, int mods);     // release without drag: collapse a group to that page
    Q_INVOKABLE void moveCurrent(int target, bool extend, bool keepSelection);   // keyboard navigation
    Q_INVOKABLE void toggleCurrent();
    Q_INVOKABLE void startRubber(bool additive);          // empty-space press: clears the selection unless additive
    Q_INVOKABLE void rubberSelect(const QList<int>& pages);   // pages under the rubber band (added to the base selection)
    Q_INVOKABLE void activate(int page) { emit pageActivated(page); }
    Q_INVOKABLE void showContextMenu(int page, double x, double y);
    Q_INVOKABLE void dropFiles(const QList<QUrl>& urls, int at);
    Q_INVOKABLE void inputEvent(const QString& kind);      // latency meter: input now, painted on the next frame

    // ---- operations: each is one undo step ----
    Q_INVOKABLE bool rotateSelection(int deltaDeg);
    Q_INVOKABLE bool deleteSelection();                    // refuses to delete every page
    Q_INVOKABLE bool duplicateSelection();
    Q_INVOKABLE bool moveSelection(int toIndex);           // `toIndex` in the ORIGINAL order (before removal)
    Q_INVOKABLE bool moveSelectionBy(int pages);           // keyboard: -1 / +1 (one page), +-columns() (one row)
    bool insertBlankAt(int at, int count, QSizeF size);
    bool importFrom(PdfDoc& src, const QList<int>& srcPages, int at);
    Q_INVOKABLE bool reversePages();                       // whole document, or the selection when >= 2 pages
    bool replaceSelection(PdfDoc& src, const QList<int>& srcPages);
    void ensureVisible(int page) { emit scrollToRequested(page); }

signals:
    void countChanged();
    void selectionChanged();
    void currentChanged();
    void thumbSizeChanged();
    void layoutChanged();
    void scrollToRequested(int page);
    void focusRequested();
    void pageActivated(int page);                          // double click / Enter
    void contextMenuRequested(double x, double y);         // viewport coordinates, QML shows the menu
    void filesDropped(const QStringList& files, int at);   // PDFs / pictures dropped from the file manager
    void done(const QString& text);                        // an operation finished (toast with Undo)
    void refused(const QString& text);                     // an operation was not allowed

private slots:
    void onDocChanged(const QList<int>& pages);
    void onSizes(quint64 epoch, const QList<QPair<int, QSizeF>>& sizes);

private:
    struct Item {
        QSizeF size;                 // page space (rotation applied); invalid until known
        quint64 token = 0;           // changes whenever the picture must be re-rendered
    };
    void requestSizes();
    void recomputeAspect();
    void applyOp(const std::function<void()>& op);
    void emitSel(const QSet<int>& before);
    void setSel(const QSet<int>& s);
    void removeRows(const QList<int>& rows);              // ascending
    void insertItems(int at, int count);
    void permute(const QVector<int>& newToOld, int from, int to);   // reorder rows [from, to] in place
    void touch(int page);
    quint64 newToken() { return ++m_tokenCounter; }

    PdfDoc* m_doc;
    int m_docId;
    QVector<Item> m_items;
    QSet<int> m_sel;
    int m_current = 0, m_anchor = 0;
    int m_thumb = 150;
    double m_aspect = 1.414;
    bool m_mixed = false;
    quint64 m_epoch = 1, m_tokenCounter = 0;
    std::shared_ptr<std::atomic<quint64>> m_wantEpoch;
    QThreadPool m_pool;
    int m_internal = 0;                  // >0 while an operation of ours runs: the changed() signal needs no rebuild
    bool m_pressWasSelected = false;
    QSet<int> m_rubberBase;
    QPointer<QQuickWindow> m_window;
    QPointer<ActionList> m_ctx;
};

} // namespace folio

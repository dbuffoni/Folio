// Bookmark (outline) editor model for the "Bookmarks" sidebar tab (FR-EDT-11, FR-EDT-27).
// A flat list (depth per row) over the core outline tree; every edit is one undo step through saveOutline().
#pragma once
#include "core/edit_outline.h"
#include "ui/documentpage.h"
#include <QAbstractListModel>

namespace folio::edit {

class BookmarkModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(int currentRow READ currentRow WRITE select NOTIFY currentChanged)
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    enum Role { TitleRole = Qt::UserRole + 1, DepthRole, PageRole, UriRole, TipRole };
    explicit BookmarkModel(DocumentPage* p);
    int rowCount(const QModelIndex& = {}) const override { return m_rows.size(); }
    QVariant data(const QModelIndex& idx, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int currentRow() const { return m_current; }
    int count() const { return countAll(m_nodes); }
    Path pathOf(int row) const { return row >= 0 && row < m_rows.size() ? m_rows[row] : Path(); }

    Q_INVOKABLE void select(int row);
    Q_INVOKABLE void activate(int row);                 // go to the bookmark's page
    Q_INVOKABLE void addAtCurrentPage();
    Q_INVOKABLE void renameCurrent();
    Q_INVOKABLE void deleteCurrent();
    Q_INVOKABLE void indent(bool in);
    Q_INVOKABLE void moveCurrent(int delta);
    /// Drag and drop: move the row `from` relative to the row `to` (zone 0 = before, 1 = as last child, 2 = after).
    Q_INVOKABLE bool dropMove(int from, int to, int zone);
    Q_INVOKABLE QString titleAt(int row) const;
    void reload();
signals:
    void currentChanged();
    void countChanged();
private:
    void save(const QString& label, const Path& select);
    void selectPath(const Path& p);
    void rebuild();
    void flatten(const QVector<BNode>& v, Path prefix);
    Path currentPath() const { return pathOf(m_current); }
    DocumentPage* m_page;
    QVector<BNode> m_nodes;
    QVector<Path> m_rows;
    QVector<const BNode*> m_ptr;   // parallel to m_rows, valid until the next rebuild
    int m_current = -1;
    bool m_saving = false;
};
} // namespace folio::edit

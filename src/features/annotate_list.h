// Annotations sidebar list: every annotation of the document (scanned incrementally), filterable, in sync with the selection.
#pragma once
#include "features/annotate_ctrl.h"
#include <QAbstractListModel>
#include <QTimer>
#include <QVariantList>

namespace folio::annot {

class AnnotListModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString typeFilter READ typeFilter WRITE setTypeFilter NOTIFY filtersChanged)
    Q_PROPERTY(QString authorFilter READ authorFilter WRITE setAuthorFilter NOTIFY filtersChanged)
    Q_PROPERTY(int pageFilter READ pageFilter WRITE setPageFilter NOTIFY filtersChanged)       // 0 = any (1-based)
    Q_PROPERTY(QVariantList types READ types CONSTANT)                                         // [{key,label}]
    Q_PROPERTY(QStringList authors READ authors NOTIFY authorsChanged)
    Q_PROPERTY(int pageCount READ pageCount NOTIFY statusChanged)
    Q_PROPERTY(int total READ totalCount NOTIFY statusChanged)
    Q_PROPERTY(int shown READ rowCount NOTIFY statusChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY statusChanged)
    Q_PROPERTY(int selectedCount READ selectedCount NOTIFY selectedChanged)
public:
    enum Role { PageRole = Qt::UserRole + 1, TypeRole, TypeKeyRole, IconRole, TextRole, AuthorRole, SelectedRole, ColorRole };
    explicit AnnotListModel(AnnotController* c);

    int rowCount(const QModelIndex& = {}) const override { return m_rows.size(); }
    QVariant data(const QModelIndex& idx, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString typeFilter() const { return m_type; }
    QString authorFilter() const { return m_author; }
    int pageFilter() const { return m_page; }
    void setTypeFilter(const QString& t) { if (t != m_type) { m_type = t; applyFilter(); } }
    void setAuthorFilter(const QString& a) { if (a != m_author) { m_author = a; applyFilter(); } }
    void setPageFilter(int p) { if (p != m_page) { m_page = p; applyFilter(); } }
    void setFilters(const QString& typeKey, const QString& author, int page) { m_type = typeKey; m_author = author; m_page = page; applyFilter(); }
    QVariantList types() const;
    QStringList authors() const { return m_authors; }
    int pageCount() const { return std::max(1, m_c->doc()->pageCount()); }
    int totalCount() const { return m_all.size(); }
    bool scanning() const { return m_scanning; }
    int selectedCount() const { return m_c->selection().size(); }
    void rescanNow();

    /// Row click: mods 0 = replace selection, 1 = toggle (Ctrl), 2 = extend (Shift). A single selection jumps to the annotation.
    Q_INVOKABLE void select(int row, int mods = 0);
    Q_INVOKABLE void activate(int row);
    Q_INVOKABLE void deleteSelected();
    Q_INVOKABLE void deleteListed();
    Q_INVOKABLE void selectAllListed();

signals:
    void filtersChanged();
    void authorsChanged();
    void statusChanged();
    void selectedChanged();

private:
    void scheduleScan();
    void scanStep();
    void applyFilter();
    Spec specAt(int row) const { return m_all.at(m_rows.at(row)); }
    AnnotController* m_c;
    QVector<Spec> m_all, m_acc;
    QVector<int> m_rows;                       // indices into m_all that pass the filters
    QStringList m_authors;
    QString m_type, m_author;
    int m_page = 0;
    QTimer m_scanTimer, m_debounce;
    int m_next = 0, m_anchor = -1;
    bool m_scanning = false;
};
} // namespace folio::annot

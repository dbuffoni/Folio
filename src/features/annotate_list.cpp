#include "features/annotate_list.h"
#include "features/annotate_inspector.h"
#include <QSet>

namespace folio::annot {

AnnotListModel::AnnotListModel(AnnotController* c) : QAbstractListModel(c), m_c(c) {
    connect(m_c, &AnnotController::annotationsChanged, this, [this] { scheduleScan(); });
    connect(m_c, &AnnotController::selectionChanged, this, [this] {
        if (!m_rows.isEmpty()) emit dataChanged(index(0), index(m_rows.size() - 1), {SelectedRole});
        emit selectedChanged();
    });
    m_debounce.setSingleShot(true); m_debounce.setInterval(150);
    connect(&m_debounce, &QTimer::timeout, this, [this] { m_next = 0; m_acc.clear(); m_scanning = true; m_scanTimer.start(0); });
    m_scanTimer.setSingleShot(true);
    connect(&m_scanTimer, &QTimer::timeout, this, &AnnotListModel::scanStep);
    scheduleScan();
}

QHash<int, QByteArray> AnnotListModel::roleNames() const {
    return {{PageRole, "page"}, {TypeRole, "type"}, {TypeKeyRole, "typeKey"}, {IconRole, "icon"}, {TextRole, "text"},
            {AuthorRole, "author"}, {SelectedRole, "selected"}, {ColorRole, "swatch"}};
}

QVariant AnnotListModel::data(const QModelIndex& idx, int role) const {
    if (!idx.isValid() || idx.row() >= m_rows.size()) return {};
    const Spec s = specAt(idx.row());
    switch (role) {
    case PageRole: return s.page + 1;
    case TypeRole: return typeLabel(s.type);
    case TypeKeyRole: return QString::fromLatin1(typeKey(s.type));
    case IconRole: return typeIcon(s.type);
    case TextRole: return (s.type == Type::Link ? (s.destPage >= 0 ? tr("Page %1").arg(s.destPage + 1) : s.uri) : s.contents).simplified();
    case AuthorRole: return s.author;
    case SelectedRole: return m_c->isSelected(refOf(s));
    case ColorRole: return s.type == Type::Link ? QColor() : s.color;
    }
    return {};
}

QVariantList AnnotListModel::types() const {
    QVariantList l;
    for (Type t : {Type::Highlight, Type::Underline, Type::StrikeOut, Type::Squiggly, Type::Text, Type::FreeText, Type::Square, Type::Circle, Type::Line, Type::PolyLine, Type::Ink, Type::Link})
        l << QVariantMap{{"key", QString::fromLatin1(typeKey(t))}, {"label", typeLabel(t)}};
    return l;
}

void AnnotListModel::scheduleScan() { m_scanning = true; emit statusChanged(); m_debounce.start(); }
void AnnotListModel::rescanNow() { m_debounce.stop(); m_next = 0; m_acc.clear(); m_scanning = true; while (m_scanning) scanStep(); }

void AnnotListModel::scanStep() {
    const int n = m_c->doc()->pageCount();
    int budget = 6;                                   // pages per tick keeps the GUI responsive on big documents
    while (m_next < n && budget--) { m_acc += m_c->specs(m_next); ++m_next; }
    if (m_next < n) { m_scanTimer.start(0); return; }
    m_all = m_acc; m_acc.clear(); m_scanning = false;
    QStringList authors;
    for (const Spec& s : m_all) if (!s.author.isEmpty() && !authors.contains(s.author)) authors << s.author;
    authors.sort();
    if (authors != m_authors) { m_authors = authors; emit authorsChanged(); }
    applyFilter();
}

void AnnotListModel::applyFilter() {
    beginResetModel();
    m_rows.clear();
    for (int i = 0; i < m_all.size(); ++i) {
        const Spec& s = m_all[i];
        if ((m_type.isEmpty() || QString::fromLatin1(typeKey(s.type)) == m_type) && (m_author.isEmpty() || s.author == m_author) && (m_page == 0 || s.page + 1 == m_page))
            m_rows << i;
    }
    endResetModel();
    m_anchor = -1;
    emit filtersChanged();
    emit statusChanged();
}

void AnnotListModel::activate(int row) {
    if (row < 0 || row >= m_rows.size()) return;
    const Spec s = specAt(row);
    m_c->view()->goToPage(s.page);
    Spec cur;
    if (m_c->find(refOf(s), &cur)) m_c->view()->ensureVisible(s.page, cur.rect);
}

void AnnotListModel::select(int row, int mods) {
    if (row < 0 || row >= m_rows.size()) return;
    QVector<Ref> sel;
    if (mods == 2 && m_anchor >= 0 && m_anchor < m_rows.size()) {
        for (int i = std::min(m_anchor, row); i <= std::max(m_anchor, row); ++i) sel << refOf(specAt(i));
    } else if (mods == 1) {
        sel = m_c->selection();
        const Ref r = refOf(specAt(row));
        if (sel.contains(r)) sel.removeAll(r); else sel << r;
        m_anchor = row;
    } else {
        sel << refOf(specAt(row));
        m_anchor = row;
    }
    if (sel.size() == 1) activate(row);
    m_c->setSelection(sel);
}

void AnnotListModel::deleteSelected() { m_c->deleteRefs(m_c->selection()); }

void AnnotListModel::deleteListed() {
    QVector<Ref> r;
    for (int i = 0; i < m_rows.size(); ++i) r << refOf(specAt(i));
    m_c->deleteRefs(r);
}

void AnnotListModel::selectAllListed() {
    QVector<Ref> r;
    for (int i = 0; i < m_rows.size(); ++i) r << refOf(specAt(i));
    m_c->setSelection(r);
}
} // namespace folio::annot

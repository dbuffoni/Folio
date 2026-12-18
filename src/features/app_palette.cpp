// Command palette (FR-APP-09): Ctrl+K opens qml/CommandPalette.qml; this feature registers the command ("app.palette")
// and provides the fuzzy-ranked, recent-first model the palette lists (context property `paletteModel`).
#include "core/view_fuzzy.h"
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include "ui/perf.h"
#include "ui/settings.h"
#include <QAction>
#include <QQmlContext>
#include <QQuickWindow>
#include <QSortFilterProxyModel>
#include <algorithm>

namespace folio {
namespace {
QString titleOf(const QString& text) {
    QString t = text;
    if (t.startsWith("Undo ")) t = QStringLiteral("Undo");       // dynamic labels carry the last step: keep the palette stable
    else if (t.startsWith("Redo ")) t = QStringLiteral("Redo");
    return t.trimmed();
}
QString categoryOf(const QString& id) {
    const QString p = id.section('.', 0, 0);
    return p.isEmpty() ? QString() : p.left(1).toUpper() + p.mid(1);
}
}

/// Source: MainWindow::commands. Filters by fuzzy match on "<title> <Category>" and ranks by score, enabled commands and
/// recently used ones first (settings palette/recent).
class PaletteModel : public QSortFilterProxyModel {
    Q_OBJECT
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
public:
    explicit PaletteModel(MainWindow* w) : QSortFilterProxyModel(w), m_win(w) {
        setSourceModel(w->commandsObj() ? qobject_cast<QAbstractItemModel*>(w->commandsObj()) : nullptr);
        setDynamicSortFilter(false);
        sort(0);
    }
    QString query() const { return m_query; }
    void setQuery(const QString& q) {
        if (q == m_query) return;
        m_query = q;
        invalidate();
        emit queryChanged();
    }
    Q_INVOKABLE void remember(QObject* action) {
        const QString id = action ? action->objectName() : QString();
        if (id.isEmpty()) return;
        QStringList recent = settings::store().value("palette/recent").toStringList();
        recent.removeAll(id); recent.prepend(id);
        while (recent.size() > 8) recent.removeLast();
        settings::store().setValue("palette/recent", recent);
    }
    /// Whether the command was used recently (the palette shows a "Recent" tag while the query is empty).
    Q_INVOKABLE bool isRecent(QObject* action) const {
        return action && settings::store().value("palette/recent").toStringList().contains(action->objectName());
    }
    /// Command ids in list order (tests).
    QStringList visibleIds() const {
        QStringList out;
        for (int i = 0; i < rowCount(); ++i) out << data(index(i, 0), ActionList::IdRole).toString();
        return out;
    }
    void refresh() { invalidate(); }
signals:
    void queryChanged();
protected:
    bool filterAcceptsRow(int row, const QModelIndex&) const override {
        const QModelIndex i = sourceModel()->index(row, 0);
        if (sourceModel()->data(i, ActionList::KindRole).toString() != "action") return false;
        const QString text = sourceModel()->data(i, ActionList::TextRole).toString();
        if (text.isEmpty()) return false;
        return view::fuzzyMatch(m_query, titleOf(text) + " " + categoryOf(sourceModel()->data(i, ActionList::IdRole).toString())).matched;
    }
    bool lessThan(const QModelIndex& l, const QModelIndex& r) const override {
        const int sl = score(l), sr = score(r);
        if (sl != sr) return sl > sr;
        return titleOf(sourceModel()->data(l, ActionList::TextRole).toString()).localeAwareCompare(titleOf(sourceModel()->data(r, ActionList::TextRole).toString())) < 0;
    }
private:
    int score(const QModelIndex& i) const {
        const QString id = sourceModel()->data(i, ActionList::IdRole).toString();
        const bool enabled = sourceModel()->data(i, ActionList::EnabledRole).toBool();
        if (m_query.isEmpty()) {
            const int ri = int(settings::store().value("palette/recent").toStringList().indexOf(id));
            return ri >= 0 ? 1000 - ri : (enabled ? 100 : 0);
        }
        const QString text = sourceModel()->data(i, ActionList::TextRole).toString();
        return view::fuzzyMatch(m_query, titleOf(text) + " " + categoryOf(id)).score + (enabled ? 30 : 0);
    }
    MainWindow* m_win;
    QString m_query;
};

class AppPalette : public Feature {
public:
    const char* id() const override { return "app-palette"; }
    void install(MainWindow& w) override {
        auto* model = new PaletteModel(&w);
        w.engine()->rootContext()->setContextProperty(QStringLiteral("paletteModel"), model);
        auto* a = w.addCommand("app.palette", QObject::tr("Command &palette…"), "command", QKeySequence(Qt::CTRL | Qt::Key_K), w.menu("view"), false);
        QObject::connect(a, &QAction::triggered, &w, [&w, model] {
            perf::LatencyMeter::instance().begin("key");
            model->refresh();
            if (!w.window()) return;
            if (QObject* p = w.window()->findChild<QObject*>(QStringLiteral("command-palette"))) QMetaObject::invokeMethod(p, "open");
        });
    }
};
FOLIO_FEATURE(AppPalette)
} // namespace folio
#include "app_palette.moc"

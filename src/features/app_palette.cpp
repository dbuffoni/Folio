#include "features/app_palette.h"
#include "core/view_fuzzy.h"
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include "ui/perf.h"
#include "ui/settings.h"
#include <QAction>
#include <QApplication>
#include <QHeaderView>
#include <QKeyEvent>
#include <QPointer>
#include <QLineEdit>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <algorithm>

namespace folio {
namespace {
QString titleOf(const QAction* a) {
    QString t = a->text();
    t.replace(QStringLiteral("&&"), QStringLiteral("\x01")).remove('&').replace(QChar(1), '&');
    if (t.startsWith("Undo ")) t = "Undo";       // dynamic labels carry the last step: keep the palette stable
    else if (t.startsWith("Redo ")) t = "Redo";
    return t.trimmed();
}
QString categoryOf(const QString& id) {
    const QString p = id.section('.', 0, 0);
    return p.isEmpty() ? QString() : p.left(1).toUpper() + p.mid(1);
}
}

CommandPalette::CommandPalette(MainWindow* w) : QDialog(w, Qt::Popup), m_win(w) {
    setObjectName("command-palette");
    setAttribute(Qt::WA_DeleteOnClose);
    auto* l = new QVBoxLayout(this);
    l->setContentsMargins(8, 8, 8, 8);
    m_input = new QLineEdit;
    m_input->setObjectName("palette-input");
    m_input->setPlaceholderText(tr("Type a command…"));
    m_input->setClearButtonEnabled(true);
    m_input->setAccessibleName(tr("Command palette"));
    m_input->installEventFilter(this);
    m_list = new QTreeWidget;
    m_list->setObjectName("palette-list");
    m_list->setColumnCount(3);
    m_list->setHeaderHidden(true);
    m_list->setRootIsDecorated(false);
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setUniformRowHeights(true);
    m_list->setFocusProxy(m_input);
    m_list->header()->setStretchLastSection(false);
    m_list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_list->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_list->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    l->addWidget(m_input); l->addWidget(m_list, 1);
    resize(std::min(560, w->width() - 40), std::min(380, w->height() - 60));
    connect(m_input, &QLineEdit::textChanged, this, &CommandPalette::refill);
    connect(m_list, &QTreeWidget::itemActivated, this, [this] { runCurrent(); });
    connect(m_list, &QTreeWidget::itemClicked, this, [this] { runCurrent(); });
    refill();
}

void CommandPalette::showEvent(QShowEvent* e) {
    QDialog::showEvent(e);
    const QWidget* p = parentWidget();
    move(p->mapToGlobal(QPoint((p->width() - width()) / 2, 60)));
    m_input->setFocus();
}

void CommandPalette::setQuery(const QString& q) { m_input->setText(q); }

void CommandPalette::refill() {
    struct Row { QAction* a; int score; QVector<int> pos; };
    QList<Row> rows;
    const QString q = m_input->text();
    const QStringList recent = settings::store().value("palette/recent").toStringList();
    for (QAction* a : m_win->allCommands()) {
        if (a->text().isEmpty() || a->isSeparator()) continue;
        const QString title = titleOf(a);
        auto r = view::fuzzyMatch(q, title + " " + categoryOf(a->data().toString()));
        if (!r.matched) continue;
        int score = r.score + (a->isEnabled() ? 30 : 0);
        if (q.isEmpty()) { int ri = int(recent.indexOf(a->data().toString())); score = ri >= 0 ? 1000 - ri : (a->isEnabled() ? 100 : 0); }
        rows.append({a, score, r.positions});
    }
    std::stable_sort(rows.begin(), rows.end(), [](const Row& x, const Row& y) { return x.score != y.score ? x.score > y.score : titleOf(x.a).localeAwareCompare(titleOf(y.a)) < 0; });
    m_list->setUpdatesEnabled(false);
    m_list->clear();
    for (const Row& r : rows) {
        auto* it = new QTreeWidgetItem(m_list);
        it->setText(0, titleOf(r.a));
        it->setText(1, categoryOf(r.a->data().toString()));
        it->setText(2, r.a->shortcut().toString(QKeySequence::NativeText));
        it->setIcon(0, r.a->icon());
        it->setData(0, Qt::UserRole, r.a->data().toString());
        it->setToolTip(0, r.a->toolTip());
        if (!r.a->isEnabled()) it->setFlags(it->flags() & ~Qt::ItemIsEnabled);
        it->setForeground(1, palette().color(QPalette::Disabled, QPalette::Text));
        it->setForeground(2, palette().color(QPalette::Disabled, QPalette::Text));
    }
    m_list->setUpdatesEnabled(true);
    for (int i = 0; i < m_list->topLevelItemCount(); ++i) if (m_list->topLevelItem(i)->flags() & Qt::ItemIsEnabled) { m_list->setCurrentItem(m_list->topLevelItem(i)); break; }
}

QStringList CommandPalette::visibleIds() const {
    QStringList out;
    for (int i = 0; i < m_list->topLevelItemCount(); ++i) out << m_list->topLevelItem(i)->data(0, Qt::UserRole).toString();
    return out;
}
QString CommandPalette::currentId() const { auto* it = m_list->currentItem(); return it ? it->data(0, Qt::UserRole).toString() : QString(); }

bool CommandPalette::runCurrent() {
    QAction* a = m_win->action(currentId());
    if (!a || !a->isEnabled()) return false;
    QStringList recent = settings::store().value("palette/recent").toStringList();
    recent.removeAll(currentId()); recent.prepend(currentId());
    while (recent.size() > 8) recent.removeLast();
    settings::store().setValue("palette/recent", recent);
    QPointer<MainWindow> w = m_win;
    close();
    QTimer::singleShot(0, a, [a] { a->trigger(); });      // after the popup is gone, so dialogs get the focus
    return true;
}

bool CommandPalette::eventFilter(QObject* o, QEvent* e) {
    if (o == m_input && e->type() == QEvent::KeyPress) {
        auto* k = static_cast<QKeyEvent*>(e);
        const int rows = m_list->topLevelItemCount();
        auto move = [&](int d) {
            int cur = m_list->indexOfTopLevelItem(m_list->currentItem());
            for (int i = cur + d; i >= 0 && i < rows; i += d) if (m_list->topLevelItem(i)->flags() & Qt::ItemIsEnabled) { m_list->setCurrentItem(m_list->topLevelItem(i)); break; }
        };
        switch (k->key()) {
        case Qt::Key_Down: move(1); return true;
        case Qt::Key_Up: move(-1); return true;
        case Qt::Key_PageDown: for (int i = 0; i < 8; ++i) move(1); return true;
        case Qt::Key_PageUp: for (int i = 0; i < 8; ++i) move(-1); return true;
        case Qt::Key_Return: case Qt::Key_Enter: runCurrent(); return true;
        case Qt::Key_Escape: close(); return true;
        default: break;
        }
    }
    return QDialog::eventFilter(o, e);
}

class AppPalette : public Feature {
public:
    const char* id() const override { return "app-palette"; }
    void install(MainWindow& w) override {
        auto* a = w.addCommand("view.palette", QObject::tr("Command &palette…"), "command", QKeySequence(Qt::CTRL | Qt::Key_K), w.menu("view"), false);
        QObject::connect(a, &QAction::triggered, &w, [&w] {
            perf::LatencyMeter::instance().begin("key");
            auto* p = new CommandPalette(&w);
            p->show();
        });
    }
};
FOLIO_FEATURE(AppPalette)
} // namespace folio

// Cross-cutting layout and accessibility checks on the real Qt Quick shell, offscreen. They must pass on the merged tree
// (every feature's commands and toolbars), so nothing here hard-codes the command list.
#include "quality_helpers.h"
#include "testpdf.h"
#include "uishots.h"
#include "ui/mainwindow.h"
#include "ui/qmlregister.h"
#include <QQuickItem>
#include <QSet>
#include <QtTest>
using namespace folio;

namespace {
const QSize kSizes[] = {{800, 600}, {1024, 700}, {1360, 860}, {1920, 1080}};
const struct { Mode m; const char* name; } kModes[] = {
    {Mode::View, "view"}, {Mode::Organise, "organise"}, {Mode::Annotate, "annotate"}, {Mode::FillSign, "fillsign"}, {Mode::Edit, "edit"}, {Mode::EditForm, "editform"}};

QString plain(QString s) { return ActionList::plainText(s).trimmed(); }

void collect(ActionList* l, QList<QAction*>& out, QSet<ActionList*>& seen) {
    if (!l || seen.contains(l)) return;
    seen.insert(l);
    for (int i = 0; i < l->rowCount(); ++i) {
        const QModelIndex ix = l->index(i);
        if (auto* sub = qobject_cast<ActionList*>(l->data(ix, ActionList::SubmenuRole).value<QObject*>())) { sub->prepare(); collect(sub, out, seen); }
        if (auto* a = qobject_cast<QAction*>(l->data(ix, ActionList::ActionRole).value<QObject*>())) out << a;
    }
}
// the right edge of every visible item under `root` must stay inside it
void checkNoOverflow(QQuickItem* root, QStringList& problems, const QString& what) {
    for (QQuickItem* c : root->findChildren<QQuickItem*>()) {
        if (!c->isVisible() || c->width() <= 0 || c->opacity() == 0) continue;
        const QRectF r = c->mapRectToItem(root, QRectF(0, 0, c->width(), c->height()));
        if (r.right() > root->width() + 1.5 && r.left() < root->width()) problems << QStringLiteral("%1: item at %2..%3 crosses the right edge %4").arg(what).arg(r.left()).arg(r.right()).arg(root->width());
    }
}
} // namespace

class TestQualityLayout : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { registerQmlTypes(); qputenv("FOLIO_DATA_DIR", qgetenv("FOLIO_DATA_DIR").isEmpty() ? QByteArray("/tmp/folio-quality-data") : qgetenv("FOLIO_DATA_DIR")); }

    // every mode paints at every reference size in both themes, and the toolbar never spills out of the window
    void screensAtAllSizes() {
        MainWindow w;
        w.show();
        const QString pdf = testpdf::writeTemp(testpdf::simple(4, 30), QStringLiteral("layout.pdf"));
        QVERIFY(w.openFile(pdf));
        QStringList problems;
        for (bool dark : {false, true}) {
            ThemeState::instance().setDark(dark);
            for (const auto& m : kModes) {
                w.setMode(m.m);
                for (const QSize& s : kSizes) {
                    const QImage img = uishots::shoot(w, s, 250);
                    QVERIFY2(uishots::looksPainted(img), qPrintable(QStringLiteral("%1 at %2x%3 did not paint").arg(m.name).arg(s.width()).arg(s.height())));
                    if (QQuickItem* tb = uitest::find(w, QStringLiteral("toolbar"))) checkNoOverflow(tb, problems, QStringLiteral("%1 toolbar %2px").arg(m.name).arg(s.width()));
                }
            }
        }
        ThemeState::instance().setDark(false);
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    // a click on the page gives the canvas keyboard focus, and PageDown then scrolls it
    void keyboardFocusReachesCanvas() {
        MainWindow w;
        w.show();
        auto* p = w.openFile(testpdf::writeTemp(testpdf::simple(8, 40), QStringLiteral("focus.pdf")));
        QVERIFY(p);
        uishots::shoot(w, QSize(1100, 800));
        DocView* v = p->view();
        QTest::mouseClick(w.window(), Qt::LeftButton, {}, v->mapToScene(QPointF(v->width() / 2, v->height() / 2)).toPoint());
        QTRY_VERIFY(v->hasActiveFocus());
        const double y0 = v->scrollY();
        QTest::keyClick(w.window(), Qt::Key_PageDown);
        QTRY_VERIFY(v->scrollY() > y0);
    }

    void commandsHaveTextAndIds() {
        MainWindow w;
        const QList<QAction*> cmds = w.allCommands();
        QVERIFY2(cmds.size() >= 30, "suspiciously few commands registered");
        QStringList problems;
        for (QAction* a : cmds) {
            const QString id = a->data().toString();
            if (id.isEmpty()) problems << QStringLiteral("action without id: ") + a->text();
            if (plain(a->text()).isEmpty()) problems << id + QStringLiteral(": empty text");
            if (a->objectName() != id) problems << id + QStringLiteral(": objectName differs");
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    // no two commands answer to the same shortcut
    void noShortcutConflicts() {
        MainWindow w;
        QList<QAction*> all;
        QSet<ActionList*> seen;
        collect(qobject_cast<ActionList*>(w.commandsObj()), all, seen);
        QMap<QString, QStringList> byKey;
        QSet<QAction*> done;
        for (QAction* a : all) {
            if (done.contains(a)) continue;
            done.insert(a);
            for (const QKeySequence& ks : a->shortcuts())
                if (!ks.isEmpty()) byKey[ks.toString(QKeySequence::PortableText)] << (a->data().toString().isEmpty() ? a->text() : a->data().toString());
        }
        QStringList conflicts;
        for (auto it = byKey.begin(); it != byKey.end(); ++it)
            if (it.value().size() > 1) conflicts << QStringLiteral("%1: %2").arg(it.key(), it.value().join(", "));
        QVERIFY2(conflicts.isEmpty(), qPrintable(QStringLiteral("shortcut conflicts:\n") + conflicts.join('\n')));
    }

    void commandIdsAreUnique() {
        MainWindow w;
        QSet<QString> ids;
        for (QAction* a : w.allCommands()) {
            const QString id = a->data().toString();
            QVERIFY2(!ids.contains(id), qPrintable(QStringLiteral("duplicate id ") + id));
            ids.insert(id);
            QCOMPARE(w.action(id), a);
        }
        // every menu entry (any depth) has text
        QList<QAction*> menuActions;
        QSet<ActionList*> seen;
        for (const QString& m : w.menuIds()) collect(w.menu(m), menuActions, seen);
        QVERIFY(menuActions.size() > 20);
        for (QAction* a : menuActions) QVERIFY2(!plain(a->text()).isEmpty(), "menu action without text");
    }

    // toolbar buttons: an icon (Lucide name) and a label, so they are usable by text and by icon
    void toolbarActionsHaveIconsAndLabels() {
        MainWindow w;
        QStringList problems;
        for (int m = 0; m < 5; ++m) {
            auto* tb = qobject_cast<ActionList*>(w.toolbarFor(m));
            QList<QAction*> acts = tb->actions();      // top level only: submenu entries are text rows
            for (QAction* a : acts) {
                if (a->property("iconName").toString().isEmpty()) problems << QStringLiteral("%1 (%2): no icon").arg(a->text(), w.modeName(m));
                if (ActionList::toolbarText(a).isEmpty()) problems << QStringLiteral("%1: no label").arg(a->objectName());
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    // the smallest supported window still shows the whole chrome and the page
    void minimumSizeIsUsable() {
        MainWindow w;
        w.show();
        QVERIFY(w.openFile(testpdf::writeTemp(testpdf::simple(3, 20), QStringLiteral("min.pdf"))));
        QCOMPARE(w.window()->minimumWidth(), 640);
        for (const auto& m : kModes) {
            w.setMode(m.m);
            const QImage img = uishots::shoot(w, QSize(640, 420), 200);
            QVERIFY2(uishots::looksPainted(img), m.name);
            QStringList problems;
            if (QQuickItem* tb = uitest::find(w, QStringLiteral("toolbar"))) checkNoOverflow(tb, problems, QString::fromLatin1(m.name));
            QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
        }
    }
};
QTEST_MAIN(TestQualityLayout)
#include "test_quality_layout.moc"

// Cross-cutting layout and accessibility checks on the real MainWindow, offscreen. They must pass on the merged tree
// (every feature's commands and toolbars), so nothing here hard-codes the command list.
#include "quality_helpers.h"
#include "testpdf.h"
#include "ui/mainwindow.h"
#include <QAccessible>
#include <QAbstractButton>
#include <QMenuBar>
#include <QPushButton>
#include <QScrollBar>
#include <QSet>
#include <QToolButton>
#include <QtTest>
using namespace folio;

namespace {
const QSize kSizes[] = {{800, 600}, {1024, 700}, {1360, 860}, {1920, 1080}};
const struct { Mode m; const char* name; } kModes[] = {
    {Mode::View, "view"}, {Mode::Organise, "organise"}, {Mode::Annotate, "annotate"}, {Mode::FillSign, "fillsign"}, {Mode::Edit, "edit"}};

QString plain(QString s) { return s.remove(QLatin1Char('&')).trimmed(); }

QString accessibleNameOf(QWidget* w) {
    QString n = w->accessibleName();
    if (n.isEmpty()) if (auto* ai = QAccessible::queryAccessibleInterface(w)) n = ai->text(QAccessible::Name);
    return n.trimmed();
}
bool overflows(QToolBar* tb) {
    if (!tb || !tb->isVisibleTo(tb->window())) return false;
    for (auto* b : tb->findChildren<QToolButton*>(QStringLiteral("qt_toolbar_ext_button")))
        if (b->isVisible()) return true;
    return false;
}
void settle(DocumentPage* p) {
    QTest::qWait(500);
    for (int i = 0; i < 100 && p->view()->pendingTiles() > 0; ++i) QTest::qWait(20);
}
// every action reachable from a menu (recursively), without separators
void collectMenuActions(QMenu* m, QList<QAction*>& out) {
    for (QAction* a : m->actions()) {
        if (a->isSeparator()) continue;
        if (a->menu()) { out << a; collectMenuActions(a->menu(), out); }
        else out << a;
    }
}
} // namespace

class TestQualityLayout : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { qputenv("FOLIO_DATA_DIR", qgetenv("FOLIO_DATA_DIR").isEmpty() ? QByteArray("/tmp/folio-quality-data") : qgetenv("FOLIO_DATA_DIR")); }

    // FR-GUI: screenshots of Home and every mode at four window sizes; toolbars must fit from 1024 px wide
    void screensAtAllSizes_data() {
        QTest::addColumn<QSize>("size");
        for (const QSize& s : kSizes) QTest::newRow(qPrintable(QStringLiteral("%1x%2").arg(s.width()).arg(s.height()))) << s;
    }
    void screensAtAllSizes() {
        QFETCH(QSize, size);
        const QString tag = QStringLiteral("%1x%2").arg(size.width()).arg(size.height());
        MainWindow w;
        w.resize(size);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QTest::qWait(80);
        QCOMPARE(w.size(), size);
        const QImage home = quality::shot(&w, QStringLiteral("home-") + tag);
        QVERIFY(!home.isNull() && home.width() >= size.width());

        auto* p = w.openFile(testpdf::writeTemp(testpdf::simple(8, 25), QStringLiteral("quality-%1.pdf").arg(tag)), true);
        QVERIFY(p);
        for (const auto& md : kModes) {
            w.setMode(md.m);
            settle(p);
            const QImage img = quality::shot(&w, QStringLiteral("doc-%1-%2").arg(md.name, tag));
            QVERIFY(!img.isNull());
            if (size.width() >= 1024) {
                QVERIFY2(!overflows(w.modeBar()), qPrintable(QStringLiteral("mode bar overflows at %1 in mode %2").arg(tag, md.name)));
                QVERIFY2(!overflows(w.toolbar(md.m)), qPrintable(QStringLiteral("toolbar of mode %1 overflows at %2").arg(md.name, tag)));
            }
            // the canvas must keep a usable size next to the sidebar/inspector
            QVERIFY2(p->view()->viewport()->width() >= size.width() / 3, qPrintable(QStringLiteral("canvas too narrow in mode %1 at %2: %3 px").arg(md.name, tag).arg(p->view()->viewport()->width())));
            QVERIFY(p->view()->viewport()->height() >= size.height() / 3);
        }
        w.setMode(Mode::View);
        w.closeDocument(p, false);
    }

    // keyboard path: Tab from the window reaches the document canvas; the canvas then handles navigation keys
    void keyboardFocusReachesCanvas() {
        MainWindow w;
        w.resize(1280, 800);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        w.activateWindow();
        auto* p = w.openFile(testpdf::writeTemp(testpdf::simple(6, 10), QStringLiteral("quality-focus.pdf")), true);
        QVERIFY(p);
        settle(p);
        DocView* v = p->view();
        bool reached = false;
        for (int i = 0; i < 80 && !reached; ++i) {
            QTest::keyClick(&w, Qt::Key_Tab);
            reached = QApplication::focusWidget() == v || (QApplication::focusWidget() && v->isAncestorOf(QApplication::focusWidget()));
        }
        QVERIFY2(reached, qPrintable(QStringLiteral("focus never reached the canvas; focus widget: %1").arg(QApplication::focusWidget() ? QApplication::focusWidget()->metaObject()->className() : "none")));
        // the canvas answers keys (page down moves the view)
        const int before = v->verticalScrollBar()->value();
        QTest::keyClick(v, Qt::Key_PageDown);
        QTRY_VERIFY(v->verticalScrollBar()->value() > before);
        // and a click always gives it focus
        QWidget* other = &w;
        other->setFocus();
        QTest::mouseClick(v->viewport(), Qt::LeftButton, {}, QPoint(20, 20));
        QVERIFY(QApplication::focusWidget() == v);
        w.closeDocument(p, false);
    }

    // every registered command has text and an icon-independent label; commands with a shortcut show it in the tooltip
    void commandsHaveTextAndTooltip() {
        MainWindow w;
        const QList<QAction*> cmds = w.allCommands();
        QVERIFY2(cmds.size() >= 8, "suspiciously few commands registered");
        QStringList problems;
        for (QAction* a : cmds) {
            const QString id = a->data().toString();
            if (id.isEmpty()) problems << QStringLiteral("action without id: ") + a->text();
            if (plain(a->text()).isEmpty()) problems << id + QStringLiteral(": empty text");
            for (const QKeySequence& ks : a->shortcuts()) {
                if (ks.isEmpty()) continue;
                const QString native = ks.toString(QKeySequence::NativeText);
                if (!a->toolTip().contains(native) && !a->toolTip().contains(ks.toString(QKeySequence::PortableText)))
                    problems << QStringLiteral("%1: tooltip \"%2\" lacks shortcut %3").arg(id, a->toolTip(), native);
                break; // the primary shortcut is the one shown
            }
            if (a->toolTip().trimmed().isEmpty()) problems << id + QStringLiteral(": empty tooltip");
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    // no two commands (or menu actions) answer to the same shortcut
    void noShortcutConflicts() {
        MainWindow w;
        QList<QAction*> all = w.allCommands();
        for (const QString& m : {QStringLiteral("file"), QStringLiteral("edit"), QStringLiteral("view"), QStringLiteral("tools"), QStringLiteral("help")})
            if (QMenu* menu = w.menu(m)) collectMenuActions(menu, all);
        QMap<QString, QStringList> byKey;
        QSet<QAction*> seen;
        for (QAction* a : all) {
            if (seen.contains(a)) continue;
            seen.insert(a);
            if (a->shortcutContext() == Qt::WidgetShortcut) continue;
            for (const QKeySequence& ks : a->shortcuts())
                if (!ks.isEmpty()) byKey[ks.toString(QKeySequence::PortableText)] << (a->data().toString().isEmpty() ? a->text() : a->data().toString());
        }
        QStringList conflicts;
        for (auto it = byKey.begin(); it != byKey.end(); ++it)
            if (it.value().size() > 1) conflicts << QStringLiteral("%1: %2").arg(it.key(), it.value().join(", "));
        QVERIFY2(conflicts.isEmpty(), qPrintable(QStringLiteral("shortcut conflicts:\n") + conflicts.join('\n')));
    }

    // every command is reachable from the command palette registry and has a unique id
    void commandIdsAreUnique() {
        MainWindow w;
        QSet<QString> ids;
        for (QAction* a : w.allCommands()) {
            const QString id = a->data().toString();
            QVERIFY2(!ids.contains(id), qPrintable(QStringLiteral("duplicate id ") + id));
            ids.insert(id);
            QCOMPARE(w.action(id), a);
        }
        // menu entries all have text
        QList<QAction*> menuActions;
        for (const QString& m : {QStringLiteral("file"), QStringLiteral("edit"), QStringLiteral("view"), QStringLiteral("tools"), QStringLiteral("help")})
            if (QMenu* menu = w.menu(m)) collectMenuActions(menu, menuActions);
        for (QAction* a : menuActions) QVERIFY2(!plain(a->text()).isEmpty(), "menu action without text");
    }

    // screen readers: every button has a name (text, accessible name, or the tool tip of its action)
    void buttonsHaveAccessibleNames() {
        MainWindow w;
        w.resize(1280, 800);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto* p = w.openFile(testpdf::writeTemp(testpdf::simple(3, 5), QStringLiteral("quality-a11y.pdf")), true);
        QVERIFY(p);
        QStringList unnamed;
        for (const Mode m : {Mode::View, Mode::Organise, Mode::Annotate, Mode::FillSign, Mode::Edit}) {
            w.setMode(m);
            settle(p);
            const auto buttons = w.findChildren<QAbstractButton*>();
            for (QAbstractButton* b : buttons) {
                if (!qobject_cast<QToolButton*>(b) && !qobject_cast<QPushButton*>(b)) continue;
                const QString cls = b->metaObject()->className();
                const QString on = b->objectName();
                // Qt-internal helpers: toolbar extension, tab scroll arrows, line-edit clear/icon buttons
                if (on == QLatin1String("qt_toolbar_ext_button") || on.startsWith(QLatin1String("qt_")) || cls == QLatin1String("QTabBarScrollButton") || cls == QLatin1String("QLineEditIconButton")) continue;
                if (qobject_cast<QToolButton*>(b) && qobject_cast<QTabBar*>(b->parentWidget())) continue;
                QString name = plain(b->text());
                if (name.isEmpty()) name = accessibleNameOf(b);
                if (name.isEmpty() && qobject_cast<QToolButton*>(b) && qobject_cast<QToolButton*>(b)->defaultAction()) name = plain(qobject_cast<QToolButton*>(b)->defaultAction()->text());
                if (name.isEmpty()) unnamed << QStringLiteral("%1 \"%2\" (parent %3, mode %4)").arg(cls, on, b->parentWidget() ? b->parentWidget()->metaObject()->className() : "-").arg(int(m));
            }
        }
        unnamed.removeDuplicates();
        QVERIFY2(unnamed.isEmpty(), qPrintable(QStringLiteral("buttons without accessible name:\n") + unnamed.join('\n')));
        w.closeDocument(p, false);
    }

    // the overflow detector itself must not be vacuous: a deliberately overfull toolbar is reported
    void overflowDetectorWorks() {
        QMainWindow mw;
        auto* tb = mw.addToolBar(QStringLiteral("t"));
        for (int i = 0; i < 40; ++i) tb->addAction(QStringLiteral("Action number %1").arg(i));
        mw.resize(500, 200);
        mw.show();
        QVERIFY(QTest::qWaitForWindowExposed(&mw));
        QTest::qWait(50);
        QVERIFY(overflows(tb));
        mw.resize(1900, 200);
        QTest::qWait(50);
        QVERIFY(overflows(tb));   // 40 labelled actions still do not fit in 1900 px
        tb->clear();
        tb->addAction(QStringLiteral("One"));
        QTest::qWait(50);
        QVERIFY(!overflows(tb));
    }

    // the window keeps its minimum size contract
    void minimumSizeIsUsable() {
        MainWindow w;
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        w.resize(100, 100);
        QTest::qWait(30);
        QVERIFY(w.width() <= 800 && w.height() <= 600);
        QVERIFY(w.minimumSize().width() <= 800 && w.minimumSize().height() <= 600);
    }
};
QTEST_MAIN(TestQualityLayout)
#include "test_quality_layout.moc"

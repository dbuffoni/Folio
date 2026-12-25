#include "testpdf.h"
#include "ui/mainwindow.h"
#include "ui/perf.h"
#include "ui/qmlregister.h"
#include <QQuickItem>
#include <QQuickWindow>
#include <QDirIterator>
#include <QtTest>
#include <functional>
using namespace folio;

static QStringList g_qmlWarnings;
static QtMessageHandler g_prevHandler = nullptr;
static void collectQmlWarnings(QtMsgType t, const QMessageLogContext& c, const QString& m) {
    if (t == QtWarningMsg || t == QtCriticalMsg) {
        const QString cat = QString::fromUtf8(c.category);
        if (m.contains("qrc:/") || m.contains("QML ") || m.contains("TypeError") || m.contains("ReferenceError") || cat.startsWith("qt.qml"))
            g_qmlWarnings << m;
    }
    if (g_prevHandler) g_prevHandler(t, c, m);
}

class TestShell : public QObject {
    Q_OBJECT
    static void spin(int ms) { QTest::qWait(ms); }
private slots:
    void initTestCase() { registerQmlTypes(); }
    // The QML must load and run without warnings: every sidebar tab, every mode, then closing the tab.
    void noQmlWarnings() {
        g_qmlWarnings.clear();
        g_prevHandler = qInstallMessageHandler(collectQmlWarnings);
        {
            MainWindow w; w.resize(1200, 800); w.show();
            QVERIFY(QTest::qWaitForWindowExposed(w.window()));
            auto* p = w.openFile(testpdf::writeTemp(testpdf::simple(3), "w.pdf"));
            QVERIFY(p);
            spin(300);
            for (const auto& t : p->sidebarTabs()) {
                p->showSidebarTab(t.toMap().value("id").toString());
                spin(60);
            }
            for (Mode m : {Mode::Organise, Mode::Annotate, Mode::FillSign, Mode::Edit, Mode::EditForm, Mode::View}) {
                p->setMode(m);
                spin(150);
            }
            w.closeDocument(p, false);
            spin(100);
        }
        qInstallMessageHandler(g_prevHandler);
        QVERIFY2(g_qmlWarnings.isEmpty(), qPrintable(g_qmlWarnings.join("\n")));
    }
    // Every menu and sub-menu opens without QML warnings (regression: sub-menus received `true` as their model).
    void everyMenuOpensWithoutWarnings() {
        g_qmlWarnings.clear();
        g_prevHandler = qInstallMessageHandler(collectQmlWarnings);
        int opened = 0;
        {
            MainWindow w; w.resize(1100, 620); w.show();
            QVERIFY(QTest::qWaitForWindowExposed(w.window()));
            QVERIFY(w.openFile(testpdf::writeTemp(testpdf::simple(2), "m.pdf")));
            spin(200);
            auto* root = w.window()->findChild<QObject*>("app-menu");
            QVERIFY(root);
            QMetaObject::invokeMethod(root, "popupXY", Q_ARG(QVariant, 20), Q_ARG(QVariant, 20), Q_ARG(QVariant, QVariant::fromValue<QObject*>(w.window()->contentItem())));
            spin(150);
            auto checkGeometry = [&]() {
            // geometry: every open menu stays inside the window and a sub-menu never covers its parent
            const QRectF win(0, 0, w.window()->width(), w.window()->height());
            QList<QPair<QObject*, QRectF>> open;
            QList<QObject*> menus{root};
            std::function<void(QQuickItem*)> find = [&](QQuickItem* it) {
                for (auto* k : it->childItems()) {
                    if (QString(k->metaObject()->className()) == "QQuickLoader") {
                        auto* m = k->property("item").value<QObject*>();
                        if (m && QString(m->metaObject()->className()).startsWith("ActionMenu")) menus << m;
                    }
                    find(k);
                }
            };
            find(w.window()->contentItem());
            for (auto* o : menus) {
                if (!o->property("visible").toBool()) continue;
                auto* ci = o->property("contentItem").value<QQuickItem*>();
                if (!ci) continue;
                const QRectF r = ci->mapRectToScene(ci->boundingRect());
                open << qMakePair(o, r);
                QVERIFY2(win.adjusted(-1, -1, 1, 1).contains(r), qPrintable(QString("menu outside window: %1x%2 at %3,%4").arg(r.width()).arg(r.height()).arg(r.x()).arg(r.y())));
            }
            QVERIFY(open.size() >= 2);
            for (int i = 0; i < open.size(); ++i)
                for (int j = 0; j < open.size(); ++j) {
                    if (i == j) continue;
                    if (open[j].first->property("parentMenu").value<QObject*>() != open[i].first) continue;   // j is a sub-menu of i
                    const QRectF x = open[i].second.intersected(open[j].second);
                    QVERIFY2(x.width() < 12 || x.height() <= 0, qPrintable(QString("a sub-menu covers its parent by %1px").arg(x.width())));
                }
            };
            // open every row that has a sub-menu, level by level (rows are MenuRow items with submenu == true)
            std::function<void(QQuickItem*, int)> walk = [&](QQuickItem* it, int depth) {
                const auto kids = it->childItems();
                for (auto* k : kids) {
                    if (k->property("submenu").toBool() && k->property("enabled").toBool() && depth < 3) {
                        QMetaObject::invokeMethod(k, "activated");
                        ++opened;
                        spin(120);
                        checkGeometry();
                        if (QTest::currentTestFailed()) return;
                        w.window()->grabWindow().save(QDir::tempPath() + QString("/folio-menu-%1.png").arg(opened));
                    }
                    walk(k, depth);
                }
            };
            for (int pass = 0; pass < 3; ++pass) walk(w.window()->contentItem(), pass);
            if (QTest::currentTestFailed()) return;
            QVERIFY2(opened >= 5, "File, Edit, View, Tools and Help must all open");
            w.window()->grabWindow().save(QDir::tempPath() + "/folio-menus.png");
            QMetaObject::invokeMethod(root, "close");
            spin(100);
        }
        qInstallMessageHandler(g_prevHandler);
        QVERIFY2(g_qmlWarnings.isEmpty(), qPrintable(g_qmlWarnings.join("\n")));
    }
    // Keyboard path (CLAUDE.md): F10 opens the menu, Down selects, Right opens a sub-menu, Enter runs, Left goes back.
    void menusWorkFromTheKeyboard() {
        g_qmlWarnings.clear();
        g_prevHandler = qInstallMessageHandler(collectQmlWarnings);
        {
            MainWindow w; w.resize(1100, 700); w.show();
            QVERIFY(QTest::qWaitForWindowExposed(w.window()));
            QVERIFY(w.openFile(testpdf::writeTemp(testpdf::simple(3), "k.pdf")));
            spin(200);
            auto* root = w.window()->findChild<QObject*>("app-menu");
            QVERIFY(root);
            QTest::keyClick(w.window(), Qt::Key_F10);
            QTRY_VERIFY_WITH_TIMEOUT(root->property("visible").toBool(), 1000);
            QCOMPARE(root->property("cur").toInt(), 0);                        // File is selected
            QTest::keyClick(w.window(), Qt::Key_Down);
            QCOMPARE(root->property("cur").toInt(), 1);                        // Edit
            QTest::keyClick(w.window(), Qt::Key_Up);
            QTest::keyClick(w.window(), Qt::Key_Right);                        // opens File
            spin(150);
            auto* file = root->property("activeSub").value<QObject*>();
            QVERIFY(file && file->property("visible").toBool());
            QCOMPARE(file->property("cur").toInt(), 0);                        // its first entry is selected
            QTest::keyClick(w.window(), Qt::Key_Down);
            QCOMPARE(file->property("cur").toInt(), 1);
            QTest::keyClick(w.window(), Qt::Key_Left);                         // back to the main menu
            spin(150);
            QVERIFY(!file->property("visible").toBool());
            QVERIFY(root->property("visible").toBool());
            QTest::keyClick(w.window(), Qt::Key_Escape);
            spin(100);
        }
        qInstallMessageHandler(g_prevHandler);
        QVERIFY2(g_qmlWarnings.isEmpty(), qPrintable(g_qmlWarnings.join("\n")));
    }
    // Layout rule (Daniele, 2026-12-19): groups of labelled buttons are laid out in rows/grids of fixed shape, never in a Flow,
    // because a Flow wraps them at arbitrary points ("Delete" alone on a second line). Swatches, tags and tiles may still wrap.
    void buttonGroupsDoNotWrap() {
        QStringList bad;
        QDirIterator it(":/qt/qml/Folio/Ui", {"*.qml"}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            QFile f(path); QVERIFY(f.open(QIODevice::ReadOnly));
            const QStringList lines = QString::fromUtf8(f.readAll()).split('\n');
            for (int i = 0; i < lines.size(); ++i) {
                if (!lines[i].trimmed().startsWith("Flow {")) continue;
                for (int j = i + 1; j < qMin(i + 10, lines.size()); ++j)
                    if (lines[j].contains("FButton {") && lines[j].contains("text: qsTr(") && !lines[j].contains("showText: false")) { bad << path + ":" + QString::number(i + 1); break; }
            }
        }
        QVERIFY2(bad.isEmpty(), qPrintable("Flow with labelled buttons (use RowLayout/GridLayout): " + bad.join(", ")));
    }
    void opensAndRenders() {
        MainWindow w; w.show();
        QVERIFY(QTest::qWaitForWindowExposed(w.window()));
        QString path = testpdf::writeTemp(testpdf::simple(5), "a.pdf");
        auto* p = w.openFile(path);
        QVERIFY(p);
        QCOMPARE(w.current(), p);
        spin(400);
        QTRY_VERIFY_WITH_TIMEOUT(p->view()->pendingTiles() == 0, 5000);
        QImage shot = w.window()->grabWindow();
        QVERIFY(shot.width() > 600);
        shot.save(QDir::tempPath() + "/folio-shell.png");
        // Home tab + one doc tab
        QCOMPARE(w.pages().size(), 1);
        w.closeDocument(p, false);
        QCOMPARE(w.pages().size(), 0);
    }
    void zoomAndPageNav() {
        MainWindow w; w.show();
        auto* p = w.openFile(testpdf::writeTemp(testpdf::simple(10), "b.pdf"));
        QVERIFY(p);
        DocView* v = p->view();
        v->setZoom(1.0);
        QVERIFY(qAbs(v->zoom() - 1.0) < 1e-6);
        v->goToPage(7);
        QTRY_COMPARE(v->currentPage(), 7);
        v->setFitMode(DocView::FitMode::Page);
        v->goToPage(3);
        QTRY_COMPARE(v->currentPage(), 3);
        v->setLayout(DocView::Layout::TwoPage);
        v->setLayout(DocView::Layout::Single);
        v->setLayout(DocView::Layout::Continuous);
        QVERIFY(v->pageCount() == 10);
    }
    void scrollLatency() {
        perf::LatencyMeter::instance().reset();
        MainWindow w; w.resize(1200, 900); w.show();
        QVERIFY(QTest::qWaitForWindowExposed(w.window()));
        auto* p = w.openFile(testpdf::writeTemp(testpdf::simple(300, 30), "c.pdf"));
        QVERIFY(p);
        DocView* v = p->view();
        QTRY_VERIFY_WITH_TIMEOUT(v->pendingTiles() == 0, 8000);
        perf::LatencyMeter::instance().reset();
        for (int i = 0; i < 120; ++i) {
            v->setScrollY(v->scrollY() + 150);
            QCoreApplication::processEvents();
            QTest::qWait(8);
        }
        const auto st = perf::LatencyMeter::instance().stats("scroll");
        qInfo().noquote() << perf::LatencyMeter::instance().report();
        QVERIFY(st.count > 20);
        QVERIFY2(st.p95 < 60.0, qPrintable(QString("scroll p95 %1 ms").arg(st.p95)));
        QTRY_VERIFY_WITH_TIMEOUT(v->pendingTiles() == 0, 8000);
        QVERIFY(v->currentPage() > 5);
    }
    void editMarksDirtyAndUndo() {
        MainWindow w; w.show();
        auto* p = w.openFile(testpdf::writeTemp(testpdf::simple(4), "d.pdf"));
        QVERIFY(p);
        p->doc()->deletePages({0});
        QVERIFY(p->doc()->isDirty());
        QVERIFY(p->dirty());
        QCOMPARE(p->view()->pageCount(), 3);
        w.action("edit.undo")->trigger();
        QCOMPARE(p->view()->pageCount(), 4);
        QVERIFY(!p->doc()->isDirty());
        w.closeDocument(p, false);
    }
};
QTEST_MAIN(TestShell)
#include "test_shell.moc"

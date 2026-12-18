#include "testpdf.h"
#include "ui/mainwindow.h"
#include "ui/perf.h"
#include "ui/qmlregister.h"
#include <QQuickWindow>
#include <QtTest>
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
            for (Mode m : {Mode::Organise, Mode::Annotate, Mode::FillSign, Mode::Edit, Mode::View}) {
                p->setMode(m);
                spin(150);
            }
            w.closeDocument(p, false);
            spin(100);
        }
        qInstallMessageHandler(g_prevHandler);
        QVERIFY2(g_qmlWarnings.isEmpty(), qPrintable(g_qmlWarnings.join("\n")));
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

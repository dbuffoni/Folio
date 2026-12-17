#include "testpdf.h"
#include "ui/mainwindow.h"
#include "ui/perf.h"
#include <QScrollBar>
#include <QtTest>
using namespace folio;

class TestShell : public QObject {
    Q_OBJECT
    static void spin(int ms) { QTest::qWait(ms); }
private slots:
    void opensAndRenders() {
        MainWindow w; w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QString path = testpdf::writeTemp(testpdf::simple(5), "a.pdf");
        auto* p = w.openFile(path);
        QVERIFY(p);
        QCOMPARE(w.current(), p);
        spin(400);
        QTRY_VERIFY_WITH_TIMEOUT(p->view()->pendingTiles() == 0, 5000);
        QImage shot = w.grab().toImage();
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
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto* p = w.openFile(testpdf::writeTemp(testpdf::simple(300, 30), "c.pdf"));
        QVERIFY(p);
        DocView* v = p->view();
        QTRY_VERIFY_WITH_TIMEOUT(v->pendingTiles() == 0, 8000);
        perf::LatencyMeter::instance().reset();
        auto* sb = v->verticalScrollBar();
        for (int i = 0; i < 120; ++i) {
            sb->setValue(sb->value() + 150);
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
        QVERIFY(p->title().contains(QChar(0x25CF)));
        QCOMPARE(p->view()->pageCount(), 3);
        w.action("edit.undo")->trigger();
        QCOMPARE(p->view()->pageCount(), 4);
        QVERIFY(!p->doc()->isDirty());
        w.closeDocument(p, false);
    }
};
QTEST_MAIN(TestShell)
#include "test_shell.moc"

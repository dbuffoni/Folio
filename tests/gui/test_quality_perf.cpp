// Responsiveness budgets on a large document (600 pages), offscreen. Budgets are the product contract of the port:
// open fast, never stall on input, bounded memory. Scale them on slow machines with FOLIO_PERF_SCALE.
#include "quality_helpers.h"
#include "testpdf.h"
#include "ui/mainwindow.h"
#include "ui/perf.h"
#include <QElapsedTimer>
#include <QPaintEvent>
#include <QScrollBar>
#include <QWheelEvent>
#include <QtTest>
using namespace folio;

namespace {
// counts paint events of the canvas viewport
struct PaintCounter : QObject {
    int paints = 0;
    qint64 firstPaintNs = -1;
    QElapsedTimer clock;
    bool eventFilter(QObject*, QEvent* e) override {
        if (e->type() == QEvent::Paint) { ++paints; if (firstPaintNs < 0) firstPaintNs = clock.nsecsElapsed(); }
        return false;
    }
};
void drain(int ms = 0) { QCoreApplication::processEvents(QEventLoop::AllEvents, ms ? ms : 1); }
void report(const char* kind, const perf::Stats& s) { qInfo("%-8s n=%d p50=%.1f ms p95=%.1f ms max=%.1f ms", kind, s.count, s.p50, s.p95, s.max); }
} // namespace

class TestQualityPerf : public QObject {
    Q_OBJECT
    QString m_path;
    const double k = quality::perfScale();
private slots:
    void initTestCase() {
        qputenv("FOLIO_DATA_DIR", qgetenv("FOLIO_DATA_DIR").isEmpty() ? QByteArray("/tmp/folio-quality-data") : qgetenv("FOLIO_DATA_DIR"));
        m_path = testpdf::writeTemp(testpdf::simple(600, 30), QStringLiteral("quality-600.pdf"));
        QVERIFY(QFileInfo(m_path).size() > 100 * 1024);
    }

    // open a 600-page file: the first page must be on screen within 1.5 s (placeholder or tiles), content complete soon after
    void firstPaintUnder1500ms_FR_PERF() {
        MainWindow w;
        w.resize(1280, 900);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        QTest::qWait(50);
        PaintCounter pc;
        QElapsedTimer t; t.start();
        pc.clock = t;
        DocumentPage* p = w.openFile(m_path, true);
        QVERIFY(p);
        p->view()->viewport()->installEventFilter(&pc);
        while (pc.paints == 0 && t.elapsed() < 10000) drain(5);
        const double firstPaint = t.nsecsElapsed() / 1e6;
        QVERIFY(pc.paints > 0);
        // the first page's text must be on screen: dark pixels inside the page rectangle, and no tile still in flight
        auto textVisible = [&] {
            const QImage img = p->view()->viewport()->grab().toImage();
            const QRect pr = p->view()->pageRectInViewport(0).toRect().intersected(img.rect());
            int dark = 0;
            for (int y = pr.top(); y < pr.bottom(); y += 2)
                for (int x = pr.left(); x < pr.right(); x += 2)
                    if (qGray(img.pixel(x, y)) < 100) ++dark;
            return dark > 40;
        };
        while (t.elapsed() < 20000 && !(p->view()->pendingTiles() == 0 && textVisible())) drain(5);
        const double content = t.nsecsElapsed() / 1e6;
        qInfo("open 600 pages: first paint %.0f ms, visible tiles complete %.0f ms, pages=%d", firstPaint, content, p->view()->pageCount());
        QCOMPARE(p->view()->pageCount(), 600);
        QVERIFY2(firstPaint < 1500 * k, qPrintable(QStringLiteral("first paint %1 ms").arg(firstPaint)));
        QVERIFY2(content < 3000 * k, qPrintable(QStringLiteral("visible content complete after %1 ms").arg(content)));
        quality::shot(&w, QStringLiteral("perf-open-600"));
        w.closeDocument(p, false);
    }

    // wheel scrolling, zooming and page jumps stay inside the latency budget (input -> end of next paint)
    void scrollZoomJumpLatency_FR_PERF() {
        MainWindow w;
        w.resize(1280, 900);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        DocumentPage* p = w.openFile(m_path, true);
        QVERIFY(p);
        DocView* v = p->view();
        QTRY_VERIFY_WITH_TIMEOUT(v->pendingTiles() == 0, 10000);
        auto& meter = perf::LatencyMeter::instance();
        meter.reset();

        // scroll: real wheel events on the viewport
        for (int i = 0; i < 150; ++i) {
            QWheelEvent ev(QPointF(400, 300), v->viewport()->mapToGlobal(QPointF(400, 300)), {}, QPoint(0, -120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(v->viewport(), &ev);
            drain(); QTest::qWait(6);
        }
        const auto sc = meter.stats("scroll");
        report("scroll", sc);
        QVERIFY(sc.count > 30);
        QVERIFY2(sc.p95 < 16.0 * k, qPrintable(QStringLiteral("scroll p95 %1 ms").arg(sc.p95)));

        // zoom: Ctrl+wheel in and out, anchored under the pointer
        v->setFitMode(DocView::FitMode::Custom);
        meter.reset();
        for (int i = 0; i < 40; ++i) {
            const int d = (i % 2 == 0) ? 120 : -120;
            QWheelEvent ev(QPointF(500, 350), v->viewport()->mapToGlobal(QPointF(500, 350)), {}, QPoint(0, d), Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(v->viewport(), &ev);
            drain(); QTest::qWait(10);
        }
        const auto zm = meter.stats("zoom");
        report("zoom", zm);
        QVERIFY(zm.count > 10);
        QVERIFY2(zm.p95 < 30.0 * k, qPrintable(QStringLiteral("zoom p95 %1 ms").arg(zm.p95)));

        // page jumps across the whole document
        v->setFitMode(DocView::FitMode::Width);
        QTRY_VERIFY_WITH_TIMEOUT(v->pendingTiles() == 0, 10000);
        meter.reset();
        const int targets[] = {599, 0, 300, 42, 555, 7, 250, 480, 120, 599, 1, 333};
        for (int pg : targets) {
            meter.begin("jump");
            v->goToPage(pg);
            QTRY_COMPARE_WITH_TIMEOUT(v->currentPage(), pg, 2000);
            drain(); QTest::qWait(25);
        }
        const auto jp = meter.stats("jump");
        report("jump", jp);
        QVERIFY(jp.count >= 8);
        QVERIFY2(jp.p95 < 40.0 * k, qPrintable(QStringLiteral("page jump p95 %1 ms").arg(jp.p95)));

        // keyboard paging
        meter.reset();
        v->goToPage(0);
        v->setFocus();
        for (int i = 0; i < 40; ++i) { QTest::keyClick(v, Qt::Key_PageDown); drain(); QTest::qWait(6); }
        const auto ky = meter.stats("key");
        report("key", ky);
        QVERIFY2(ky.count == 0 || ky.p95 < 16.0 * k, qPrintable(QStringLiteral("key p95 %1 ms").arg(ky.p95)));
        w.closeDocument(p, false);
    }

    // visit every page: memory stays bounded (tile cache, display lists)
    void memoryAfterScrollingAllPages_FR_PERF() {
        MainWindow w;
        w.resize(1280, 900);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        DocumentPage* p = w.openFile(m_path, true);
        QVERIFY(p);
        DocView* v = p->view();
        QTRY_VERIFY_WITH_TIMEOUT(v->pendingTiles() == 0, 10000);
        const double before = quality::rssMB();
        auto* sb = v->verticalScrollBar();
        int guard = 0;
        while (sb->value() < sb->maximum() && guard++ < 4000) {
            sb->setValue(sb->value() + std::max(200, sb->pageStep() / 2));
            drain(); QTest::qWait(2);
        }
        QTRY_VERIFY_WITH_TIMEOUT(v->pendingTiles() == 0, 10000);
        QVERIFY(v->currentPage() >= 590);
        const double after = quality::rssMB();
        qInfo("RSS before scroll %.0f MB, after visiting all 600 pages %.0f MB", before, after);
        QVERIFY2(after > 0, "RSS not readable");
        QVERIFY2(after < 700.0 * std::max(1.0, k), qPrintable(QStringLiteral("RSS %1 MB").arg(after)));
        w.closeDocument(p, false);
    }
};
QTEST_MAIN(TestQualityPerf)
#include "test_quality_perf.moc"

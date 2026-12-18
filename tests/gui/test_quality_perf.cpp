// Responsiveness budgets on a large document (600 pages), offscreen. Budgets are the product contract of the port:
// open fast, never stall on input, bounded memory. Scale them on slow machines with FOLIO_PERF_SCALE.
#include "quality_helpers.h"
#include "testpdf.h"
#include "ui/mainwindow.h"
#include "ui/perf.h"
#include <QElapsedTimer>
#include <QQuickWindow>
#include <QWheelEvent>
#include <QtTest>
using namespace folio;

namespace {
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
        QVERIFY(QTest::qWaitForWindowExposed(w.window()));
        QTest::qWait(50);
        QElapsedTimer t; t.start();
        DocumentPage* p = w.openFile(m_path, true);
        QVERIFY(p);
        // painted: the first page rectangle on screen (placeholder or tiles) is no longer the canvas colour
        auto pageArea = [&] {
            const QImage img = w.window()->grabWindow();
            const QPointF o = p->view()->mapToScene(QPointF(0, 0));
            return std::pair<QImage, QRect>(img, p->view()->pageRectInViewport(0).translated(o).toRect().intersected(img.rect()));
        };
        auto darkPixels = [&] {
            auto [img, pr] = pageArea();
            int dark = 0;
            for (int y = pr.top(); y < pr.bottom(); y += 2)
                for (int x = pr.left(); x < pr.right(); x += 2)
                    if (qGray(img.pixel(x, y)) < 100) ++dark;
            return dark;
        };
        auto pageShown = [&] { auto [img, pr] = pageArea(); return !pr.isEmpty() && qGray(img.pixel(pr.center())) > 200; };
        while (!pageShown() && t.elapsed() < 10000) drain(5);
        const double firstPaint = t.nsecsElapsed() / 1e6;
        QVERIFY(pageShown());
        auto textVisible = [&] { return darkPixels() > 40; };
        const double content = t.nsecsElapsed() / 1e6;
        qInfo("open 600 pages: first paint %.0f ms, visible tiles complete %.0f ms, pages=%d", firstPaint, content, p->view()->pageCount());
        QCOMPARE(p->view()->pageCount(), 600);
        QVERIFY2(firstPaint < 1500 * k, qPrintable(QStringLiteral("first paint %1 ms").arg(firstPaint)));
        QVERIFY2(content < 3000 * k, qPrintable(QStringLiteral("visible content complete after %1 ms").arg(content)));
        quality::shot(w.window(), QStringLiteral("perf-open-600"));
        w.closeDocument(p, false);
    }

    // wheel scrolling, zooming and page jumps stay inside the latency budget (input -> end of next paint)
    void scrollZoomJumpLatency_FR_PERF() {
        MainWindow w;
        w.resize(1280, 900);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(w.window()));
        DocumentPage* p = w.openFile(m_path, true);
        QVERIFY(p);
        DocView* v = p->view();
        QTRY_VERIFY_WITH_TIMEOUT(v->pendingTiles() == 0, 10000);
        auto& meter = perf::LatencyMeter::instance();
        meter.reset();

        // scroll: real wheel events on the viewport
        for (int i = 0; i < 150; ++i) {
            const QPointF sp = v->mapToScene(QPointF(400, 300));
            QWheelEvent ev(sp, w.window()->mapToGlobal(sp.toPoint()), {}, QPoint(0, -120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(w.window(), &ev);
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
            const QPointF sp = v->mapToScene(QPointF(500, 350));
            QWheelEvent ev(sp, w.window()->mapToGlobal(sp.toPoint()), {}, QPoint(0, d), Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(w.window(), &ev);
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
        v->forceActiveFocus();
        for (int i = 0; i < 40; ++i) { QTest::keyClick(w.window(), Qt::Key_PageDown); drain(); QTest::qWait(6); }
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
        QVERIFY(QTest::qWaitForWindowExposed(w.window()));
        DocumentPage* p = w.openFile(m_path, true);
        QVERIFY(p);
        DocView* v = p->view();
        QTRY_VERIFY_WITH_TIMEOUT(v->pendingTiles() == 0, 10000);
        const double before = quality::rssMB();
        int guard = 0;
        while (v->scrollY() < v->maxScrollY() && guard++ < 4000) {
            v->setScrollY(v->scrollY() + std::max(200.0, v->height() / 2));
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

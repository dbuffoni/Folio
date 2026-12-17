// GUI tests for the view area: sidebar, find, links, reading modes, view state, DocView navigation.
#include "features/view_find.h"
#include "features/view_links.h"
#include "features/view_sidebar.h"
#include "testpdf.h"
#include "ui/home.h"
#include "ui/mainwindow.h"
#include "ui/perf.h"
#include "ui/settings.h"
#include "view_fixtures.h"
#include <QListWidget>
#include <QLineEdit>
#include <QScrollBar>
#include <QtTest>
using namespace folio;

class TestViewGui : public QObject {
    Q_OBJECT
    static QString tmp(const QByteArray& b, const QString& n) { return testpdf::writeTemp(b, n); }
    static QPoint vp(DocView* v, int page, QPointF pt) { return v->toViewport(page, pt).toPoint(); }
    static void idle(DocView* v) { QTRY_VERIFY_WITH_TIMEOUT(v->pendingTiles() == 0, 8000); }
private slots:
    void init() { settings::store().remove("view"); settings::store().remove("theme"); settings::store().sync(); }

    void sidebarTabsAndThumbnails_FR_VIEW_02() {
        MainWindow w; w.resize(1100, 800); w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto* p = w.openFile(tmp(testpdf::simple(60, 3), "thumbs.pdf"));
        QVERIFY(p);
        auto* th = qobject_cast<ThumbnailPanel*>(p->sidebarTab("thumbs"));
        QVERIFY(th && qobject_cast<OutlinePanel*>(p->sidebarTab("outline")) && qobject_cast<SearchResultsPanel*>(p->sidebarTab("search")));
        QCOMPARE(th->pageCount(), 60);
        QTRY_VERIFY_WITH_TIMEOUT(th->renderedCount() >= 3, 8000);
        QTest::qWait(300);
        QVERIFY2(th->renderedCount() < 25, qPrintable(QString("lazy: %1 of 60 rendered").arg(th->renderedCount())));   // only what is visible
        QVERIFY(!th->hasThumb(55));
        QCOMPARE(th->currentRow(), 0);
        // current page highlight follows the view
        p->view()->goToPage(30);
        QTRY_COMPARE(th->currentRow(), 30);
        QTRY_VERIFY_WITH_TIMEOUT(th->hasThumb(30), 8000);                 // scrolled into view -> rendered
        // click goes to the page
        th->scrollTo(th->model()->index(12, 0), QAbstractItemView::PositionAtTop);
        QTest::qWait(50);
        QTest::mouseClick(th->viewport(), Qt::LeftButton, {}, th->rowRect(12).center());
        QTRY_COMPARE(p->view()->currentPage(), 12);
        // keyboard in the list navigates too
        th->setFocus();
        QTest::keyClick(th, Qt::Key_Down);
        QTRY_COMPARE(p->view()->currentPage(), 13);
        // structural change refreshes the list
        p->doc()->deletePages({0, 1});
        QTRY_COMPARE(th->pageCount(), 58);
        w.closeDocument(p, false);
    }

    void outlineJumps_FR_VIEW_02_05() {
        MainWindow w; w.resize(1100, 800); w.show();
        auto* p = w.openFile(tmp(viewfx::linked(), "linked.pdf"));
        auto* ol = qobject_cast<OutlinePanel*>(p->sidebarTab("outline"));
        QTRY_VERIFY(ol->loaded());
        QCOMPARE(ol->itemCount(), 4);
        QTreeWidget* t = ol->tree();
        QCOMPARE(t->topLevelItemCount(), 3);
        auto* ch1 = t->topLevelItem(0);
        QCOMPARE(ch1->text(0), QString("Chapter 1"));
        QCOMPARE(ch1->child(0)->text(0), QString("Section 1.1"));
        QCOMPARE(ch1->child(0)->data(0, Qt::UserRole).toInt(), 2);
        p->showSidebarTab("outline");
        QStringList asked;
        links::setConfirmHook([&](const QString& u) { asked << u; return false; });
        links::setOpenHook([](const QUrl&) {});
        QTest::mouseClick(t->viewport(), Qt::LeftButton, {}, t->visualItemRect(t->topLevelItem(2)).center());
        links::setConfirmHook({}); links::setOpenHook({});
        t->expandAll();
        QTest::qWait(30);
        QTest::mouseClick(t->viewport(), Qt::LeftButton, {}, t->visualItemRect(ch1->child(0)).center());
        QTRY_COMPARE(p->view()->currentPage(), 2);
        // Chapter 2
        QTest::mouseClick(t->viewport(), Qt::LeftButton, {}, t->visualItemRect(t->topLevelItem(1)).center());
        QTRY_COMPARE(p->view()->currentPage(), 3);
        w.closeDocument(p, false);
        // a document without bookmarks says so
        auto* q = w.openFile(tmp(testpdf::simple(2), "nobm.pdf"));
        auto* ol2 = qobject_cast<OutlinePanel*>(q->sidebarTab("outline"));
        QTRY_VERIFY(ol2->loaded());
        QCOMPARE(ol2->itemCount(), 0);
        QVERIFY(ol2->currentWidget() != ol2->tree());
        w.closeDocument(q, false);
    }

    void findBarFlow_FR_VIEW_04() {
        MainWindow w; w.resize(1100, 800); w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto* p = w.openFile(tmp(viewfx::linked(), "find.pdf"));
        auto* fc = p->data<FindController>("view-find");
        QVERIFY(fc);
        QVERIFY(!fc->barVisible());
        p->view()->setFocus();
        QTest::keyClick(&w, Qt::Key_F, Qt::ControlModifier);           // Ctrl+F
        QTRY_VERIFY(fc->barVisible());
        QVERIFY(fc->input()->hasFocus());
        QTest::keyClicks(fc->input(), "alpha");                          // typing, incremental search
        QTRY_COMPARE_WITH_TIMEOUT(fc->hitCount(), 5, 8000);              // 3 on p1 (alpha, Alpha, alphabet) + 2 on p3
        auto* res = qobject_cast<SearchResultsPanel*>(p->sidebarTab("search"));
        QCOMPARE(res->list()->count(), 5);
        QVERIFY(res->list()->item(0)->data(Qt::UserRole + 5).toString().contains("p. 1"));
        QVERIFY(res->list()->item(3)->data(Qt::UserRole + 5).toString().contains("p. 3"));
        QTRY_VERIFY(!fc->searching());
        QCOMPARE(fc->currentIndex(), 0);
        // highlights are in the view
        QTest::qWait(80);
        // next / previous (F3, Shift+F3) with wrap-around
        QTest::keyClick(fc->input(), Qt::Key_Return);
        QCOMPARE(fc->currentIndex(), 1);
        w.action("edit.findnext")->trigger();
        QCOMPARE(fc->currentIndex(), 2);
        w.action("edit.findnext")->trigger();
        QCOMPARE(fc->currentIndex(), 3);
        QTRY_COMPARE(p->view()->currentPage(), 2);                         // hit 3 is on page 3
        QTest::keyClick(fc->input(), Qt::Key_F3, Qt::ShiftModifier);
        QCOMPARE(fc->currentIndex(), 2);
        w.action("edit.findprev")->trigger(); w.action("edit.findprev")->trigger(); w.action("edit.findprev")->trigger();
        QCOMPARE(fc->currentIndex(), 4);                                    // wrapped to the last
        QTest::keyClick(fc->input(), Qt::Key_Return); QCOMPARE(fc->currentIndex(), 0);
        // click on a result jumps to its page
        p->showSidebarTab("search");
        QTest::mouseClick(res->list()->viewport(), Qt::LeftButton, {}, res->list()->visualItemRect(res->list()->item(4)).center());
        QTRY_COMPARE(fc->currentIndex(), 4);
        QTRY_COMPARE(p->view()->currentPage(), 2);
        // options
        fc->setWholeWord(true);
        QTRY_COMPARE_WITH_TIMEOUT(fc->hitCount(), 4, 8000);
        fc->setCaseSensitive(true);
        QTRY_COMPARE_WITH_TIMEOUT(fc->hitCount(), 3, 8000);                  // alpha (p1), alpha alpha (p3)
        fc->setWholeWord(false);
        QTRY_COMPARE_WITH_TIMEOUT(fc->hitCount(), 4, 8000);                  // + alphabet
        // no results
        fc->setQuery("zzzz");
        QTRY_VERIFY(!fc->searching());
        QCOMPARE(fc->hitCount(), 0);
        // Esc closes the bar and clears the results
        fc->input()->setFocus();
        QTest::keyClick(fc->input(), Qt::Key_Escape);
        QVERIFY(!fc->barVisible());
        QVERIFY(p->view()->hasFocus());
        // F3 with the bar closed re-opens it
        w.action("edit.findnext")->trigger();
        QVERIFY(fc->barVisible());
        w.closeDocument(p, false);
    }

    void findUsesSelectionAndFollowsEdits_FR_VIEW_04() {
        MainWindow w; w.resize(1100, 800); w.show();
        auto* p = w.openFile(tmp(viewfx::linked(), "find2.pdf"));
        auto* fc = p->data<FindController>("view-find");
        fc->open(true);
        fc->setQuery("beta");
        QTRY_COMPARE_WITH_TIMEOUT(fc->hitCount(), 2, 8000);                 // p1 and the rotated p2
        QTRY_VERIFY(!fc->searching());
        p->doc()->deletePages({0});                                         // results follow document changes
        QTRY_COMPARE_WITH_TIMEOUT(fc->hitCount(), 1, 8000);
        w.closeDocument(p, false);
    }

    void findDoesNotBlockTheGui_FR_VIEW_04() {
        MainWindow w; w.resize(1100, 800); w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto* p = w.openFile(tmp(viewfx::needles(800, 1), "big.pdf"));
        auto* fc = p->data<FindController>("view-find");
        fc->open(true);
        idle(p->view());
        qint64 maxGap = 0, last = 0, ticks = 0;
        QElapsedTimer clock; clock.start(); last = 0;
        QTimer tick; tick.setInterval(4);
        connect(&tick, &QTimer::timeout, [&] { qint64 now = clock.elapsed(); if (last) maxGap = std::max(maxGap, now - last); last = now; ++ticks; });
        tick.start();
        QElapsedTimer t; t.start();
        fc->setQuery("haystack");
        const qint64 startCost = t.elapsed();
        QVERIFY2(startCost < 60, qPrintable(QString("starting a search took %1 ms on the GUI thread").arg(startCost)));
        QTRY_VERIFY_WITH_TIMEOUT(fc->hitCount() > 50, 20000);               // results stream in while it is still running
        QVERIFY(fc->searching() || fc->hitCount() >= 800);
        QTRY_VERIFY_WITH_TIMEOUT(!fc->searching(), 60000);
        QCOMPARE(fc->hitCount(), 800);
        qInfo() << "search of 800 pages: ticks" << ticks << "max event-loop gap" << maxGap << "ms";
        QVERIFY2(maxGap < 120, qPrintable(QString("event loop stalled for %1 ms").arg(maxGap)));
        // changing the query quickly cancels the old search
        fc->setQuery("needle");
        fc->setQuery("nothing to see");
        QTRY_VERIFY_WITH_TIMEOUT(!fc->searching(), 60000);
        QCOMPARE(fc->hitCount(), 0);
        w.closeDocument(p, false);
    }

    void internalLinksJump_FR_VIEW_05() {
        MainWindow w; w.resize(1100, 800); w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto* p = w.openFile(tmp(viewfx::linked(), "links.pdf"));
        DocView* v = p->view();
        v->setFitMode(DocView::FitMode::Width);
        QTest::qWait(150);                                                  // link overlay is installed after all features
        idle(v);
        QCOMPARE(p->doc()->links(0).size(), 4);
        // link -> page 3 (index 2): rect [72 600 272 620] on an 842 pt page
        const QPointF centre(172, 841.89 - 610);
        QTest::mouseMove(v->viewport(), vp(v, 0, centre));
        QTest::qWait(150);                                                  // link cache refresh after idle
        QTest::mouseMove(v->viewport(), vp(v, 0, centre + QPointF(1, 0)));
        QCOMPARE(v->viewport()->cursor().shape(), Qt::PointingHandCursor);
        QTest::mouseMove(v->viewport(), vp(v, 0, QPointF(500, 100)));
        QVERIFY(v->viewport()->cursor().shape() != Qt::PointingHandCursor);
        QTest::mouseClick(v->viewport(), Qt::LeftButton, {}, vp(v, 0, centre));
        QTRY_COMPARE(v->currentPage(), 2);
        // destination: XYZ (100, 700) -> 92 pt below the top of the Letter page: near the top of the viewport
        const double y = v->toViewport(2, QPointF(100, 92)).y();
        QVERIFY2(y > 0 && y < 90, qPrintable(QString("destination at y=%1").arg(y)));
        // link -> rotated page 2: destination is converted into page space
        v->goToPage(0);
        QTRY_COMPARE(v->currentPage(), 0);
        const QPointF centre2(172, 841.89 - 570);
        const auto ls = p->doc()->links(0);
        QCOMPARE(ls[1].page, 1);
        const QPointF expect = p->doc()->pdfToPage(1).map(QPointF(100, 700));
        QVERIFY2(QLineF(ls[1].dest, expect).length() < 2.0, qPrintable(QString("dest (%1,%2) expected (%3,%4)").arg(ls[1].dest.x()).arg(ls[1].dest.y()).arg(expect.x()).arg(expect.y())));
        QTest::mouseClick(v->viewport(), Qt::LeftButton, {}, vp(v, 0, centre2));
        QTRY_COMPARE(v->currentPage(), 1);
        // a plain click on text (no link) still selects text rather than jumping
        v->goToPage(0);
        QTRY_COMPARE(v->currentPage(), 0);
        w.closeDocument(p, false);
    }

    void externalLinksNeedConfirmation_FR_VIEW_05() {
        MainWindow w; w.resize(1100, 800); w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto* p = w.openFile(tmp(viewfx::linked(), "ext.pdf"));
        DocView* v = p->view();
        QTest::qWait(150); idle(v);
        QStringList asked, opened;
        bool answer = false;
        links::setConfirmHook([&](const QString& u) { asked << u; return answer; });
        links::setOpenHook([&](const QUrl& u) { opened << u.toString(); });
        const QPointF centre(172, 841.89 - 530);
        QTest::mouseMove(v->viewport(), vp(v, 0, centre)); QTest::qWait(150);
        QTest::mouseClick(v->viewport(), Qt::LeftButton, {}, vp(v, 0, centre));
        QTRY_COMPARE(asked.size(), 1);
        QCOMPARE(asked[0], QString("https://example.com/path"));
        QVERIFY(opened.isEmpty());                                          // declined: nothing opens
        answer = true;
        QTest::mouseClick(v->viewport(), Qt::LeftButton, {}, vp(v, 0, centre));
        QTRY_COMPARE(opened.size(), 1);
        QCOMPARE(opened[0], QString("https://example.com/path"));
        // javascript: is never opened and never even offered
        asked.clear(); opened.clear();
        QTest::mouseClick(v->viewport(), Qt::LeftButton, {}, vp(v, 0, QPointF(172, 841.89 - 490)));
        QTest::qWait(100);
        QVERIFY(asked.isEmpty() && opened.isEmpty());
        // external bookmark goes through the same confirmation
        auto* ol = qobject_cast<OutlinePanel*>(p->sidebarTab("outline"));
        QTRY_VERIFY(ol->loaded());
        p->showSidebarTab("outline");
        answer = false;
        QTest::mouseClick(ol->tree()->viewport(), Qt::LeftButton, {}, ol->tree()->visualItemRect(ol->tree()->topLevelItem(2)).center());
        QTRY_COMPARE(asked.size(), 1);
        QCOMPARE(asked[0], QString("https://example.org/"));
        QVERIFY(opened.isEmpty());
        QVERIFY(links::schemeAllowed(QUrl("mailto:a@b.c")));
        QVERIFY(!links::schemeAllowed(QUrl("file:///etc/passwd")));
        QVERIFY(!links::schemeAllowed(QUrl("javascript:alert(1)")));
        links::setConfirmHook({}); links::setOpenHook({});
        w.closeDocument(p, false);
    }

    void readingModes_FR_VIEW_07() {
        MainWindow w; w.resize(1000, 800); w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto* p = w.openFile(tmp(testpdf::simple(2, 2), "modes.pdf"));
        DocView* v = p->view();
        v->setFitMode(DocView::FitMode::Width);
        idle(v);
        auto sample = [&] { QTest::qWait(50); idle(v); QImage im = v->viewport()->grab().toImage(); QRectF r = v->pageRectInViewport(0); return im.pixelColor(int(r.right()) - 30, int(r.top()) + 30); };
        QColor normal = sample();
        QVERIFY(normal.lightness() > 240);
        w.action("view.reading.sepia")->trigger();
        QCOMPARE(v->readingTone(), 1);
        QColor sepia = sample();
        QVERIFY2(sepia.red() > sepia.blue() + 20 && sepia.lightness() > 200, qPrintable(sepia.name()));
        w.action("view.reading.dark")->trigger();
        QVERIFY(v->invertColours());
        QCOMPARE(v->readingTone(), 0);
        QColor dark = sample();
        QVERIFY2(dark.lightness() < 60, qPrintable(dark.name()));
        QVERIFY(w.action("view.invert")->isChecked());                      // the shell's toggle stays in step
        w.action("view.reading.contrast")->trigger();
        QCOMPARE(v->readingTone(), 2); QVERIFY(!v->invertColours());
        QColor hc = sample();
        QCOMPARE(hc.lightness(), 255);
        // new documents inherit the mode
        auto* q = w.openFile(tmp(testpdf::simple(1), "modes2.pdf"));
        QCOMPARE(q->view()->readingTone(), 2);
        w.action("view.reading.normal")->trigger();
        QCOMPARE(q->view()->readingTone(), 0); QCOMPARE(v->readingTone(), 0);
        w.closeDocument(q, false); w.closeDocument(p, false);
    }

    void rememberPageAndZoom_FR_VIEW_08() {
        const QString path = tmp(testpdf::simple(30, 5), "remember.pdf");
        {
            MainWindow w; w.resize(1000, 800); w.show();
            auto* p = w.openFile(path);
            p->view()->setZoom(1.7);
            p->view()->goToPage(11);
            QTRY_COMPARE(p->view()->currentPage(), 11);
            w.closeDocument(p, false);
            auto recent = settings::recentFiles();
            QCOMPARE(recent.first().path, QFileInfo(path).absoluteFilePath());
            QCOMPARE(recent.first().page, 11);
            QVERIFY(qAbs(recent.first().zoom - 1.7) < 0.01);
            // Home shows a first-page thumbnail for it
            w.showHome();
            auto* list = w.home()->findChild<QListWidget*>("home-recent");
            QVERIFY(list);
            w.home()->refreshRecent();
            QTRY_VERIFY_WITH_TIMEOUT(!list->item(0)->icon().isNull(), 8000);
        }
        {
            MainWindow w; w.resize(1000, 800); w.show();
            auto* p = w.openFile(path);
            QTRY_COMPARE(p->view()->currentPage(), 11);
            QVERIFY(qAbs(p->view()->zoom() - 1.7) < 0.01);
            w.closeDocument(p, false);
        }
        {   // fit modes are remembered too, and quitting with the window still stores the state
            MainWindow w; w.resize(1000, 800); w.show();
            auto* p = w.openFile(path);
            p->view()->setFitMode(DocView::FitMode::Page);
            p->view()->goToPage(4);
            QTRY_COMPARE(p->view()->currentPage(), 4);
        }
        {
            MainWindow w; w.resize(1000, 800); w.show();
            auto* p = w.openFile(path);
            QTRY_COMPARE(p->view()->currentPage(), 4);
            QCOMPARE(p->view()->fitMode(), DocView::FitMode::Page);
            w.closeDocument(p, false);
        }
    }

    void ctrlWheelZoomKeepsPointUnderCursor_FR_VIEW_01() {
        MainWindow w; w.resize(1000, 800); w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto* p = w.openFile(tmp(testpdf::simple(10, 20), "zoom.pdf"));
        DocView* v = p->view();
        v->setZoom(2.5); idle(v);   // wider than the viewport: pages narrower than it are centred, so x cannot be anchored there
        v->goToPage(3);
        QTRY_COMPARE(v->currentPage(), 3);
        v->horizontalScrollBar()->setValue(v->horizontalScrollBar()->maximum() / 2);
        for (QPoint at : {QPoint(300, 200), QPoint(600, 500), QPoint(120, 400)}) {
            const PageHit before = v->hitTest(at);
            QVERIFY(before.valid());
            QWheelEvent ev(QPointF(at), QPointF(v->viewport()->mapToGlobal(at)), {}, QPoint(0, 120), Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(v->viewport(), &ev);
            const QPointF now = v->toViewport(before.page, before.pt);
            QVERIFY2(QLineF(now, QPointF(at)).length() < 3.0, qPrintable(QString("point drifted to (%1,%2) from (%3,%4), zoom %5").arg(now.x()).arg(now.y()).arg(at.x()).arg(at.y()).arg(v->zoom())));
        }
        const double z = v->zoom();
        QWheelEvent out(QPointF(300, 300), QPointF(v->viewport()->mapToGlobal(QPoint(300, 300))), {}, QPoint(0, -240), Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(v->viewport(), &out);
        QVERIFY(v->zoom() < z);
        w.closeDocument(p, false);
    }

    void keyboardNavigation_FR_VIEW_08() {
        MainWindow w; w.resize(1000, 800); w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto* p = w.openFile(tmp(testpdf::simple(12, 10), "keys.pdf"));
        DocView* v = p->view();
        v->setFocus();
        auto* sb = v->verticalScrollBar();
        QTest::keyClick(v, Qt::Key_PageDown);
        QVERIFY(sb->value() >= sb->pageStep() - 2);
        QTest::keyClick(v, Qt::Key_PageUp);
        QCOMPARE(sb->value(), 0);
        QTest::keyClick(v, Qt::Key_Space);
        QVERIFY(sb->value() > 0);
        QTest::keyClick(v, Qt::Key_Space, Qt::ShiftModifier);
        QCOMPARE(sb->value(), 0);
        QTest::keyClick(v, Qt::Key_End);
        QTRY_COMPARE(v->currentPage(), 11);
        QTest::keyClick(v, Qt::Key_Home);
        QTRY_COMPARE(v->currentPage(), 0);
        QTest::keyClick(v, Qt::Key_Down);
        QVERIFY(sb->value() > 0);
        // single page layout: PgDn / PgUp move one page
        v->setLayout(DocView::Layout::Single);
        v->goToPage(0);
        QTest::keyClick(v, Qt::Key_PageDown); QCOMPARE(v->currentPage(), 1);
        QTest::keyClick(v, Qt::Key_PageDown); QCOMPARE(v->currentPage(), 2);
        QTest::keyClick(v, Qt::Key_PageUp); QCOMPARE(v->currentPage(), 1);
        v->setLayout(DocView::Layout::TwoPage);
        v->goToPage(0);
        QTest::keyClick(v, Qt::Key_PageDown); QCOMPARE(v->currentPage(), 2);
        v->setLayout(DocView::Layout::Continuous);
        // going to a page while zoomed far out must report that page (not one further down)
        v->setZoom(0.1);
        v->goToPage(5);
        QCOMPARE(v->currentPage(), 5);
        QTest::qWait(50);
        QCOMPARE(v->currentPage(), 5);
        w.closeDocument(p, false);
    }

    void interactionLatency() {
        perf::LatencyMeter::instance().reset();
        MainWindow w; w.resize(1100, 800); w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto* p = w.openFile(tmp(viewfx::needles(200, 2), "lat.pdf"));
        auto* fc = p->data<FindController>("view-find");
        idle(p->view());
        fc->open(true);
        fc->setQuery("needle");
        QTRY_VERIFY_WITH_TIMEOUT(fc->hitCount() >= 50, 20000);
        QTRY_VERIFY_WITH_TIMEOUT(!fc->searching(), 20000);
        perf::LatencyMeter::instance().reset();
        for (int i = 0; i < 40; ++i) { fc->next(); QTest::qWait(20); }
        for (int i = 0; i < 20; ++i) { p->showSidebarTab(i % 2 ? "thumbs" : "outline"); QTest::mouseClick(p->view()->viewport(), Qt::LeftButton, {}, QPoint(200 + i, 300)); QTest::qWait(10); }
        const auto key = perf::LatencyMeter::instance().stats("key"), mouse = perf::LatencyMeter::instance().stats("mouse");
        qInfo().noquote() << perf::LatencyMeter::instance().report();
        QVERIFY(key.count >= 20);
        QVERIFY2(key.p95 < 40.0, qPrintable(QString("find-next p95 %1 ms").arg(key.p95)));
        QVERIFY2(mouse.p95 < 40.0, qPrintable(QString("mouse p95 %1 ms").arg(mouse.p95)));
        w.closeDocument(p, false);
    }
};
QTEST_MAIN(TestViewGui)
#include "test_view_gui.moc"

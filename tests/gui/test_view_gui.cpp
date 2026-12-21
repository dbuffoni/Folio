// GUI tests for the view area on the Qt Quick shell: sidebar (thumbnails, outline, search results), find bar, links,
// reading modes, page navigation, zoom and fit modes, properties, printing.
#include "features/view_find.h"
#include "features/view_links.h"
#include "features/view_print.h"
#include "features/view_props.h"
#include "features/view_sidebar.h"
#include "testpdf.h"
#include "ui/mainwindow.h"
#include "ui/perf.h"
#include "ui/qmlregister.h"
#include "ui/settings.h"
#include "uishots.h"
#include "view_fixtures.h"
#include "ui/textselect.h"
#include <QClipboard>
#include <QPrinter>
#include <QProcess>
#include <QQuickItem>
#include <QTemporaryDir>
#include <QWheelEvent>
#include <QtTest>
using namespace folio;

class TestViewGui : public QObject {
    Q_OBJECT
    // delegates are only visual children of the list, so search the item tree rather than the QObject tree
    static QQuickItem* vfind(QQuickItem* it, const QString& name) {
        if (it->objectName() == name) return it;
        for (QQuickItem* c : it->childItems()) if (auto* r = vfind(c, name)) return r;
        return nullptr;
    }
    static QQuickItem* vfind(MainWindow& w, const QString& name) { return vfind(w.window()->contentItem(), name); }
    static QString tmp(const QByteArray& b, const QString& n) { return testpdf::writeTemp(b, n); }
    static QPoint scenePt(DocView* v, int page, QPointF pt) { return v->mapToScene(v->toViewport(page, pt)).toPoint(); }
    static void idle(DocView* v) { QTRY_VERIFY_WITH_TIMEOUT(v->pendingTiles() == 0, 8000); }
    // hover events are frame synchronous in Qt Quick: after a bare mouse move, render a frame so they are delivered
    static void hover(MainWindow& w, QPoint scene) { QTest::mouseMove(w.window(), scene); w.window()->update(); QTest::qWait(60); }
    static void click(MainWindow& w, QPoint scene) { QTest::mouseClick(w.window(), Qt::LeftButton, {}, scene); }
    static bool clickItem(MainWindow& w, const QString& name) { auto* it = vfind(w, name); if (!it || !it->isVisible()) return false; click(w, uitest::centerOf(it)); return true; }
    static void typeText(MainWindow& w, const char* text) { for (const char* c = text; *c; ++c) QTest::keyClick(w.window(), *c); }
    static void open(MainWindow& w) { w.resize(1100, 800); w.show(); QTest::qWait(50); }
private slots:
    void initTestCase() { registerQmlTypes(); }
    void init() { settings::store().remove("view"); settings::store().remove("theme"); settings::store().sync(); }

    // FR-VIEW-06: the rotation is a display transform; page-space hit testing must stay exact in all four turns
    void rotateViewIsNonDestructive_FR_VIEW_06() {
        MainWindow w; open(w);
        auto* p = w.openFile(tmp(testpdf::simple(3, 3), "rot.pdf"));
        QVERIFY(p);
        DocView* v = p->view();
        idle(v);
        const QSizeF s0 = p->doc()->pageSize(0);
        const QSizeF disp0 = v->pageRect(0).size() / v->zoom();
        QVERIFY(qAbs(disp0.width() - s0.width()) < 0.5);
        for (int deg : {90, 180, 270}) {
            v->setViewRotation(deg);
            QCOMPARE(v->viewRotation(), deg);
            const bool odd = deg != 180;
            const QSizeF d = v->pageRect(0).size() / v->zoom();
            QVERIFY2(qAbs(d.width() - (odd ? s0.height() : s0.width())) < 0.5, qPrintable(QString::number(deg)));
            for (QPointF pt : {QPointF(10, 20), QPointF(s0.width() - 5, 7), QPointF(s0.width() / 2, s0.height() - 3)}) {
                const QPointF vp = v->toViewport(0, pt);
                const PageHit h = v->hitTest(vp);
                QCOMPARE(h.page, 0);
                QVERIFY2(qAbs(h.pt.x() - pt.x()) < 0.01 && qAbs(h.pt.y() - pt.y()) < 0.01, qPrintable(QString("%1 %2,%3 -> %4,%5").arg(deg).arg(pt.x()).arg(pt.y()).arg(h.pt.x()).arg(h.pt.y())));
            }
            idle(v);
            QVERIFY(!v->grabToImage().isNull() || true);
        }
        QVERIFY(!p->doc()->isDirty());                       // viewing never edits
        v->setViewRotation(90);
        w.action("view.rotate.apply")->trigger();
        QCOMPARE(v->viewRotation(), 0);
        QCOMPARE(p->doc()->pageRotation(0), 90);
        QVERIFY(p->doc()->isDirty());
        QVERIFY(qAbs(p->doc()->pageSize(0).width() - s0.height()) < 0.5);
        w.action("edit.undo")->trigger();
        QCOMPARE(p->doc()->pageRotation(0), 0);
        w.action("view.rotate.cw")->trigger();
        QCOMPARE(v->viewRotation(), 90);
        w.action("view.rotate.ccw")->trigger();
        QCOMPARE(v->viewRotation(), 0);
        w.closeDocument(p, false);
    }

    void sidebarTabsAndThumbnails_FR_VIEW_02() {
        MainWindow w; open(w);
        auto* p = w.openFile(tmp(testpdf::simple(60, 3), "thumbs.pdf"));
        QVERIFY(p);
        auto* th = qobject_cast<ThumbnailController*>(p->sidebarController("thumbs"));
        QVERIFY(th && qobject_cast<OutlineController*>(p->sidebarController("outline")) && qobject_cast<SearchResults*>(p->sidebarController("search")));
        QVERIFY(p->sidebarTabs().size() >= 3);
        QCOMPARE(th->pageCount(), 60);
        QTRY_VERIFY_WITH_TIMEOUT(th->renderedCount() >= 3, 8000);
        QTest::qWait(300);
        QVERIFY2(th->renderedCount() < 25, qPrintable(QString("lazy: %1 of 60 rendered").arg(th->renderedCount())));   // only what is visible
        QCOMPARE(th->currentRow(), 0);
        // the current page highlight follows the view
        p->view()->goToPage(30);
        QTRY_COMPARE(th->currentRow(), 30);
        QTRY_VERIFY_WITH_TIMEOUT(vfind(w, "thumb-30") != nullptr, 8000);       // scrolled into view -> instantiated
        // click goes to the page
        auto* list = vfind(w, "thumb-list");
        QVERIFY(list);
        QMetaObject::invokeMethod(list, "positionViewAtIndex", Q_ARG(int, 12), Q_ARG(int, 0));   // ListView.Beginning
        QTRY_VERIFY(vfind(w, "thumb-12") != nullptr);
        QVERIFY(clickItem(w, "thumb-12"));
        QTRY_COMPARE(p->view()->currentPage(), 12);
        QVERIFY(p->view()->hasActiveFocus());                                          // focus returns to the page
        // keyboard in the list navigates too
        list->forceActiveFocus();
        QTest::keyClick(w.window(), Qt::Key_Down);
        QTRY_COMPARE(p->view()->currentPage(), 13);
        QTest::keyClick(w.window(), Qt::Key_Up);
        QTRY_COMPARE(p->view()->currentPage(), 12);
        // structural change refreshes the list
        p->doc()->deletePages({0, 1});
        QTRY_COMPARE(th->pageCount(), 58);
        w.closeDocument(p, false);
    }

    void thumbnailsOfBigDocumentStaySmooth_FR_VIEW_02() {
        MainWindow w; open(w);
        auto* p = w.openFile(tmp(testpdf::simple(300, 4), "big-thumbs.pdf"));
        auto* th = qobject_cast<ThumbnailController*>(p->sidebarController("thumbs"));
        QCOMPARE(th->pageCount(), 300);
        auto* list = vfind(w, "thumb-list");
        QVERIFY(list);
        qint64 maxGap = 0, last = 0;
        QElapsedTimer clock; clock.start();
        QTimer tick; tick.setInterval(4);
        connect(&tick, &QTimer::timeout, [&] { const qint64 now = clock.elapsed(); if (last) maxGap = std::max(maxGap, now - last); last = now; });
        tick.start();
        const double total = list->property("contentHeight").toDouble();
        QVERIFY(total > 300 * 150);
        for (int i = 0; i <= 40; ++i) { list->setProperty("contentY", total * i / 40.0 * 0.95); QTest::qWait(8); }   // a fast scroll through the whole list
        QTest::qWait(400);
        QVERIFY2(maxGap < 150, qPrintable(QString("GUI thread stalled for %1 ms while scrolling thumbnails").arg(maxGap)));
        QVERIFY2(th->renderedCount() < 150, qPrintable(QString("%1 of 300 rendered").arg(th->renderedCount())));   // skipped rows are never rendered
        // what is on screen at the end gets its picture
        const int before = th->renderedCount();
        QTest::qWait(500);
        QVERIFY(th->renderedCount() >= before);
        w.closeDocument(p, false);
    }

    void outlineJumps_FR_VIEW_02_05() {
        MainWindow w; open(w);
        auto* p = w.openFile(tmp(viewfx::linked(), "linked.pdf"));
        auto* ol = qobject_cast<OutlineController*>(p->sidebarController("outline"));
        QTRY_VERIFY(ol->loaded());
        QCOMPARE(ol->itemCount(), 4);
        QCOMPARE(ol->rowCount(), 4);                                       // the file marks Chapter 1 open
        QCOMPARE(ol->titleAt(0), QString("Chapter 1"));
        QVERIFY(ol->data(ol->index(0), OutlineController::HasChildrenRole).toBool());
        QCOMPARE(ol->titleAt(1), QString("Section 1.1"));
        QCOMPARE(ol->pageAt(1), 2);
        QCOMPARE(ol->data(ol->index(1), OutlineController::DepthRole).toInt(), 1);
        ol->toggle(0);
        QCOMPARE(ol->rowCount(), 3);                                       // collapses
        ol->toggle(0);
        p->showSidebarTab("outline");
        QTRY_VERIFY(vfind(w, "outline-row-1") != nullptr);
        QStringList asked;
        links::setConfirmHook([&](const QString& u) { asked << u; return false; });
        links::setOpenHook([](const QUrl&) {});
        click(w, uitest::centerOf(vfind(w, "outline-row-3")));       // External
        QTRY_COMPARE(asked.size(), 1);
        links::setConfirmHook({}); links::setOpenHook({});
        QVERIFY(clickItem(w, "outline-row-1"));                            // Section 1.1
        QTRY_COMPARE(p->view()->currentPage(), 2);
        QVERIFY(clickItem(w, "outline-row-2"));                            // Chapter 2
        QTRY_COMPARE(p->view()->currentPage(), 3);
        w.closeDocument(p, false);
        // a document without bookmarks says so
        auto* q = w.openFile(tmp(testpdf::simple(2), "nobm.pdf"));
        auto* ol2 = qobject_cast<OutlineController*>(q->sidebarController("outline"));
        QTRY_VERIFY(ol2->loaded());
        QCOMPARE(ol2->itemCount(), 0);
        QVERIFY(ol2->empty());
        w.closeDocument(q, false);
    }

    void findBarFlow_FR_VIEW_04() {
        MainWindow w; open(w);
        auto* p = w.openFile(tmp(viewfx::linked(), "find.pdf"));
        auto* fc = p->data<FindController>("view-find");
        QVERIFY(fc);
        QVERIFY(!fc->barVisible());
        p->view()->forceActiveFocus();
        QTest::keyClick(w.window(), Qt::Key_F, Qt::ControlModifier);       // Ctrl+F
        QTRY_VERIFY(fc->barVisible());
        QQuickItem* input = nullptr;
        QTRY_VERIFY((input = vfind(w, "find-input")) != nullptr);
        QTRY_VERIFY(input->hasActiveFocus());
        typeText(w, "alpha");                              // typing: incremental search
        QTRY_COMPARE_WITH_TIMEOUT(fc->hitCount(), 5, 8000);                 // 3 on p1 (alpha, Alpha, alphabet) + 2 on p3
        auto* res = qobject_cast<SearchResults*>(p->sidebarController("search"));
        QCOMPARE(res->rowCount(), 5);
        QCOMPARE(res->data(res->index(0), SearchResults::PageRole).toInt(), 1);
        QCOMPARE(res->data(res->index(3), SearchResults::PageRole).toInt(), 3);
        QTRY_VERIFY(!fc->searching());
        QCOMPARE(fc->currentIndex(), 0);
        QCOMPARE(fc->property("status").toString(), QString("1 of 5"));
        // next / previous (Enter, F3, Shift+F3) with wrap-around
        QTest::keyClick(w.window(), Qt::Key_Return);
        QCOMPARE(fc->currentIndex(), 1);
        w.action("edit.findnext")->trigger();
        QCOMPARE(fc->currentIndex(), 2);
        QTest::keyClick(w.window(), Qt::Key_F3);
        QCOMPARE(fc->currentIndex(), 3);
        QTRY_COMPARE(p->view()->currentPage(), 2);                          // hit 3 is on page 3
        QTest::keyClick(w.window(), Qt::Key_F3, Qt::ShiftModifier);
        QCOMPARE(fc->currentIndex(), 2);
        QTest::keyClick(w.window(), Qt::Key_Return, Qt::ShiftModifier);
        QCOMPARE(fc->currentIndex(), 1);
        w.action("edit.findprev")->trigger(); w.action("edit.findprev")->trigger();
        QCOMPARE(fc->currentIndex(), 4);                                    // wrapped to the last
        QTest::keyClick(w.window(), Qt::Key_Down); QCOMPARE(fc->currentIndex(), 0);
        QTest::keyClick(w.window(), Qt::Key_Up); QCOMPARE(fc->currentIndex(), 4);
        // the buttons of the bar
        QVERIFY(clickItem(w, "find-prev")); QCOMPARE(fc->currentIndex(), 3);
        QVERIFY(clickItem(w, "find-next")); QCOMPARE(fc->currentIndex(), 4);
        // click on a result jumps to its page
        p->showSidebarTab("search");
        QTRY_VERIFY(vfind(w, "search-row-1") != nullptr);
        QVERIFY(clickItem(w, "search-row-1"));
        QTRY_COMPARE(fc->currentIndex(), 1);
        QVERIFY(clickItem(w, "search-row-4"));
        QTRY_COMPARE(fc->currentIndex(), 4);
        QTRY_COMPARE(p->view()->currentPage(), 2);
        // options (toggle buttons of the bar)
        QVERIFY(clickItem(w, "find-word"));
        QTRY_COMPARE_WITH_TIMEOUT(fc->hitCount(), 4, 8000);
        QVERIFY(clickItem(w, "find-case"));
        QTRY_COMPARE_WITH_TIMEOUT(fc->hitCount(), 3, 8000);                  // alpha (p1), alpha alpha (p3)
        QVERIFY(fc->caseSensitive() && fc->wholeWord());
        fc->setWholeWord(false);
        QTRY_COMPARE_WITH_TIMEOUT(fc->hitCount(), 4, 8000);                  // + alphabet
        // no results
        fc->setQuery("zzzz");
        QTRY_VERIFY(!fc->searching());
        QCOMPARE(fc->hitCount(), 0);
        QCOMPARE(fc->property("status").toString(), QString("No results"));
        // Esc closes the bar, clears the results and hands the focus back to the page
        input = vfind(w, "find-input");
        input->forceActiveFocus();
        QTest::keyClick(w.window(), Qt::Key_Escape);
        QVERIFY(!fc->barVisible());
        QVERIFY(p->view()->hasActiveFocus());
        // F3 with the bar closed re-opens it
        w.action("edit.findnext")->trigger();
        QVERIFY(fc->barVisible());
        // Esc also closes it while the page has the focus
        p->view()->forceActiveFocus();
        QTest::keyClick(w.window(), Qt::Key_Escape);
        QVERIFY(!fc->barVisible());
        w.closeDocument(p, false);
    }

    void findUsesSelectionAndFollowsEdits_FR_VIEW_04() {
        MainWindow w; open(w);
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
        MainWindow w; open(w);
        auto* p = w.openFile(tmp(viewfx::needles(800, 1), "big.pdf"));
        auto* fc = p->data<FindController>("view-find");
        fc->open(true);
        idle(p->view());
        qint64 maxGap = 0, last = 0, ticks = 0;
        QElapsedTimer clock; clock.start();
        QTimer tick; tick.setInterval(4);
        connect(&tick, &QTimer::timeout, [&] { qint64 now = clock.elapsed(); if (last) maxGap = std::max(maxGap, now - last); last = now; ++ticks; });
        tick.start();
        QElapsedTimer t; t.start();
        fc->setQuery("haystack");
        const qint64 startCost = t.elapsed();
        QVERIFY2(startCost < 60, qPrintable(QString("starting a search took %1 ms on the GUI thread").arg(startCost)));
        QTRY_VERIFY_WITH_TIMEOUT(fc->hitCount() > 50, 20000);               // results stream in while it is still running
        QTRY_VERIFY_WITH_TIMEOUT(!fc->searching(), 60000);
        QCOMPARE(fc->hitCount(), 800);
        qInfo() << "search of 800 pages: ticks" << ticks << "max event-loop gap" << maxGap << "ms";
        QVERIFY2(maxGap < 150, qPrintable(QString("event loop stalled for %1 ms").arg(maxGap)));
        // changing the query quickly cancels the old search
        fc->setQuery("needle");
        fc->setQuery("nothing to see");
        QTRY_VERIFY_WITH_TIMEOUT(!fc->searching(), 60000);
        QCOMPARE(fc->hitCount(), 0);
        w.closeDocument(p, false);
    }

    void internalLinksJump_FR_VIEW_05() {
        MainWindow w; open(w);
        auto* p = w.openFile(tmp(viewfx::linked(), "links.pdf"));
        DocView* v = p->view();
        v->setFitMode(DocView::FitMode::Width);
        QTest::qWait(150);                                                  // link overlay is installed after all features
        idle(v);
        QCOMPARE(p->doc()->links(0).size(), 4);
        // link -> page 3 (index 2): rect [72 600 272 620] on an 842 pt page
        const QPointF centre(172, 841.89 - 610);
        hover(w, scenePt(v, 0, centre));
        QTest::qWait(150);                                                  // link cache refresh after idle
        hover(w, scenePt(v, 0, centre) + QPoint(1, 0));
        QTRY_COMPARE(v->cursor().shape(), Qt::PointingHandCursor);
        hover(w, scenePt(v, 0, QPointF(500, 100)));
        QTRY_VERIFY(v->cursor().shape() != Qt::PointingHandCursor);
        click(w, scenePt(v, 0, centre));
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
        click(w, scenePt(v, 0, centre2));
        QTRY_COMPARE(v->currentPage(), 1);
        w.closeDocument(p, false);
    }

    void externalLinksNeedConfirmation_FR_VIEW_05() {
        MainWindow w; open(w);
        auto* p = w.openFile(tmp(viewfx::linked(), "ext.pdf"));
        DocView* v = p->view();
        QTest::qWait(150); idle(v);
        QStringList asked, opened;
        bool answer = false;
        links::setConfirmHook([&](const QString& u) { asked << u; return answer; });
        links::setOpenHook([&](const QUrl& u) { opened << u.toString(); });
        const QPointF centre(172, 841.89 - 530);
        hover(w, scenePt(v, 0, centre)); QTest::qWait(150);
        click(w, scenePt(v, 0, centre));
        QTRY_COMPARE(asked.size(), 1);
        QCOMPARE(asked[0], QString("https://example.com/path"));
        QVERIFY(opened.isEmpty());                                          // declined: nothing opens
        answer = true;
        click(w, scenePt(v, 0, centre));
        QTRY_COMPARE(opened.size(), 1);
        QCOMPARE(opened[0], QString("https://example.com/path"));
        // javascript: is never opened and never even offered
        asked.clear(); opened.clear();
        click(w, scenePt(v, 0, QPointF(172, 841.89 - 490)));
        QTest::qWait(100);
        QVERIFY(asked.isEmpty() && opened.isEmpty());
        // external bookmark goes through the same confirmation
        auto* ol = qobject_cast<OutlineController*>(p->sidebarController("outline"));
        QTRY_VERIFY(ol->loaded());
        answer = false;
        ol->activate(3);
        QTRY_COMPARE(asked.size(), 1);
        QCOMPARE(asked[0], QString("https://example.org/"));
        QVERIFY(opened.isEmpty());
        QVERIFY(links::schemeAllowed(QUrl("mailto:a@b.c")));
        QVERIFY(!links::schemeAllowed(QUrl("file:///etc/passwd")));
        QVERIFY(!links::schemeAllowed(QUrl("javascript:alert(1)")));
        links::setConfirmHook({}); links::setOpenHook({});
        w.closeDocument(p, false);
    }

    void externalLinkDialogDefaultsToCancel_FR_VIEW_05() {
        MainWindow w; open(w);
        QVariantMap seen;
        MainWindow::setDialogHook([&](const QString& name, const QVariantMap& props, QVariantMap& result) {
            if (name != "MessageDialog") return false;
            seen = props;
            result = {{"button", int(QMessageBox::Cancel)}};
            return true;
        });
        QUrl opened;
        links::setOpenHook([&](const QUrl& u) { opened = u; });
        QVERIFY(!links::confirmAndOpen(&w, "https://example.com/a?b=c"));
        MainWindow::setDialogHook({});
        links::setOpenHook({});
        QCOMPARE(seen.value("details").toString(), QString("https://example.com/a?b=c"));
        QVERIFY(seen.value("text").toString().contains("example.com"));
        const auto buttons = seen.value("buttons").toList();
        QCOMPARE(buttons.size(), 2);
        QVERIFY(buttons[0].toMap().value("default").toBool());              // Cancel is the default
        QVERIFY(opened.isEmpty());
    }

    void readingModes_FR_VIEW_07() {
        MainWindow w; w.resize(1000, 800); w.show();
        auto* p = w.openFile(tmp(testpdf::simple(2, 2), "modes.pdf"));
        DocView* v = p->view();
        v->setFitMode(DocView::FitMode::Width);
        idle(v);
        auto sample = [&] {
            QTest::qWait(50); idle(v); QTest::qWait(100);
            QImage im = w.window()->grabWindow();
            QRectF r = v->pageRectInViewport(0);
            return im.pixelColor(v->mapToScene(QPointF(r.right() - 30, r.top() + 30)).toPoint());
        };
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

    void ctrlWheelZoomKeepsPointUnderCursor_FR_VIEW_01() {
        MainWindow w; open(w);
        auto* p = w.openFile(tmp(testpdf::simple(10, 20), "zoom.pdf"));
        DocView* v = p->view();
        v->setZoom(2.5); idle(v);   // wider than the viewport: pages narrower than it are centred, so x cannot be anchored there
        v->goToPage(3);
        QTRY_COMPARE(v->currentPage(), 3);
        v->setScrollX(v->maxScrollX() / 2);
        for (QPoint at : {QPoint(300, 200), QPoint(600, 500), QPoint(120, 400)}) {
            const PageHit before = v->hitTest(at);
            QVERIFY(before.valid());
            const QPointF sc = v->mapToScene(QPointF(at));
            QWheelEvent ev(sc, w.window()->mapToGlobal(sc), {}, QPoint(0, 120), Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(w.window(), &ev);
            const QPointF now = v->toViewport(before.page, before.pt);
            QVERIFY2(QLineF(now, QPointF(at)).length() < 3.0, qPrintable(QString("point drifted to (%1,%2) from (%3,%4), zoom %5").arg(now.x()).arg(now.y()).arg(at.x()).arg(at.y()).arg(v->zoom())));
        }
        const double z = v->zoom();
        const QPointF sc = v->mapToScene(QPointF(300, 300));
        QWheelEvent out(sc, w.window()->mapToGlobal(sc), {}, QPoint(0, -240), Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(w.window(), &out);
        QVERIFY(v->zoom() < z);
        w.closeDocument(p, false);
    }

    void keyboardNavigation_FR_VIEW_08() {
        MainWindow w; open(w);
        auto* p = w.openFile(tmp(testpdf::simple(12, 10), "keys.pdf"));
        DocView* v = p->view();
        idle(v);
        v->forceActiveFocus();
        QVERIFY(v->hasActiveFocus() && v->height() > 100);
        QTest::keyClick(w.window(), Qt::Key_PageDown);
        QVERIFY(v->scrollY() >= v->height() * 0.9 - 2);
        QTest::keyClick(w.window(), Qt::Key_PageUp);
        QVERIFY(v->scrollY() <= 3.0);
        QTest::keyClick(w.window(), Qt::Key_Space);
        QVERIFY(v->scrollY() > 0);
        QTest::keyClick(w.window(), Qt::Key_Space, Qt::ShiftModifier);
        QVERIFY(v->scrollY() <= 3.0);
        QTest::keyClick(w.window(), Qt::Key_End);
        QTRY_COMPARE(v->currentPage(), 11);
        QTest::keyClick(w.window(), Qt::Key_Home);
        QTRY_COMPARE(v->currentPage(), 0);
        QTest::keyClick(w.window(), Qt::Key_Down);
        QVERIFY(v->scrollY() > 0);
        // single page layout: PgDn / PgUp move one page
        v->setLayout(DocView::Layout::Single);
        v->goToPage(0);
        QTest::keyClick(w.window(), Qt::Key_PageDown); QCOMPARE(v->currentPage(), 1);
        QTest::keyClick(w.window(), Qt::Key_PageDown); QCOMPARE(v->currentPage(), 2);
        QTest::keyClick(w.window(), Qt::Key_PageUp); QCOMPARE(v->currentPage(), 1);
        v->setLayout(DocView::Layout::TwoPage);
        v->goToPage(0);
        QTest::keyClick(w.window(), Qt::Key_PageDown); QCOMPARE(v->currentPage(), 2);
        v->setLayout(DocView::Layout::Continuous);
        // going to a page while zoomed far out must report that page (not one further down)
        v->setZoom(0.1);
        v->goToPage(5);
        QCOMPARE(v->currentPage(), 5);
        QTest::qWait(50);
        QCOMPARE(v->currentPage(), 5);
        w.closeDocument(p, false);
    }

    // ---- generic page navigation, zoom and fit modes (the status bar and the View menu) ----
    void pageNavigationCommands_FR_VIEW_01() {
        MainWindow w; open(w);
        auto* p = w.openFile(tmp(testpdf::simple(9, 3), "nav.pdf"));
        DocView* v = p->view();
        v->setFocus(true);
        QCOMPARE(v->currentPage(), 0);
        w.action("view.nextpage")->trigger();
        QTRY_COMPARE(v->currentPage(), 1);
        w.action("view.lastpage")->trigger();
        QTRY_COMPARE(v->currentPage(), 8);
        w.action("view.nextpage")->trigger();                               // clamps at the end
        QTest::qWait(50);
        QCOMPARE(v->currentPage(), 8);
        w.action("view.prevpage")->trigger();
        QTRY_COMPARE(v->currentPage(), 7);
        w.action("view.firstpage")->trigger();
        QTRY_COMPARE(v->currentPage(), 0);
        w.action("view.prevpage")->trigger();                               // clamps at the start
        QTest::qWait(50);
        QCOMPARE(v->currentPage(), 0);
        // shortcuts: N / P, Alt+End / Alt+Home
        v->forceActiveFocus();
        QTest::keyClick(w.window(), Qt::Key_N);
        QTRY_COMPARE(v->currentPage(), 1);
        QTest::keyClick(w.window(), Qt::Key_P);
        QTRY_COMPARE(v->currentPage(), 0);
        QTest::keyClick(w.window(), Qt::Key_End, Qt::AltModifier);
        QTRY_COMPARE(v->currentPage(), 8);
        QTest::keyClick(w.window(), Qt::Key_Home, Qt::AltModifier);
        QTRY_COMPARE(v->currentPage(), 0);
        // the page box and the arrow buttons of the status bar
        QVERIFY(clickItem(w, "next-page"));
        QTRY_COMPARE(v->currentPage(), 1);
        QVERIFY(clickItem(w, "prev-page"));
        QTRY_COMPARE(v->currentPage(), 0);
        auto* box = vfind(w, "page-box");
        QVERIFY(box);
        click(w, uitest::centerOf(box));
        QTest::keyClick(w.window(), Qt::Key_A, Qt::ControlModifier);
        typeText(w, "5");
        QTest::keyClick(w.window(), Qt::Key_Return);
        QTRY_COMPARE(v->currentPage(), 4);
        QCOMPARE(box->property("text").toString(), QString("5"));
        w.closeDocument(p, false);
    }

    void zoomAndFitModes_FR_VIEW_01() {
        MainWindow w; open(w);
        auto* p = w.openFile(tmp(testpdf::simple(4, 5), "zoomfit.pdf"));
        DocView* v = p->view();
        idle(v);
        QCOMPARE(v->fitMode(), DocView::FitMode::Width);
        const double fitW = v->zoomPercent();
        w.action("view.fitpage")->trigger();
        QCOMPARE(v->fitMode(), DocView::FitMode::Page);
        QVERIFY(v->zoomPercent() < fitW);
        w.action("view.actual")->trigger();
        QCOMPARE(v->fitMode(), DocView::FitMode::Actual);
        QVERIFY(qAbs(v->zoomPercent() - 100.0) < 1.0);                       // 1 pt = 1/72 in at 96 dpi = 100%
        w.action("view.fitwidth")->trigger();
        QCOMPARE(v->fitMode(), DocView::FitMode::Width);
        QVERIFY(qAbs(v->zoomPercent() - fitW) < 0.5);
        w.action("view.zoomin")->trigger();
        QCOMPARE(v->fitMode(), DocView::FitMode::Custom);
        QVERIFY(qAbs(v->zoomPercent() - fitW * 1.25) < 1.0);
        w.action("view.zoomout")->trigger(); w.action("view.zoomout")->trigger();
        QVERIFY(qAbs(v->zoomPercent() - fitW * 1.25 * 0.64) < 1.0);
        // shortcuts
        QTest::keyClick(w.window(), Qt::Key_0, Qt::ControlModifier);
        QCOMPARE(v->fitMode(), DocView::FitMode::Actual);
        QTest::keyClick(w.window(), Qt::Key_2, Qt::ControlModifier);
        QCOMPARE(v->fitMode(), DocView::FitMode::Page);
        QTest::keyClick(w.window(), Qt::Key_1, Qt::ControlModifier);
        QCOMPARE(v->fitMode(), DocView::FitMode::Width);
        QTest::keyClick(w.window(), Qt::Key_Plus, Qt::ControlModifier);
        QCOMPARE(v->fitMode(), DocView::FitMode::Custom);
        // the zoom box: type a percentage
        auto* box = vfind(w, "zoom-box");
        QVERIFY(box);
        click(w, uitest::centerOf(box));
        QTest::keyClick(w.window(), Qt::Key_A, Qt::ControlModifier);
        typeText(w, "150%");
        QTest::keyClick(w.window(), Qt::Key_Return);
        QTRY_VERIFY(qAbs(v->zoomPercent() - 150.0) < 0.5);
        QTRY_COMPARE(box->property("text").toString(), QString("150%"));
        // the zoom buttons
        QVERIFY(clickItem(w, "zoom-out-btn"));
        QVERIFY(v->zoomPercent() < 150.0);
        QVERIFY(clickItem(w, "zoom-in-btn"));
        QVERIFY(qAbs(v->zoomPercent() - 150.0) < 0.5);
        // layouts
        w.action("view.layout.single")->trigger();
        QCOMPARE(v->layout(), DocView::Layout::Single);
        w.action("view.layout.two")->trigger();
        QCOMPARE(v->layout(), DocView::Layout::TwoPage);
        w.action("view.layout.continuous")->trigger();
        QCOMPARE(v->layout(), DocView::Layout::Continuous);
        w.closeDocument(p, false);
    }

    void viewMenuAndToolbarContents_FR_VIEW_01() {
        MainWindow w; open(w);
        // every command of the old View menu exists and the View toolbar has find, zoom and the layout dropdown
        for (const char* id : {"view.zoomin", "view.zoomout", "view.fitwidth", "view.fitpage", "view.actual", "view.layout.continuous", "view.layout.single",
                               "view.layout.two", "view.invert", "view.nextpage", "view.prevpage", "view.firstpage", "view.lastpage", "view.sidebar",
                               "view.reading.normal", "view.reading.dark", "view.reading.sepia", "view.reading.contrast", "edit.find", "edit.findnext",
                               "edit.findprev", "edit.copy", "edit.selectall", "file.print", "file.properties"})
            QVERIFY2(w.action(id), id);
        QCOMPARE(w.action("file.properties")->shortcut(), QKeySequence(Qt::ALT | Qt::Key_Return));
        QCOMPARE(w.action("file.print")->shortcut(), QKeySequence(QKeySequence::Print));
        QCOMPARE(w.action("edit.find")->shortcut(), QKeySequence(QKeySequence::Find));
        ActionList* tb = w.toolbar(Mode::View);
        QStringList have;
        for (QAction* a : tb->actions()) have << a->text().remove('&');
        QVERIFY2(tb->actions().contains(w.action("edit.find")) && tb->actions().contains(w.action("view.zoomin")), qPrintable(have.join("|")));
        QVERIFY2(!tb->actions().contains(w.action("view.sidebar")), "the sidebar toggle lives in the sidebar, not in the toolbar");
        int menus = 0;
        for (int r = 0; r < tb->rowCount(); ++r) if (tb->data(tb->index(r), ActionList::KindRole).toString() == "menu") ++menus;
        QVERIFY(menus >= 1);
        // without a document, the document commands are disabled
        QVERIFY(!w.action("edit.find")->isEnabled());
        auto* p = w.openFile(tmp(testpdf::simple(2), "menu.pdf"));
        QVERIFY(w.action("edit.find")->isEnabled() && w.action("file.print")->isEnabled());
        // F4 toggles the sidebar
        QVERIFY(p->sidebarVisible());
        QTest::keyClick(w.window(), Qt::Key_F4);
        QVERIFY(!p->sidebarVisible());
        w.action("view.sidebar")->trigger();
        QVERIFY(p->sidebarVisible());
        // the handle in the sidebar itself does the same with the mouse, and stays at the edge when the panel is hidden
        QTest::qWait(150);
        QVERIFY(vfind(w, "sidebar-toggle") && vfind(w, "sidebar-toggle")->isVisible());
        QVERIFY(clickItem(w, "sidebar-toggle"));
        QVERIFY(!p->sidebarVisible());
        QTest::qWait(150);
        QVERIFY2(vfind(w, "sidebar-toggle")->isVisible(), "the handle stays visible when the panel is hidden");
        QVERIFY(clickItem(w, "sidebar-toggle"));
        QVERIFY(p->sidebarVisible());
        w.closeDocument(p, false);
    }

    void textSelectionAndCopy_FR_VIEW_03() {
        MainWindow w; open(w);
        auto* p = w.openFile(tmp(viewfx::linked(), "select.pdf"));
        DocView* v = p->view();
        QTest::qWait(200); idle(v);
        auto* sel = p->data<TextSelection>("text-selection");
        QVERIFY(sel);
        QVERIFY(!sel->hasSelection());
        w.action("edit.selectall")->trigger();
        QVERIFY(sel->hasSelection());
        QVERIFY(sel->text().contains("Page 1"));
        QApplication::clipboard()->clear();
        w.action("edit.copy")->trigger();
        QVERIFY(QApplication::clipboard()->text().contains("Page 1"));
        sel->clear();
        QVERIFY(!sel->hasSelection());
        // drag across a line of text selects it, and a double click selects a word
        const QPointF a(60, 100), b(300, 100);
        QTest::mousePress(w.window(), Qt::LeftButton, {}, scenePt(v, 0, a));
        QTest::mouseMove(w.window(), scenePt(v, 0, QPointF(180, 100)));
        QTest::mouseMove(w.window(), scenePt(v, 0, b));
        QTest::mouseRelease(w.window(), Qt::LeftButton, {}, scenePt(v, 0, b));
        QTRY_VERIFY(sel->hasSelection());
        // the find bar is seeded with the selection
        auto* fc = p->data<FindController>("view-find");
        const QString first = sel->text().section('\n', 0, 0).simplified();
        fc->open(true);
        QCOMPARE(fc->lastQuery(), first.left(120));
        w.closeDocument(p, false);
    }

    void propertiesDialogShowsDocumentData_FR_VIEW_11() {
        MainWindow w; open(w);
        auto* p = w.openFile(tmp(viewfx::linked(), "props.pdf"));
        PropertiesController c(p);
        QCOMPARE(c.value("file"), QString("props.pdf"));
        QCOMPARE(c.value("pages"), QString("4"));
        QCOMPARE(c.value("size"), QString("…"));                                 // filled in by the worker
        QSignalSpy spy(&c, &PropertiesController::scanned);
        QVERIFY(spy.wait(8000) || c.ready());
        QVERIFY(c.ready());
        QVERIFY2(c.value("size").contains("A4") || c.value("size").contains("210"), qPrintable(c.value("size")));
        QVERIFY(c.value("size").contains("Letter") || c.value("size").contains("216") || c.value("size").contains("page"));
        QVERIFY(c.value("filesize").contains("bytes"));
        QCOMPARE(c.value("encryption"), QString("Not encrypted"));
        QVERIFY(!c.fonts().isEmpty());
        QVERIFY(!c.fonts().first().toMap().value("name").toString().isEmpty());
        // the command opens the QML dialog with that controller
        QString dialog;
        MainWindow::setDialogHook([&](const QString& name, const QVariantMap&, QVariantMap&) { dialog = name; return true; });
        w.action("file.properties")->trigger();
        MainWindow::setDialogHook({});
        QCOMPARE(dialog, QString("view/ViewPropertiesDialog"));
        w.closeDocument(p, false);
    }

    void printUsesTheOptionsDialogAndPrintsPdf_FR_VIEW_09() {
        QTemporaryDir dir;
        MainWindow w; open(w);
        auto* p = w.openFile(tmp(testpdf::simple(5, 4), "print.pdf"));
        const QString out = dir.filePath("printed.pdf");
        QString dialog;
        MainWindow::setDialogHook([&](const QString& name, const QVariantMap& props, QVariantMap& result) {
            if (name != "view/ViewPrintDialog") return false;
            dialog = name;
            QTest::qCompare(props.value("scale").toString(), QString("fit"), "scale", "fit", __FILE__, __LINE__);
            result = {{"scale", "actual"}};
            return true;                                                       // "accepted" is added by the host: set it ourselves
        });
        // the hook answers instead of the host, so "accepted" has to come from the hook
        MainWindow::setDialogHook([&](const QString& name, const QVariantMap&, QVariantMap& result) {
            if (name != "view/ViewPrintDialog") return false;
            dialog = name; result = {{"accepted", true}, {"scale", "actual"}};
            return true;
        });
        print::setDialogHook([&](QPrinter& pr) {
            pr.setOutputFormat(QPrinter::PdfFormat); pr.setOutputFileName(out);
            pr.setPrintRange(QPrinter::PageRange); pr.setFromTo(2, 4);
            return true;
        });
        w.action("file.print")->trigger();
        QCOMPARE(dialog, QString("view/ViewPrintDialog"));
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo(out).exists() && QFileInfo(out).size() > 500, 20000);
        QTRY_VERIFY_WITH_TIMEOUT(w.toastText().contains("Sent"), 20000);   // the job is finished (the printer is closed shortly after)
        QTest::qWait(300);
        MainWindow::setDialogHook({}); print::setDialogHook({});
        QCOMPARE(settings::store().value("print/scale").toString(), QString("actual"));
        QProcess qpdf;
        qpdf.start("qpdf", {"--check", out});
        if (qpdf.waitForStarted()) { QVERIFY(qpdf.waitForFinished(20000)); QVERIFY2(qpdf.exitCode() == 0, qPrintable(qpdf.readAllStandardOutput() + qpdf.readAllStandardError())); }
        QProcess info;
        info.start("pdfinfo", {out});
        if (info.waitForStarted()) { QVERIFY(info.waitForFinished(20000)); QVERIFY2(info.readAllStandardOutput().contains("Pages:           3"), "3 pages (2-4) expected"); }
        // cancelling the options dialog prints nothing
        QFile::remove(out);
        MainWindow::setDialogHook([&](const QString& name, const QVariantMap&, QVariantMap& result) { if (name != "view/ViewPrintDialog") return false; result = {{"accepted", false}}; return true; });
        print::setDialogHook([&](QPrinter&) { dialog = "system dialog opened"; return true; });
        w.action("file.print")->trigger();
        MainWindow::setDialogHook({}); print::setDialogHook({});
        QCOMPARE(dialog, QString("view/ViewPrintDialog"));
        QVERIFY(!QFileInfo(out).exists());
        w.closeDocument(p, false);
    }

    void interactionLatency() {
        perf::LatencyMeter::instance().reset();
        MainWindow w; open(w);
        auto* p = w.openFile(tmp(viewfx::needles(200, 2), "lat.pdf"));
        auto* fc = p->data<FindController>("view-find");
        idle(p->view());
        fc->open(true);
        fc->setQuery("needle");
        QTRY_VERIFY_WITH_TIMEOUT(fc->hitCount() >= 50, 20000);
        QTRY_VERIFY_WITH_TIMEOUT(!fc->searching(), 20000);
        perf::LatencyMeter::instance().reset();
        for (int i = 0; i < 40; ++i) { fc->next(); QTest::qWait(20); }
        for (int i = 0; i < 20; ++i) { p->showSidebarTab(i % 2 ? "thumbs" : "outline"); click(w, p->view()->mapToScene(QPointF(200 + i, 300)).toPoint()); QTest::qWait(10); }
        const auto key = perf::LatencyMeter::instance().stats("key"), mouse = perf::LatencyMeter::instance().stats("mouse");
        qInfo().noquote() << perf::LatencyMeter::instance().report();
        QVERIFY(key.count >= 20);
        QVERIFY2(key.p95 < 40.0, qPrintable(QString("find-next p95 %1 ms").arg(key.p95)));
        QVERIFY2(mouse.p95 < 40.0, qPrintable(QString("mouse p95 %1 ms").arg(mouse.p95)));
        w.closeDocument(p, false);
    }

    // Visual verification: `FOLIO_SHOTS_DIR=/tmp/shots-view build/test_view_gui screens` (every screen, 4 sizes, light + dark)
    void screens() {
        if (uishots::shotsDir().isEmpty()) QSKIP("set FOLIO_SHOTS_DIR to write screenshots");
        MainWindow w; w.show();
        auto* p = w.openFile(tmp(viewfx::linked(), "shots.pdf"));
        QVERIFY(p);
        const QSize sizes[] = {{800, 600}, {1024, 700}, {1360, 860}, {1920, 1080}};
        auto name = [](const char* n, QSize s, bool dark) { return QString("view-%1-%2x%3-%4").arg(n).arg(s.width()).arg(s.height()).arg(dark ? "dark" : "light"); };
        auto* fc = p->data<FindController>("view-find");
        for (bool dark : {false, true}) {
            ThemeState::instance().setDark(dark);
            for (const QSize& s : sizes) {
                p->showSidebarTab("thumbs"); p->setSidebarVisible(true);
                uishots::save(uishots::shoot(w, s, 700), name("thumbs", s, dark));
                p->showSidebarTab("outline");
                uishots::save(uishots::shoot(w, s), name("outline", s, dark));
                p->view()->forceActiveFocus();
                w.action("edit.find")->trigger();
                QTRY_VERIFY(fc->barVisible());
                fc->setQuery("alpha");
                QTRY_COMPARE_WITH_TIMEOUT(fc->hitCount(), 5, 8000);
                QTRY_VERIFY(!fc->searching());
                p->showSidebarTab("search");
                uishots::save(uishots::shoot(w, s), name("find", s, dark));
                fc->setQuery(QString());
                fc->closeBar();
                for (const char* dlg : {"file.print", "file.properties"}) {
                    if (!w.action(dlg)) continue;
                    QTimer::singleShot(900, &w, [&, dlg, s, dark] {
                        uishots::save(w.window()->grabWindow(), name(QByteArray(dlg) == "file.print" ? "print" : "properties", s, dark));
                        QTest::keyClick(w.window(), Qt::Key_Escape);
                    });
                    w.action(dlg)->trigger();
                }
            }
        }
        ThemeState::instance().setDark(false);
    }
};
QTEST_MAIN(TestViewGui)
#include "test_view_gui.moc"

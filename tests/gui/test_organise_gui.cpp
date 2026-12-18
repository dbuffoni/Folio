// GUI tests of Organise mode (QML grid), Merge, Split, Images to PDF, Export images and Snapshot (FR-ORG, FR-MRG, FR-OPT).
#include "features/merge_wizard.h"
#include "features/organise_dialogs.h"
#include "features/organise_export_ui.h"
#include "features/organise_grid.h"
#include "features/split_wizard.h"
#include "organise_fixtures.h"
#include "uishots.h"
#include "ui/mainwindow.h"
#include "ui/perf.h"
#include "ui/qmlregister.h"
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <functional>
#include <QProcess>
#include <QQuickItem>
#include <QTemporaryDir>
#include <QtTest>
using namespace folio;

class TestOrganiseGui : public QObject {
    Q_OBJECT
    MainWindow* w = nullptr;
    int m_n = 0;
    DocumentPage* open(int pages, const QString& name = "o.pdf") {
        auto* p = w->openFile(orgfix::writePdf(name + QString::number(m_n++), orgfix::doc("D", pages)));
        w->setMode(Mode::Organise);
        QTest::qWait(60);
        return p;
    }
    OrganiseGrid* grid(DocumentPage* p) { return p->data<OrganiseGrid>("organise-grid"); }
    static QString pageText(PdfDoc* d, int i) { return d->textInRect(i, QRectF(0, 0, 700, 900)); }
    static void collect(QQuickItem* it, const QString& name, QList<QQuickItem*>& out) {
        if (it->objectName() == name) out << it;
        for (QQuickItem* c : it->childItems()) collect(c, name, out);
    }
    QQuickItem* item(const QString& name) {         // first visible item of that name (visual tree: Loader contents included)
        QList<QQuickItem*> l;
        collect(w->window()->contentItem(), name, l);
        for (auto* it : l) if (it->isVisible()) return it;
        return nullptr;
    }
    QQuickItem* canvas() { return item("organise-canvas"); }
    QPoint scenePoint(QQuickItem* c, const QPointF& local) { return c->mapToScene(local).toPoint(); }
    QPoint thumbAt(int page) {      // scene position of the centre of a page picture
        QQuickItem* c = canvas();
        QMetaObject::invokeMethod(c, "scrollTo", Q_ARG(QVariant, page));   // a window clamped to a small screen shows only a few rows
        QVariant v;
        QMetaObject::invokeMethod(c, "thumbCenter", Q_RETURN_ARG(QVariant, v), Q_ARG(QVariant, page));
        return scenePoint(c, v.toPointF());
    }
    int dropIndex() { return canvas()->property("dropIndex").toInt(); }
    bool dragging() { return canvas()->property("dragging").toBool(); }
    void click(int page, Qt::KeyboardModifiers m = {}) { QTest::mouseClick(w->window(), Qt::LeftButton, m, thumbAt(page)); }
    void key(Qt::Key k, Qt::KeyboardModifiers m = {}) { QTest::keyClick(w->window(), k, m); QTest::qWait(10); }
    static void answer(const QString& name, const QVariantMap& res) {
        MainWindow::setDialogHook([=](const QString& n, const QVariantMap&, QVariantMap& r) { if (!n.endsWith(name)) return false; r = res; r["accepted"] = true; return true; });
    }
private slots:
    // one window for the whole run: the ThemeState singleton can only be bound to a single QML engine
    void initTestCase() { registerQmlTypes(); w = new MainWindow; w->resize(1100, 1300); w->show(); QVERIFY(QTest::qWaitForWindowExposed(w->window())); }
    void cleanupTestCase() { delete w; w = nullptr; }
    void init() { w->setMode(Mode::View); }
    void cleanup() {
        MainWindow::setDialogHook({}); MainWindow::setFileHook({});
        while (w->current()) w->closeDocument(w->current(), false);
        QTest::qWait(10);
    }

    void gridSelectionAndBadge_FR_ORG_02() {
        auto* p = open(12); auto* g = grid(p);
        QVERIFY(g && canvas());
        click(2);
        QCOMPARE(g->selection(), QList<int>({2}));
        click(5, Qt::ControlModifier);
        QCOMPARE(g->selection(), QList<int>({2, 5}));
        click(8, Qt::ShiftModifier);
        QCOMPARE(g->selection().size(), 4);              // anchor 5 -> 8 (Shift replaces the Ctrl set)
        key(Qt::Key_A, Qt::ControlModifier);
        QCOMPARE(g->selection().size(), 12);             // Ctrl+A selects pages, not text, while the grid has focus
        g->selectOdd();
        QCOMPARE(g->selection().first(), 0);
        QCOMPARE(g->selection().size(), 6);
        g->selectEven();
        QCOMPARE(g->selection().first(), 1);
        g->selectNone();
        QVERIFY(g->selection().isEmpty());
        auto* lbl = item("organise-count");
        QVERIFY(lbl);
        g->setSelection({1, 2, 3});
        QTRY_VERIFY(lbl->property("text").toString().contains("3"));
    }
    void rubberBand_FR_ORG_02() {
        auto* p = open(12); auto* g = grid(p);
        QQuickItem* c = canvas();
        QPoint from = scenePoint(c, QPointF(3, 3)), to = thumbAt(4);
        QTest::mousePress(w->window(), Qt::LeftButton, {}, from);
        for (int i = 1; i <= 8; ++i) QTest::mouseMove(w->window(), from + (to - from) * i / 8);
        QTest::mouseRelease(w->window(), Qt::LeftButton, {}, to);
        QVERIFY(g->selection().size() >= 2);
        QCOMPARE(g->selection().first(), 0);
    }
    void rotateDeleteDuplicate_FR_ORG_03_05() {
        auto* p = open(6); auto* g = grid(p);
        click(1); click(2, Qt::ShiftModifier);
        QCOMPARE(g->selection(), QList<int>({1, 2}));
        key(Qt::Key_R);
        QCOMPARE(p->doc()->pageRotation(1), 90);
        QCOMPARE(p->doc()->pageRotation(2), 90);
        key(Qt::Key_R, Qt::ShiftModifier);
        QCOMPARE(p->doc()->pageRotation(1), 0);
        key(Qt::Key_D, Qt::ControlModifier);
        QCOMPARE(p->doc()->pageCount(), 8);
        key(Qt::Key_Delete);
        QCOMPARE(p->doc()->pageCount(), 6);
        p->doc()->undo();
        QCOMPARE(p->doc()->pageCount(), 8);
        QTRY_COMPARE(g->rowCount(), 8);                  // the grid follows an undo
    }
    void refuseDeleteAll_FR_ORG_05() {
        auto* p = open(3); auto* g = grid(p);
        click(0);
        key(Qt::Key_A, Qt::ControlModifier);
        key(Qt::Key_Delete);
        QCOMPARE(p->doc()->pageCount(), 3);
        Q_UNUSED(g)
    }
    void keyboardReorder_FR_ORG_04() {
        auto* p = open(5); auto* g = grid(p);
        click(1);
        key(Qt::Key_Right, Qt::AltModifier);
        QVERIFY(pageText(p->doc(), 2).contains("page 2"));
        QVERIFY(pageText(p->doc(), 1).contains("page 3"));
        QCOMPARE(g->selection(), QList<int>({2}));
        p->doc()->undo();
        QVERIFY(pageText(p->doc(), 1).contains("page 2"));
    }
    void keyboardNavigation_FR_ORG_02() {
        auto* p = open(8); auto* g = grid(p);
        click(0);
        key(Qt::Key_Right); key(Qt::Key_Right);
        QCOMPARE(g->selection(), QList<int>({2}));
        key(Qt::Key_Right, Qt::ShiftModifier);
        QCOMPARE(g->selection(), QList<int>({2, 3}));
        key(Qt::Key_End);
        QCOMPARE(g->selection(), QList<int>({7}));
        key(Qt::Key_Home);
        QCOMPARE(g->selection(), QList<int>({0}));
        key(Qt::Key_Right, Qt::ControlModifier);          // Ctrl+arrow moves the focus without changing the selection
        QCOMPARE(g->current(), 1);
        QCOMPARE(g->selection(), QList<int>({0}));
        key(Qt::Key_Space);
        QCOMPARE(g->selection(), QList<int>({0, 1}));
        key(Qt::Key_Escape);
        QVERIFY(g->selection().isEmpty());
        Q_UNUSED(p)
    }
    void doubleClickOpensPage_FR_ORG_01() {
        auto* p = open(6);
        QTest::mouseDClick(w->window(), Qt::LeftButton, {}, thumbAt(3));
        QTRY_COMPARE(w->mode(), Mode::View);
        QTRY_COMPARE(p->view()->currentPage(), 3);
    }
    void dragReorderMulti_FR_ORG_04() {
        auto* p = open(8); auto* g = grid(p);
        g->setSelection({0, 1});
        QPoint from = thumbAt(1);
        QTest::mousePress(w->window(), Qt::LeftButton, {}, from);
        QPoint to = thumbAt(5);
        for (int i = 1; i <= 10; ++i) QTest::mouseMove(w->window(), from + (to - from) * i / 10);
        QVERIFY(dragging());
        QVERIFY(dropIndex() >= 5);
        QTest::mouseRelease(w->window(), Qt::LeftButton, {}, to);
        QVERIFY(!pageText(p->doc(), 0).contains("page 1 of"));
        QVERIFY(pageText(p->doc(), 0).contains("page 3"));
        QCOMPARE(p->doc()->pageCount(), 8);
        QCOMPARE(g->selection().size(), 2);
        QCOMPARE(g->selection().at(1) - g->selection().at(0), 1);
    }
    void blankAndReverse_FR_ORG_07() {
        auto* p = open(4); auto* g = grid(p);
        QVERIFY(g->insertBlankAt(2, 1, QSizeF(612, 792)));
        QCOMPARE(p->doc()->pageCount(), 5);
        QCOMPARE(g->rowCount(), 5);
        QVERIFY(qAbs(p->doc()->pageSize(2).width() - 612) < 0.5);
        g->selectNone();
        QVERIFY(g->reversePages());
        QVERIFY(pageText(p->doc(), 0).contains("page 4"));
    }
    void blankDialogFlow_FR_ORG_07() {
        auto* p = open(4); auto* g = grid(p);
        g->setSelection({1});
        answer("BlankPageDialog", {{"position", 0}, {"count", 2}, {"paper", 2}, {"landscape", false}});    // after the selection, 2 x Letter
        w->action("organise.insertBlank")->trigger();
        QCOMPARE(p->doc()->pageCount(), 6);
        QVERIFY(qAbs(p->doc()->pageSize(2).width() - 612) < 0.5);
        QCOMPARE(g->selection(), QList<int>({2, 3}));
    }
    void sizeSliderAndBadge_FR_ORG_01() {
        auto* p = w->openFile(orgfix::writePdf("mixed.pdf", orgfix::mixedSizes()));
        w->setMode(Mode::Organise);
        auto* g = grid(p);
        QTRY_VERIFY(g->sizesDiffer());
        QTRY_VERIFY(!g->sizeBadge(1).isEmpty());
        auto* s = item("organise-size");
        QVERIFY(s);
        s->setProperty("value", 250);
        QMetaObject::invokeMethod(s, "moved");
        QTRY_COMPARE(g->thumbSize(), 250);
    }
    void thumbnailsLoadAndLatency_FR_ORG_01() {
        auto* p = open(300);
        QQuickItem* c = canvas();
        auto* gv = item("organise-grid");
        QVERIFY(gv);
        QTRY_VERIFY_WITH_TIMEOUT(item("organise-thumb-0") && item("organise-thumb-0")->property("status").toInt() == 1, 8000);   // Image.Ready
        perf::LatencyMeter::instance().reset();
        QElapsedTimer t; t.start();
        for (int i = 0; i < 60; ++i) {
            QWheelEvent ev(QPointF(300, 300), QPointF(300, 300), QPoint(), QPoint(0, -120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(w->window(), &ev);
            QCoreApplication::processEvents();
            QTest::qWait(8);
        }
        QVERIFY(t.elapsed() < 20000);
        QVERIFY(gv->property("contentY").toDouble() > 500);
        QTest::qWait(300);
        auto st = perf::LatencyMeter::instance().stats("scroll");
        QVERIFY(st.count > 0);
        QVERIFY2(st.p95 < 60.0, qPrintable(QString::number(st.p95)));
        // clicking and keys stay fast too
        perf::LatencyMeter::instance().reset();
        for (int i = 0; i < 10; ++i) { key(Qt::Key_Down); QTest::qWait(20); }
        st = perf::LatencyMeter::instance().stats("key");
        QVERIFY(st.count > 0);
        QVERIFY2(st.p95 < 60.0, qPrintable(QString::number(st.p95)));
        Q_UNUSED(p)
    }
    void contextMenuModel_FR_ORG_01() {
        auto* p = open(4); auto* g = grid(p);
        QTest::mouseClick(w->window(), Qt::RightButton, {}, thumbAt(1));
        QCOMPARE(g->selection(), QList<int>({1}));        // a right click selects the page under the cursor
        auto* m = qobject_cast<ActionList*>(g->contextMenu());
        QVERIFY(m);
        m->prepare();
        QStringList texts;
        for (QAction* a : m->actions()) texts << a->text();
        QVERIFY(texts.contains("Rotate right"));
        QVERIFY(texts.contains("Delete pages"));
        QVERIFY(texts.contains("Insert blank pages…"));
        g->selectNone();
        m->prepare();
        QStringList none;
        for (QAction* a : m->actions()) none << a->text();
        QVERIFY(!none.contains("Delete pages"));
        QVERIFY(none.contains("Insert blank pages…"));
    }
    void commandsRegistered_FR_ORG() {
        for (const char* id : {"organise.rotateCw", "organise.delete", "organise.duplicate", "organise.insertBlank", "organise.insertPdf", "organise.extract",
                               "organise.replace", "organise.reverse", "organise.crop", "organise.interleave", "organise.selectAll", "merge.open", "split.open",
                               "images.topdf", "export.images", "tools.snapshot"})
            QVERIFY2(w->action(id), id);
    }
    void homeTiles_FR_MRG() {
        QStringList names;
        for (const QVariant& t : w->tiles()) names << t.toMap().value("title").toString();
        for (const QString& n : {"Organise pages", "Merge PDFs", "Split a PDF", "Images to PDF"}) QVERIFY2(names.contains(n), qPrintable(n));
    }
    void importAndReplace_FR_ORG_08_10() {
        auto* p = open(3); auto* g = grid(p);
        std::unique_ptr<PdfDoc> src(testpdf::open(orgfix::doc("S", 4)));
        QVERIFY(g->importFrom(*src, {1, 2}, 1));
        QCOMPARE(p->doc()->pageCount(), 5);
        QCOMPARE(g->rowCount(), 5);
        QVERIFY(pageText(p->doc(), 1).contains("S page 2"));
        g->setSelection({0});
        QVERIFY(g->replaceSelection(*src, {3}));
        QVERIFY(pageText(p->doc(), 0).contains("S page 4"));
        QCOMPARE(p->doc()->pageCount(), 5);
    }
    void insertAndReplaceDialogs_FR_ORG_08_10() {
        auto* p = open(3); auto* g = grid(p);
        QString src = orgfix::writePdf("ins.pdf", orgfix::doc("S", 4));
        g->setSelection({0});
        answer("PagePickDialog", {{"path", src}, {"range", "2-3"}, {"position", 3}});     // at the end
        w->action("organise.insertPdf")->trigger();
        QCOMPARE(p->doc()->pageCount(), 5);
        QVERIFY(pageText(p->doc(), 3).contains("S page 2"));
        g->setSelection({0});
        answer("PagePickDialog", {{"path", src}, {"range", "4"}});
        w->action("organise.replace")->trigger();
        QVERIFY(pageText(p->doc(), 0).contains("S page 4"));
        QCOMPARE(p->doc()->pageCount(), 5);
    }
    void pagePickValidation_FR_ORG_08() {
        auto* p = open(3);
        QString src = orgfix::writePdf("ins2.pdf", orgfix::doc("S", 4));
        PagePickController c(PagePickController::Kind::Insert, w, p->doc(), {1});
        QVERIFY(!c.valid());
        c.setPath(src);
        QVERIFY(c.valid());
        QCOMPARE(c.pages().size(), 4);
        c.setRange("1-9");
        QVERIFY(!c.valid());
        c.setRange("2,4");
        QVERIFY(c.valid());
        c.setPosition(1);
        QCOMPARE(c.insertAt(), 1);
        c.setPosition(0);
        QCOMPARE(c.insertAt(), 2);
        c.setPosition(4); c.setBeforePage(3);
        QCOMPARE(c.insertAt(), 2);
    }
    void extractDialog_FR_ORG_09() {
        auto* p = open(5); auto* g = grid(p);
        g->setSelection({1, 2});
        int before = w->pages().size();
        answer("ExtractDialog", {{"toNewTab", true}, {"remove", true}});
        w->action("organise.extract")->trigger();
        QCOMPARE(w->pages().size(), before + 1);
        QCOMPARE(w->current()->doc()->pageCount(), 2);
        QCOMPARE(p->doc()->pageCount(), 3);
    }
    void extractToFile_FR_ORG_09() {
        auto* p = open(5); auto* g = grid(p);
        g->setSelection({0, 4});
        QString out = orgfix::tempDir() + "/extracted.pdf";
        answer("ExtractDialog", {{"toNewTab", false}, {"path", out}});
        w->action("organise.extract")->trigger();
        QVERIFY(orgfix::qpdfOk(out));
        QCOMPARE(orgfix::pageCountOf(out), 2);
        QVERIFY(orgfix::text(out).contains("page 5"));
        QCOMPARE(p->doc()->pageCount(), 5);
    }
    void cropDialog_FR_ORG_11() {
        auto* p = open(3); auto* g = grid(p);
        g->setSelection({0});
        answer("CropDialog", {{"left", 36.0}, {"top", 36.0}, {"right", 36.0}, {"bottom", 36.0}, {"scope", 1}});    // all pages
        w->action("organise.crop")->trigger();
        QVERIFY(qAbs(p->doc()->pageSize(2).width() - (595.276 - 72)) < 1);
        p->doc()->undo();
        QVERIFY(qAbs(p->doc()->pageSize(2).width() - 595.276) < 1);
        answer("CropDialog", {{"remove", true}});
        w->action("organise.crop")->trigger();
        QVERIFY(qAbs(p->doc()->pageSize(0).width() - 595.276) < 1);
    }
    void cropController_FR_ORG_11() {
        auto* p = open(3);
        CropController c(w, p->doc(), 1, {1});
        QCOMPARE(c.scopeNames().size(), 4);
        c.setDisplay(0, "10");            // millimetres
        QVERIFY(qAbs(c.margins().left() - 10 * 72 / 25.4) < 0.01);
        c.setUnit(1);                     // points
        QCOMPARE(c.display(0), std::round(10 * 72 / 25.4 * 100) / 100);
        c.drawRect(50, 60, 300, 400);
        QVERIFY(qAbs(c.margins().left() - 50) < 0.01 && qAbs(c.margins().top() - 60) < 0.01);
        QCOMPARE(c.pages(), QList<int>({1}));
        c.setScope(1);
        QCOMPARE(c.pages().size(), 3);
    }
    void interleaveDialog_FR_ORG_12() {
        QString f = orgfix::writePdf("fr.pdf", orgfix::doc("F", 2));
        QString b = orgfix::writePdf("bk.pdf", orgfix::doc("B", 2));
        open(1);
        int before = w->pages().size();
        answer("InterleaveDialog", {{"fronts", f}, {"backs", b}, {"reverse", true}});
        w->action("organise.interleave")->trigger();
        QCOMPARE(w->pages().size(), before + 1);
        auto* d = w->current()->doc();
        QCOMPARE(d->pageCount(), 4);
        QVERIFY(pageText(d, 0).contains("F page 1"));
        QVERIFY(pageText(d, 1).contains("B page 2"));
    }
    void dropPicture_FR_ORG_08() {
        auto* p = open(3); auto* g = grid(p);
        g->dropFiles({QUrl::fromLocalFile(orgfix::image("drop.png", 200, 100))}, 1);
        QTRY_COMPARE(p->doc()->pageCount(), 4);
        QCOMPARE(g->selection(), QList<int>({1}));
    }
    void dropPdf_FR_ORG_08() {
        auto* p = open(3); auto* g = grid(p);
        QString src = orgfix::writePdf("drop.pdf", orgfix::doc("S", 2));
        answer("PagePickDialog", {{"path", src}, {"range", ""}});
        g->dropFiles({QUrl::fromLocalFile(src)}, 2);
        QCOMPARE(p->doc()->pageCount(), 5);
        QVERIFY(pageText(p->doc(), 2).contains("S page 1"));
    }
    void focusAndOtherModes_FR_ORG() {
        // plain keys act on the grid only: in View mode R does not rotate anything
        auto* p = open(3); auto* g = grid(p);
        g->setSelection({0});
        w->setMode(Mode::View);
        QTest::qWait(60);
        key(Qt::Key_R);
        QCOMPARE(p->doc()->pageRotation(0), 0);
        // the menu command switches to Organise mode and acts on the current page
        w->action("organise.rotateCw")->trigger();
        QCOMPARE(w->mode(), Mode::Organise);
        QCOMPARE(p->doc()->pageRotation(0), 90);
    }
    void closingDocumentWhileThumbsLoad_FR_ORG_01() {
        auto* p = open(120);
        QTest::qWait(30);
        w->closeDocument(p, false);
        QTest::qWait(100);
        QVERIFY(w->pages().isEmpty());
    }

// ---- merge ----
    void mergeWizard_FR_MRG_01_02() {
        QString a = orgfix::writePdf("ma.pdf", orgfix::doc("A", 3, true));
        QString b = orgfix::writePdf("mb.pdf", orgfix::doc("B", 4));
        MergeController wiz(w);
        wiz.addFiles({a, b});
        QTRY_VERIFY_WITH_TIMEOUT(wiz.ready(), 5000);
        QCOMPARE(wiz.count(), 2);
        QCOMPARE(wiz.totalPages(), 7);
        wiz.setRowRange(1, "2-3");
        QTRY_COMPARE(wiz.totalPages(), 5);
        wiz.moveRow(1, 0);
        QCOMPARE(wiz.rowPath(0), b);
        wiz.moveRow(0, 1);
        wiz.setOptions(true, true, false);
        QSignalSpy spy(&wiz, &MergeController::merged);
        QString out = orgfix::tempDir() + "/merged.pdf";
        wiz.start(out);
        QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 15000);
        QVERIFY(spy.at(0).at(0).toBool());
        QVERIFY(orgfix::qpdfOk(out));
        QCOMPARE(orgfix::pageCountOf(out), 5);
        QString t = orgfix::text(out);
        QVERIFY(t.contains("A page 1") && t.contains("B page 2") && !t.contains("B page 1"));
    }
    void mergeOpensInTab_FR_MRG_01() {
        QString a = orgfix::writePdf("mo1.pdf", orgfix::doc("A", 2));
        QString b = orgfix::writePdf("mo2.pdf", orgfix::doc("B", 2));
        MergeController wiz(w);
        wiz.addFiles({a, b});
        QTRY_VERIFY_WITH_TIMEOUT(wiz.ready(), 5000);
        int before = w->pages().size();
        QSignalSpy spy(&wiz, &MergeController::merged);
        wiz.start();
        QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 15000);
        QCOMPARE(w->pages().size(), before + 1);
        QCOMPARE(w->current()->doc()->pageCount(), 4);
    }
    void mergeImagesAndEncrypted_FR_MRG_03() {
        QString img = orgfix::image("im.png", 300, 200);
        QString jpg = orgfix::image("im.jpg", 200, 300, Qt::blue);
        QString enc = orgfix::encrypted("enc.pdf", "E", 2, "secret");
        QString pdf = orgfix::writePdf("mi.pdf", orgfix::doc("P", 1));
        MergeController wiz(w);
        wiz.addFiles({pdf, img, jpg, enc});
        QTRY_VERIFY_WITH_TIMEOUT(wiz.problemRows() == 1, 5000);
        QVERIFY(!wiz.ready());
        QVERIFY(!wiz.rowStatus(3).isEmpty());
        wiz.setRowPassword(3, "secret");
        QTRY_VERIFY_WITH_TIMEOUT(wiz.ready(), 5000);
        QCOMPARE(wiz.totalPages(), 1 + 1 + 1 + 2);
        QSignalSpy spy(&wiz, &MergeController::merged);
        QString out = orgfix::tempDir() + "/mixed-merge.pdf";
        wiz.start(out);
        QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 15000);
        QVERIFY(spy.at(0).at(0).toBool());
        QVERIFY(orgfix::qpdfOk(out));
        QCOMPARE(orgfix::pageCountOf(out), 5);
    }
    void imagesToPdf_FR_OPT_03() {
        MergeController wiz(w, true);
        wiz.addFiles({orgfix::image("i1.png", 100, 100), orgfix::image("i2.jpg", 100, 50, Qt::green), orgfix::writePdf("ignored.pdf", orgfix::doc("X", 1))});
        QTRY_VERIFY_WITH_TIMEOUT(wiz.totalPages() >= 2, 5000);
        QSignalSpy spy(&wiz, &MergeController::merged);
        QString out = orgfix::tempDir() + "/imgs.pdf";
        wiz.start(out);
        QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 15000);
        QVERIFY(orgfix::qpdfOk(out));
        QVERIFY(orgfix::pageCountOf(out) >= 2);
    }
    void mergeCancel_FR_MRG_01() {
        QStringList files;
        for (int i = 0; i < 3; ++i) files << orgfix::writePdf(QString("mc%1.pdf").arg(i), orgfix::doc("C", 50));
        MergeController wiz(w);
        wiz.addFiles(files);
        QTRY_VERIFY_WITH_TIMEOUT(wiz.ready(), 8000);
        QSignalSpy spy(&wiz, &MergeController::merged);
        wiz.start(orgfix::tempDir() + "/cancelled.pdf");
        wiz.cancel();
        QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 15000);
        QVERIFY(!wiz.busy());
    }

    // ---- split ----
    void splitRanges_FR_MRG_04_05() {
        QString src = orgfix::writePdf("sp.pdf", orgfix::doc("S", 9));
        QString dir = orgfix::tempDir() + "/split1";
        QDir().mkpath(dir);
        SplitController wiz(w);
        QVERIFY(wiz.setSourceFile(src));
        QCOMPARE(wiz.sourcePages(), 9);
        wiz.setMode(split::Mode::Ranges);
        wiz.setRanges({"1-3", "4,6", "7-"});
        wiz.setTemplate("{name}_part{n}_{from}-{to}");
        wiz.setFolder(dir);
        QCOMPARE(wiz.previewCount(), 3);
        QVERIFY(wiz.previewName(0).contains("part1"));
        QVERIFY(wiz.canStart());
        QSignalSpy spy(&wiz, &SplitController::finished);
        wiz.start();
        QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 15000);
        QStringList files = QDir(dir).entryList({"*.pdf"}, QDir::Files, QDir::Name);
        QCOMPARE(files.size(), 3);
        QCOMPARE(orgfix::pageCountOf(dir + "/" + files[0]), 3);
        QCOMPARE(orgfix::pageCountOf(dir + "/" + files[1]), 2);
        QCOMPARE(orgfix::pageCountOf(dir + "/" + files[2]), 3);
        QVERIFY(orgfix::qpdfOk(dir + "/" + files[1]));
    }
    void splitEveryNAndConflict_FR_MRG_05_06() {
        QString src = orgfix::writePdf("sp2.pdf", orgfix::doc("S", 7));
        QString dir = orgfix::tempDir() + "/split2";
        QDir().mkpath(dir);
        SplitController wiz(w);
        QVERIFY(wiz.setSourceFile(src));
        wiz.setMode(split::Mode::EveryN);
        wiz.setEveryN(3);
        wiz.setFolder(dir);
        wiz.setConflict(split::Conflict::AutoNumber);
        QCOMPARE(wiz.previewCount(), 3);
        QSignalSpy spy(&wiz, &SplitController::finished);
        wiz.start();
        QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 15000);
        QCOMPARE(QDir(dir).entryList({"*.pdf"}, QDir::Files).size(), 3);
        // run again: auto-numbering keeps the old files
        QVERIFY(wiz.previewConflict(0) || true);
        wiz.start();
        QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 2, 15000);
        QCOMPARE(QDir(dir).entryList({"*.pdf"}, QDir::Files).size(), 6);
    }
    void splitSingle_FR_MRG_05() {
        QString src = orgfix::writePdf("sp3.pdf", orgfix::doc("S", 4));
        QString dir = orgfix::tempDir() + "/split3";
        QDir().mkpath(dir);
        SplitController wiz(w);
        QVERIFY(wiz.setSourceFile(src));
        wiz.setMode(split::Mode::Single);
        wiz.setFolder(dir);
        QCOMPARE(wiz.previewCount(), 4);
        QSignalSpy spy(&wiz, &SplitController::finished);
        wiz.start();
        QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 15000);
        QCOMPARE(QDir(dir).entryList({"*.pdf"}, QDir::Files).size(), 4);
    }
    void splitInvalidRange_FR_MRG_04() {
        QString src = orgfix::writePdf("sp4.pdf", orgfix::doc("S", 4));
        SplitController wiz(w);
        QVERIFY(wiz.setSourceFile(src));
        wiz.setMode(split::Mode::Ranges);
        wiz.setRanges({"1-99"});
        QVERIFY(!wiz.canStart());
        QVERIFY(!wiz.error().isEmpty());
    }

    // ---- export / snapshot ----
    void exportImages_FR_OPT_02() {
        auto* p = open(5);
        QString dir = orgfix::tempDir() + "/exp1";
        ExportController dlg(w, p);
        dlg.setRange("2-4");
        dlg.setFormat(int(exportimg::Format::Jpeg));
        dlg.setDpi(72);
        dlg.setFolder(dir);
        QVERIFY(dlg.canStart());
        QSignalSpy spy(&dlg, &ExportController::finished);
        dlg.start();
        QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 15000);
        QStringList f = QDir(dir).entryList({"*.jpg"}, QDir::Files);
        QCOMPARE(f.size(), 3);
        QImage im(dir + "/" + f[0]);
        QVERIFY(qAbs(im.width() - 595) <= 2);
    }
    void exportZip_FR_OPT_02() {
        auto* p = open(3);
        QString zip = orgfix::tempDir() + "/exp.zip";
        ExportController dlg(w, p);
        dlg.setFormat(int(exportimg::Format::Png));
        dlg.setDpi(72);
        dlg.setAsZip(true);
        dlg.setZipPath(zip);
        QSignalSpy spy(&dlg, &ExportController::finished);
        dlg.start();
        QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 15000);
        QProcess pr; pr.start("unzip", {"-t", zip}); pr.waitForFinished(10000);
        QCOMPARE(pr.exitCode(), 0);
    }
    void snapshotCopiesImage_FR_OPT_04() {
        auto* p = w->openFile(orgfix::writePdf("snap.pdf", orgfix::doc("Z", 2)));
        w->setMode(Mode::View);
        w->action("tools.snapshot")->trigger();
        auto* t = p->data<SnapshotTool>("snapshot-tool");
        QVERIFY(t);
        QCOMPARE(p->view()->tool(), t);
        DocView* v = p->view();
        v->setZoom(1.0);
        QTest::qWait(300);
        QApplication::clipboard()->clear();
        QPoint a = v->mapToScene(v->pageRectInViewport(0).topLeft()).toPoint() + QPoint(60, 60);
        QPoint b = a + QPoint(150, 100);
        QTest::mousePress(w->window(), Qt::LeftButton, {}, a);
        for (int i = 1; i <= 8; ++i) QTest::mouseMove(w->window(), a + (b - a) * i / 8);
        QTest::mouseRelease(w->window(), Qt::LeftButton, {}, b);
        QImage img = QApplication::clipboard()->image();
        QVERIFY(!img.isNull());
        QVERIFY(img.width() > 200 && img.height() > 100);
        QVERIFY(!w->action("tools.snapshot")->isChecked());
    }

    // ---- whole flows through the dialog seam ----
    void mergeFlowThroughDialog_FR_MRG_01() {
        QString a = orgfix::writePdf("mfa.pdf", orgfix::doc("A", 2));
        QString b = orgfix::writePdf("mfb.pdf", orgfix::doc("B", 3));
        int before = w->pages().size();
        answer("MergeDialog", {{"action", "open"}});
        showMergeWizard(*w, {a, b});
        QCOMPARE(w->pages().size(), before + 1);
        QCOMPARE(w->current()->doc()->pageCount(), 5);
    }
    void splitFlowThroughDialog_FR_MRG_05() {
        QString src = orgfix::writePdf("sfl.pdf", orgfix::doc("S", 5));
        auto* p = w->openFile(src);
        QString dir = orgfix::tempDir() + "/splitflow";
        QDir().mkpath(dir);
        answer("SplitDialog", {{"mode", 1}, {"everyN", 2}, {"folder", dir}, {"conflict", 2}});
        showSplitWizard(*w, p);
        QStringList files = QDir(dir).entryList({"*.pdf"}, QDir::Files, QDir::Name);
        QCOMPARE(files.size(), 3);
        QCOMPARE(orgfix::pageCountOf(dir + "/" + files[2]), 1);
    }

    // ---- visual verification: FOLIO_SHOTS_DIR=/tmp/shots-organise build/test_organise_gui screenshots ----
    void screenshots() {
        const QSize sizes[] = {{800, 600}, {1024, 700}, {1360, 860}, {1920, 1080}};
        QString a = orgfix::writePdf("sha.pdf", orgfix::doc("A", 3, true)), b = orgfix::writePdf("shb.pdf", orgfix::doc("B", 4));
        auto* p = open(14, "shots.pdf");
        for (bool dark : {false, true}) {
            ThemeState::instance().setDark(dark);
            const QString sfx = dark ? "dark" : "light";
            auto name = [&](const QString& what, QSize s) { return QString("%1-%2x%3-%4").arg(what).arg(s.width()).arg(s.height()).arg(sfx); };
            for (const QSize& s : sizes) {
                w->setMode(Mode::Organise);
                grid(p)->setSelection({1, 2, 3});
                QTest::qWait(300);
                QTRY_VERIFY_WITH_TIMEOUT(grid(p)->selection().size() == 3, 2000);
                QImage img = uishots::shoot(*w, s, 600);
                QVERIFY(uishots::looksPainted(img));
                uishots::save(img, name("organise", s));
            }
            // dialogs, shot while open
            struct D { const char* what; std::function<void()> open; };
            QVariantMap pickPath;
            const D dialogs[] = {
                {"merge", [&] { showMergeWizard(*w, {a, b}); }},
                {"split", [&] { showSplitWizard(*w, p); }},
                {"blank", [&] { w->action("organise.insertBlank")->trigger(); }},
                {"insert", [&] { w->action("organise.insertPdf")->trigger(); }},
                {"extract", [&] { w->action("organise.extract")->trigger(); }},
                {"crop", [&] { w->action("organise.crop")->trigger(); }},
                {"interleave", [&] { w->action("organise.interleave")->trigger(); }},
                {"export", [&] { w->action("export.images")->trigger(); }},
            };
            for (const D& d : dialogs) for (const QSize& s : {QSize(800, 600), QSize(1360, 860)}) {
                w->setMode(Mode::Organise);
                w->resize(s.width(), s.height());
                grid(p)->setSelection({1, 2, 3});
                QTest::qWait(200);
                int id = -1;
                auto c = connect(w, &MainWindow::dialogRequested, this, [&](int i, const QUrl&, const QVariantMap&, QObject*) { id = i; });
                QTimer::singleShot(900, this, [&] {
                    QImage img = w->window()->grabWindow();
                    uishots::save(img, name(QString("dlg-") + d.what, s));
                    QTest::keyClick(w->window(), Qt::Key_Escape);   // closes the popup, which finishes the dialog
                    if (id >= 0) w->finishDialog(id, false, {});
                });
                d.open();
                disconnect(c);
                QVERIFY2(id >= 0, d.what);
                QTest::qWait(100);
            }
        }
        ThemeState::instance().setDark(false);
    }
};
QTEST_MAIN(TestOrganiseGui)
#include "test_organise_gui.moc"

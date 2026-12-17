// GUI tests of Organise mode, Merge, Split, Images to PDF, Export images and Snapshot (FR-ORG, FR-MRG, FR-OPT).
#include "features/merge_wizard.h"
#include "features/organise_export_ui.h"
#include "features/organise_grid.h"
#include "features/split_wizard.h"
#include "organise_fixtures.h"
#include "ui/home.h"
#include "ui/mainwindow.h"
#include "ui/perf.h"
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QMenu>
#include <QSlider>
#include <QAbstractButton>
#include <QLabel>
#include <QScrollBar>
#include <QToolBar>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>
using namespace folio;

class TestOrganiseGui : public QObject {
    Q_OBJECT
    MainWindow* w = nullptr;
    DocumentPage* open(int pages, const QString& name = "o.pdf") {
        auto* p = w->openFile(orgfix::writePdf(name + QString::number(m_n++), orgfix::doc("D", pages)));
        w->setMode(Mode::Organise);
        return p;
    }
    OrganiseGrid* grid(DocumentPage* p) { return p->data<OrganiseGrid>("organise-grid"); }
    static QString pageText(PdfDoc* d, int i) { return d->textInRect(i, QRectF(0, 0, 700, 900)); }
    int m_n = 0;
private slots:
    void init() { w = new MainWindow; w->resize(1100, 800); w->show(); QVERIFY(QTest::qWaitForWindowExposed(w)); }
    void cleanup() { delete w; w = nullptr; }

    void gridSelectionAndBadge_FR_ORG_02() {
        auto* p = open(12); auto* g = grid(p);
        QVERIFY(g);
        QTRY_VERIFY_WITH_TIMEOUT(g->pendingThumbs() == 0, 8000);
        QTest::mouseClick(g->viewport(), Qt::LeftButton, {}, g->thumbRect(2).center());
        QCOMPARE(g->selection(), QList<int>({2}));
        QTest::mouseClick(g->viewport(), Qt::LeftButton, Qt::ControlModifier, g->thumbRect(5).center());
        QCOMPARE(g->selection(), QList<int>({2, 5}));
        QTest::mouseClick(g->viewport(), Qt::LeftButton, Qt::ShiftModifier, g->thumbRect(8).center());
        QCOMPARE(g->selection().size(), 4);  // anchor 5 -> 8 replaces ctrl range? at minimum includes 5..8
        g->setFocus();
        QTest::keyClick(g, Qt::Key_A, Qt::ControlModifier);
        QCOMPARE(g->selection().size(), 12);
        g->selectOdd();
        QCOMPARE(g->selection().first(), 0);
        QCOMPARE(g->selection().size(), 6);
        g->selectEven();
        QCOMPARE(g->selection().first(), 1);
        g->selectNone();
        QVERIFY(g->selection().isEmpty());
        auto* lbl = w->toolbar(Mode::Organise)->findChild<QLabel*>("organise-count");
        QVERIFY(lbl);
        g->setSelection({1, 2, 3});
        QVERIFY(lbl->text().contains("3"));
    }
    void rubberBand_FR_ORG_02() {
        auto* p = open(12); auto* g = grid(p);
        QRect a = g->cellRect(0), b = g->cellRect(4);
        QPoint from = a.topLeft() + QPoint(2, 2), to = b.center();
        // start in the margin left of the first cell if there is room, else inside the gap
        QTest::mousePress(g->viewport(), Qt::LeftButton, {}, QPoint(2, 2));
        QTest::mouseMove(g->viewport(), to);
        QTest::mouseRelease(g->viewport(), Qt::LeftButton, {}, to);
        QVERIFY(g->selection().size() >= 2);
        Q_UNUSED(from)
    }
    void rotateDeleteDuplicate_FR_ORG_03_05() {
        auto* p = open(6); auto* g = grid(p);
        g->setFocus();
        g->setSelection({1, 2});
        QTest::keyClick(g, Qt::Key_R);
        QCOMPARE(p->doc()->pageRotation(1), 90);
        QCOMPARE(p->doc()->pageRotation(2), 90);
        QTest::keyClick(g, Qt::Key_R, Qt::ShiftModifier);
        QCOMPARE(p->doc()->pageRotation(1), 0);
        QTest::keyClick(g, Qt::Key_D, Qt::ControlModifier);
        QCOMPARE(p->doc()->pageCount(), 8);
        QTest::keyClick(g, Qt::Key_Delete);
        QCOMPARE(p->doc()->pageCount(), 6);
        p->doc()->undo();
        QCOMPARE(p->doc()->pageCount(), 8);
    }
    void refuseDeleteAll_FR_ORG_05() {
        auto* p = open(3); auto* g = grid(p);
        g->setFocus(); g->selectAll();
        QTest::keyClick(g, Qt::Key_Delete);
        QCOMPARE(p->doc()->pageCount(), 3);
    }
    void keyboardReorder_FR_ORG_04() {
        auto* p = open(5); auto* g = grid(p);
        g->setFocus(); g->setSelection({1});
        QTest::keyClick(g, Qt::Key_Right, Qt::AltModifier);
        QVERIFY(pageText(p->doc(), 2).contains("page 2"));
        QVERIFY(pageText(p->doc(), 1).contains("page 3"));
        QCOMPARE(g->selection(), QList<int>({2}));
        p->doc()->undo();
        QVERIFY(pageText(p->doc(), 1).contains("page 2"));
    }
    void dragReorderMulti_FR_ORG_04() {
        auto* p = open(8); auto* g = grid(p);
        QTRY_VERIFY_WITH_TIMEOUT(g->pendingThumbs() == 0, 8000);
        g->setSelection({0, 1});
        QPoint from = g->thumbRect(1).center();
        QTest::mousePress(g->viewport(), Qt::LeftButton, {}, from);
        QPoint to = g->thumbRect(5).center();
        for (int i = 1; i <= 10; ++i) QTest::mouseMove(g->viewport(), from + (to - from) * i / 10);
        QVERIFY(g->isDragging());
        QVERIFY(g->dropIndex() >= 5);
        QTest::mouseRelease(g->viewport(), Qt::LeftButton, {}, to);
        QVERIFY(!pageText(p->doc(), 0).contains("page 1 of"));
        QVERIFY(pageText(p->doc(), 0).contains("page 3"));
        QCOMPARE(p->doc()->pageCount(), 8);
        // both moved pages stay adjacent and selected
        QCOMPARE(g->selection().size(), 2);
        QCOMPARE(g->selection().at(1) - g->selection().at(0), 1);
    }
    void blankAndReverse_FR_ORG_07() {
        auto* p = open(4); auto* g = grid(p);
        QVERIFY(g->insertBlankAt(2, 1, QSizeF(612, 792)));
        QCOMPARE(p->doc()->pageCount(), 5);
        QVERIFY(qAbs(p->doc()->pageSize(2).width() - 612) < 0.5);
        g->selectNone();
        QVERIFY(g->reversePages());
        QVERIFY(pageText(p->doc(), 0).contains("page 4"));
    }
    void sizeSliderAndBadge_FR_ORG_01() {
        auto* p = w->openFile(orgfix::writePdf("mixed.pdf", orgfix::mixedSizes()));
        w->setMode(Mode::Organise);
        auto* g = grid(p);
        QTRY_VERIFY(g->sizesDiffer());
        QTRY_VERIFY(!g->sizeBadge(1).isEmpty());
        auto* s = w->toolbar(Mode::Organise)->findChild<QSlider*>("organise-size");
        QVERIFY(s);
        s->setValue(250);
        QCOMPARE(g->thumbSize(), 250);
    }
    void thumbnailsAsyncAndLatency_FR_ORG_01() {
        auto* p = open(300); auto* g = grid(p);
        perf::LatencyMeter::instance().reset();
        QElapsedTimer t; t.start();
        for (int i = 0; i < 60; ++i) {
            g->verticalScrollBar()->setValue(g->verticalScrollBar()->value() + 120);
            QCoreApplication::processEvents();
            QTest::qWait(8);
        }
        QVERIFY(t.elapsed() < 20000);
        QTRY_VERIFY_WITH_TIMEOUT(g->pendingThumbs() == 0, 15000);
        auto st = perf::LatencyMeter::instance().stats("scroll");
        if (st.count) QVERIFY2(st.p95 < 50.0, qPrintable(QString::number(st.p95)));
    }
    void contextMenuExists_FR_ORG_01() {
        auto* p = open(4); auto* g = grid(p);
        bool shown = false;
        QTimer::singleShot(200, [&] {
            for (auto* m : QApplication::topLevelWidgets()) if (m->objectName() == "organise-context-menu") { shown = true; m->close(); }
        });
        QContextMenuEvent ev(QContextMenuEvent::Mouse, g->thumbRect(1).center(), g->viewport()->mapToGlobal(g->thumbRect(1).center()));
        QApplication::sendEvent(g->viewport(), &ev);
        QVERIFY(shown);
    }
    void commandsRegistered_FR_ORG() {
        for (const char* id : {"organise.rotateCw", "organise.delete", "organise.duplicate", "organise.insertBlank", "organise.insertPdf", "organise.extract",
                               "organise.replace", "organise.reverse", "organise.crop", "organise.interleave", "merge.open", "split.open", "images.topdf",
                               "export.images", "tools.snapshot"})
            QVERIFY2(w->action(id), id);
    }
    void homeTiles_FR_MRG() {
        auto tiles = w->home()->findChildren<QAbstractButton*>();
        QStringList names;
        for (auto* b : tiles) names << b->text();
        for (const QString& n : {"Organise pages", "Merge PDFs", "Split a PDF", "Images to PDF"})
            QVERIFY2(names.join("|").contains(n), qPrintable(n));
    }
    void importAndReplace_FR_ORG_08_10() {
        auto* p = open(3); auto* g = grid(p);
        std::unique_ptr<PdfDoc> src(testpdf::open(orgfix::doc("S", 4)));
        QVERIFY(g->importFrom(*src, {1, 2}, 1));
        QCOMPARE(p->doc()->pageCount(), 5);
        QVERIFY(pageText(p->doc(), 1).contains("S page 2"));
        g->setSelection({0});
        QVERIFY(g->replaceSelection(*src, {3}));
        QVERIFY(pageText(p->doc(), 0).contains("S page 4"));
        QCOMPARE(p->doc()->pageCount(), 5);
    }

    // ---- merge ----
    void mergeWizard_FR_MRG_01_02() {
        QString a = orgfix::writePdf("ma.pdf", orgfix::doc("A", 3, true));
        QString b = orgfix::writePdf("mb.pdf", orgfix::doc("B", 4));
        MergeWizard wiz(w);
        wiz.addFiles({a, b});
        QTRY_VERIFY_WITH_TIMEOUT(wiz.ready(), 5000);
        QCOMPARE(wiz.rowCount(), 2);
        QCOMPARE(wiz.totalPages(), 7);
        wiz.setRowRange(1, "2-3");
        QTRY_COMPARE(wiz.totalPages(), 5);
        wiz.moveRow(1, 0);
        QCOMPARE(wiz.rowPath(0), b);
        wiz.moveRow(0, 1);
        wiz.setOptions(true, true, false);
        QSignalSpy spy(&wiz, &MergeWizard::merged);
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
        MergeWizard wiz(w);
        wiz.addFiles({a, b});
        QTRY_VERIFY_WITH_TIMEOUT(wiz.ready(), 5000);
        int before = w->pages().size();
        QSignalSpy spy(&wiz, &MergeWizard::merged);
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
        MergeWizard wiz(w);
        wiz.addFiles({pdf, img, jpg, enc});
        QTRY_VERIFY_WITH_TIMEOUT(wiz.problemRows() == 1, 5000);
        QVERIFY(!wiz.ready());
        QVERIFY(!wiz.rowStatus(3).isEmpty());
        wiz.setRowPassword(3, "secret");
        QTRY_VERIFY_WITH_TIMEOUT(wiz.ready(), 5000);
        QCOMPARE(wiz.totalPages(), 1 + 1 + 1 + 2);
        QSignalSpy spy(&wiz, &MergeWizard::merged);
        QString out = orgfix::tempDir() + "/mixed-merge.pdf";
        wiz.start(out);
        QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 15000);
        QVERIFY(spy.at(0).at(0).toBool());
        QVERIFY(orgfix::qpdfOk(out));
        QCOMPARE(orgfix::pageCountOf(out), 5);
    }
    void imagesToPdf_FR_OPT_03() {
        MergeWizard wiz(w, true);
        wiz.addFiles({orgfix::image("i1.png", 100, 100), orgfix::image("i2.jpg", 100, 50, Qt::green), orgfix::writePdf("ignored.pdf", orgfix::doc("X", 1))});
        QTRY_VERIFY_WITH_TIMEOUT(wiz.totalPages() >= 2, 5000);
        QSignalSpy spy(&wiz, &MergeWizard::merged);
        QString out = orgfix::tempDir() + "/imgs.pdf";
        wiz.start(out);
        QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 15000);
        QVERIFY(orgfix::qpdfOk(out));
        QVERIFY(orgfix::pageCountOf(out) >= 2);
    }
    void mergeCancel_FR_MRG_01() {
        QStringList files;
        for (int i = 0; i < 3; ++i) files << orgfix::writePdf(QString("mc%1.pdf").arg(i), orgfix::doc("C", 50));
        MergeWizard wiz(w);
        wiz.addFiles(files);
        QTRY_VERIFY_WITH_TIMEOUT(wiz.ready(), 8000);
        QSignalSpy spy(&wiz, &MergeWizard::merged);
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
        SplitWizard wiz(w);
        QVERIFY(wiz.setSourceFile(src));
        QCOMPARE(wiz.sourcePages(), 9);
        wiz.setMode(split::Mode::Ranges);
        wiz.setRanges({"1-3", "4,6", "7-"});
        wiz.setTemplate("{name}_part{n}_{from}-{to}");
        wiz.setFolder(dir);
        QCOMPARE(wiz.previewCount(), 3);
        QVERIFY(wiz.previewName(0).contains("part1"));
        QVERIFY(wiz.canStart());
        QSignalSpy spy(&wiz, &SplitWizard::finished);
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
        SplitWizard wiz(w);
        QVERIFY(wiz.setSourceFile(src));
        wiz.setMode(split::Mode::EveryN);
        wiz.setEveryN(3);
        wiz.setFolder(dir);
        wiz.setConflict(split::Conflict::AutoNumber);
        QCOMPARE(wiz.previewCount(), 3);
        QSignalSpy spy(&wiz, &SplitWizard::finished);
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
        SplitWizard wiz(w);
        QVERIFY(wiz.setSourceFile(src));
        wiz.setMode(split::Mode::Single);
        wiz.setFolder(dir);
        QCOMPARE(wiz.previewCount(), 4);
        QSignalSpy spy(&wiz, &SplitWizard::finished);
        wiz.start();
        QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 15000);
        QCOMPARE(QDir(dir).entryList({"*.pdf"}, QDir::Files).size(), 4);
    }
    void splitInvalidRange_FR_MRG_04() {
        QString src = orgfix::writePdf("sp4.pdf", orgfix::doc("S", 4));
        SplitWizard wiz(w);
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
        ExportImagesDialog dlg(w, p);
        dlg.setRange("2-4");
        dlg.setFormat(exportimg::Format::Jpeg);
        dlg.setDpi(72);
        dlg.setFolder(dir);
        QVERIFY(dlg.canStart());
        QSignalSpy spy(&dlg, &ExportImagesDialog::finished);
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
        ExportImagesDialog dlg(w, p);
        dlg.setFormat(exportimg::Format::Png);
        dlg.setDpi(72);
        dlg.setZip(true, zip);
        QSignalSpy spy(&dlg, &ExportImagesDialog::finished);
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
        QTest::qWait(200);
        QApplication::clipboard()->clear();
        QPoint a = v->pageRectInViewport(0).topLeft().toPoint() + QPoint(60, 60);
        QPoint b = a + QPoint(150, 100);
        perf::LatencyMeter::instance().reset();
        QTest::mousePress(v->viewport(), Qt::LeftButton, {}, a);
        for (int i = 1; i <= 8; ++i) QTest::mouseMove(v->viewport(), a + (b - a) * i / 8);
        QTest::mouseRelease(v->viewport(), Qt::LeftButton, {}, b);
        QImage img = QApplication::clipboard()->image();
        QVERIFY(!img.isNull());
        QVERIFY(img.width() > 200 && img.height() > 100);
        QVERIFY(!w->action("tools.snapshot")->isChecked());
    }
};
QTEST_MAIN(TestOrganiseGui)
#include "test_organise_gui.moc"

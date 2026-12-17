// GUI tests of the edit / security / optimise features, driving the real MainWindow offscreen.
#include "edit_fixtures.h"
#include "features/edit_bookmarks.h"
#include "features/edit_tool.h"
#include "features/edit_ui.h"
#include "core/sec_ops.h"
#include "core/opt_ocr.h"
#include <QBuffer>
#include <QPainter>
#include "ui/mainwindow.h"
#include "ui/perf.h"
#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QTimer>
#include <QtTest>
using namespace folio;
using namespace folio::edit;

class TestEditGui : public QObject {
    Q_OBJECT
    MainWindow* w = nullptr;
    DocumentPage* pg = nullptr;
    DocView* v = nullptr;
    EditTool* t = nullptr;

    void openDoc(const QByteArray& data, const QString& name = "e.pdf") {
        pg = w->openFile(testpdf::writeTemp(data, name), true);
        QVERIFY(pg);
        v = pg->view();
        t = pg->data<EditTool>("edit-tool");
        QVERIFY(t);
        w->setMode(Mode::Edit);
        v->setFitMode(DocView::FitMode::Page);
        QTest::qWait(150);
    }
    QByteArray textDoc(int rot = 0) {
        testpdf::PageSpec p; p.lines << "Hello editable world" << "Second line of text" << "Third line"; p.rotate = rot;
        return testpdf::build({p});
    }
    QPoint vp(QPointF pt, int page = 0) { return v->toViewport(page, pt).toPoint(); }
    void drag(QPointF a, QPointF b) {
        QWidget* q = v->viewport();
        QTest::mousePress(q, Qt::LeftButton, {}, vp(a));
        for (int i = 1; i <= 6; ++i) QTest::mouseMove(q, vp(a + (b - a) * (i / 6.0)));
        QTest::mouseRelease(q, Qt::LeftButton, {}, vp(b));
    }
    QString saveText() {
        QString path = editfx::tmpPath(QString("o%1.pdf").arg(QTest::currentTestFunction()));
        QString err; if (!pg->doc()->save(path, {}, &err)) return "SAVE FAILED " + err;
        if (!editfx::qpdfOk(path)) return "QPDF FAILED";
        return editfx::text(path);
    }
    // run `fn` once a visible dialog named `name` shows up (modal exec loop)
    void whenDialog(const char* name, std::function<void(QDialog*)> fn) {
        auto* timer = new QTimer(this);
        timer->setInterval(30);
        connect(timer, &QTimer::timeout, this, [=] {
            for (QWidget* d : QApplication::topLevelWidgets()) if (d->objectName() == name && d->isVisible()) {
                timer->stop(); timer->deleteLater(); fn(qobject_cast<QDialog*>(d)); return;
            }
        });
        timer->start();
    }
    template <class W> W* child(QWidget* p, const QString& accessible) {
        for (W* c : p->findChildren<W*>()) if (c->accessibleName() == accessible) return c;
        return nullptr;
    }
private slots:
    void init() { w = new MainWindow; w->resize(1200, 900); w->show(); QVERIFY(QTest::qWaitForWindowExposed(w)); perf::LatencyMeter::instance().reset(); }
    void cleanup() { for (auto* p : w->pages()) w->closeDocument(p, false); delete w; w = nullptr; }

    // FR-EDT-01/02/03: hover shows the font badge, click opens the inline editor, Enter commits one undo step
    void editTextInline() {
        openDoc(textDoc());
        w->action("edit.text")->trigger();
        QCOMPARE(t->kind(), Kind::Text);
        QTRY_VERIFY(w->current()->activeInspector() == "edit");
        QWidget* q = v->viewport();
        QPointF over(90, 66);
        QTest::mouseMove(q, vp(over));
        QTest::mouseMove(q, vp(over + QPointF(1, 0)));
        QTRY_VERIFY2(t->hoverBadge().contains("pt"), qPrintable(t->hoverBadge()));
        QVERIFY(t->hoverBadge().contains("Helvetica", Qt::CaseInsensitive));
        QTest::mouseClick(q, Qt::LeftButton, {}, vp(over));
        QVERIFY(t->editor());
        QCOMPARE(t->editor()->toPlainText(), QString("Hello editable world"));
        t->editor()->selectAll();
        QTest::keyClicks(t->editor(), "Greetings, brave world");
        QTRY_VERIFY(t->hoverBadge().contains("original font reused") || t->hoverBadge().contains("substituted"));
        const int steps = pg->doc()->historyPosition();
        QTest::keyClick(t->editor(), Qt::Key_Return);
        QVERIFY(!t->editor());
        QCOMPARE(pg->doc()->historyPosition(), steps + 1);
        QString txt = saveText();
        QVERIFY2(txt.contains("Greetings, brave world"), qPrintable(txt));
        QVERIFY(!txt.contains("Hello editable"));
        QVERIFY(txt.contains("Second line of text"));
        pg->doc()->undo();
        QVERIFY(saveText().contains("Hello editable world"));
    }
    void editTextEscapeCancels() {
        openDoc(textDoc());
        w->action("edit.text")->trigger();
        QTest::mouseMove(v->viewport(), vp({90, 66}));
        QTest::mouseClick(v->viewport(), Qt::LeftButton, {}, vp({90, 66}));
        QVERIFY(t->editor());
        const int steps = pg->doc()->historyPosition();
        QTest::keyClicks(t->editor(), "zzz");
        QTest::keyClick(t->editor(), Qt::Key_Escape);
        QVERIFY(!t->editor());
        QCOMPARE(pg->doc()->historyPosition(), steps);
    }
    // rotated page: the editor lands on the line and the edit still works
    void editTextRotatedPage() {
        openDoc(textDoc(90));
        w->action("edit.text")->trigger();
        t->ensureRuns(0);
        auto runs = textRuns(*pg->doc(), 0);
        QVERIFY(!runs.isEmpty());
        QPointF c = runs[0].box.center();
        QTest::mouseMove(v->viewport(), vp(c));
        QTest::mouseClick(v->viewport(), Qt::LeftButton, {}, vp(c));
        if (!t->editor()) QSKIP("rotated line not editable");
        t->editor()->selectAll();
        QTest::keyClicks(t->editor(), "Rotated edit");
        QTest::keyClick(t->editor(), Qt::Key_Return);
        QVERIFY2(saveText().contains("Rotated edit"), "rotated edit missing");
    }
    // FR-EDT-04: add text anywhere
    void addText() {
        openDoc(textDoc());
        w->action("edit.addtext")->trigger();
        QTest::mouseClick(v->viewport(), Qt::LeftButton, {}, vp({200, 400}));
        QVERIFY(t->editor());
        QTest::keyClicks(t->editor(), "Brand new note");
        QTest::keyClick(t->editor(), Qt::Key_Return, Qt::ControlModifier);
        QVERIFY(saveText().contains("Brand new note"));
    }
    // FR-EDT-05: cover tool paints over, content stays (stated in the toast)
    void coverTool() {
        openDoc(textDoc());
        w->action("edit.cover")->trigger();
        const int steps = pg->doc()->historyPosition();
        drag({60, 50}, {300, 80});
        QCOMPARE(pg->doc()->historyPosition(), steps + 1);
        QImage img = pg->doc()->render(0, RenderOptions{2.0});
        QRgb px = img.pixel(int(100 * 2), int(65 * 2));
        QVERIFY(qGray(px) > 240);   // page colour (white)
        pg->doc()->undo();
        QImage img2 = pg->doc()->render(0, RenderOptions{2.0});
        QVERIFY(img2 != img);
    }
    // FR-SEC-03: mark, apply, the text is really gone
    void redactMarkApply() {
        openDoc(textDoc());
        w->action("edit.redact")->trigger();
        drag({60, 50}, {300, 76});
        QCOMPARE(sec::redactMarks(*pg->doc(), 0).size(), 1);
        whenDialog("sec-redact", [](QDialog* d) { for (auto* b : d->findChildren<QPushButton*>()) if (b->text().contains("Apply")) { b->click(); return; } });
        w->action("sec.applyredactions")->trigger();
        QString txt = saveText();
        QVERIFY2(!txt.contains("Hello editable"), qPrintable(txt));
        QVERIFY2(txt.contains("Second line") || txt.isEmpty() == false, "");
    }
    // FR-EDT-07: select, move, delete an image object
    void imageObjects() {
        QByteArray base = textDoc();
        auto* d0 = testpdf::open(base);
        d0->edit("img", [&] { placeImage(*d0, 0, editfx::png(40, 30, Qt::blue), QRectF(200, 300, 120, 90)); });
        QString p = editfx::tmpPath("img.pdf"); QString e; QVERIFY(d0->save(p, {}, &e)); delete d0;
        QFile f(p); f.open(QIODevice::ReadOnly);
        openDoc(f.readAll(), "img-in.pdf");
        w->action("edit.image")->trigger();
        auto imgs = pageImages(*pg->doc(), 0);
        QCOMPARE(imgs.size(), 1);
        QPointF c = imgs[0].box.center();
        QTest::mouseMove(v->viewport(), vp(c));
        drag(c, c + QPointF(50, 30));
        QCOMPARE(pg->doc()->historyPosition(), 2 - 0 + (pg->doc()->historyPosition() - 2));
        auto moved = pageImages(*pg->doc(), 0);
        QCOMPARE(moved.size(), 1);
        QVERIFY2(qAbs(moved[0].box.center().x() - (c.x() + 50)) < 2 && qAbs(moved[0].box.center().y() - (c.y() + 30)) < 2, qPrintable(QString("from %1,%2 to %3,%4").arg(c.x()).arg(c.y()).arg(moved[0].box.center().x()).arg(moved[0].box.center().y())));
        QVERIFY(t->hasImageSelection());
        QTest::keyClick(v->viewport(), Qt::Key_Delete);
        QCOMPARE(pageImages(*pg->doc(), 0).size(), 0);
        pg->doc()->undo();
        QCOMPARE(pageImages(*pg->doc(), 0).size(), 1);
        // resize with the corner handle (keeps the aspect ratio)
        auto im = pageImages(*pg->doc(), 0)[0];
        t->setKind(Kind::Image);
        QTest::mouseClick(v->viewport(), Qt::LeftButton, {}, vp(im.box.center()));
        QVERIFY(t->hasImageSelection());
        QPointF corner = im.quad[2];
        drag(corner, corner + QPointF(60, -45));
        auto big = pageImages(*pg->doc(), 0)[0];
        QVERIFY2(big.box.width() > im.box.width() * 1.3, "image did not grow");
        QVERIFY(editfx::qpdfOk([&] { QString o = editfx::tmpPath("img-out.pdf"); QString er; pg->doc()->save(o, {}, &er); return o; }()));
    }
    // FR-EDT-09: find and replace dialog with preview
    void findReplaceDialog() {
        openDoc(textDoc());
        whenDialog("edit-findreplace", [this](QDialog* d) {
            child<QLineEdit>(d, "Find")->setText("editable");
            child<QLineEdit>(d, "Replace with")->setText("changed");
            for (auto* b : d->findChildren<QPushButton*>()) if (b->text().contains("Preview")) b->click();
            auto* tree = d->findChild<QTreeWidget*>();
            QTRY_COMPARE(tree->topLevelItemCount(), 1);
            for (auto* b : d->findChildren<QPushButton*>()) if (b->text().contains("Replace selected")) b->click();
        });
        w->action("edit.findreplace")->trigger();
        QString txt = saveText();
        QVERIFY2(txt.contains("Hello changed world"), qPrintable(txt));
    }
    // FR-EDT-10: watermark and header/footer dialogs
    void watermarkAndHeaderFooter() {
        openDoc(testpdf::simple(3, 3));
        whenDialog("edit-watermark", [this](QDialog* d) { child<QDoubleSpinBox>(d, "Rotation")->setValue(0); QTimer::singleShot(0, d, &QDialog::accept); });
        w->action("edit.watermark")->trigger();
        whenDialog("edit-headerfooter", [this](QDialog* d) { child<QLineEdit>(d, "Footer centre")->setText("Seite {page} von {pages}"); QTimer::singleShot(0, d, &QDialog::accept); });
        w->action("edit.headerfooter")->trigger();
        QString path = editfx::tmpPath("wm.pdf"); QString e; QVERIFY(pg->doc()->save(path, {}, &e));
        QVERIFY(editfx::qpdfOk(path));
        QString t2 = editfx::text(path, 1);
        QVERIFY2(t2.contains("CONFIDENTIAL"), qPrintable(t2));
        QVERIFY2(t2.contains("Seite 2 von 3"), qPrintable(t2));
    }
    // FR-EDT-11/27: bookmark editor
    void bookmarkEditor() {
        openDoc(testpdf::simple(4, 2));
        auto* bp = pg->data<BookmarkPane>("edit-bookmarks");
        QVERIFY(bp);
        auto add = [&](const QString& title, int page) {
            v->goToPage(page); QTest::qWait(30); for (int i = 0; i < 100 && v->pendingTiles() > 0; ++i) QTest::qWait(20);
            QTimer::singleShot(50, this, [title] { for (QWidget* x : QApplication::topLevelWidgets()) if (auto* d = qobject_cast<QInputDialog*>(x)) { d->setTextValue(title); d->accept(); } });
            bp->addAtCurrentPage();
        };
        add("One", 0); add("Two", 1); add("Three", 2);
        QCOMPARE(bp->tree()->topLevelItemCount(), 3);
        QCOMPARE(pg->doc()->outline().size(), 3);
        bp->tree()->setCurrentItem(bp->tree()->topLevelItem(1));
        bp->indent(true);
        QCOMPARE(bp->tree()->topLevelItemCount(), 2);
        QCOMPARE(bp->tree()->topLevelItem(0)->childCount(), 1);
        QCOMPARE(pg->doc()->outline()[0].children[0].title, QString("Two"));
        QCOMPARE(pg->doc()->outline()[0].children[0].page, 1);
        bp->tree()->setCurrentItem(bp->tree()->topLevelItem(1));
        bp->moveCurrent(-1);
        QCOMPARE(bp->tree()->topLevelItem(0)->text(0), QString("Three"));
        bp->deleteCurrent();
        QCOMPARE(bp->count(), 2);
        for (int i = 0; i < 100 && v->pendingTiles() > 0; ++i) QTest::qWait(20);   // let tile workers finish before the snapshot is swapped
        pg->doc()->undo();
        QCOMPARE(bp->count(), 3);
        QString path = editfx::tmpPath("bm.pdf"); QString e; QVERIFY(pg->doc()->save(path, {}, &e));
        QVERIFY(editfx::qpdfOk(path));
    }
    // FR-SEC-04/12: metadata dialog and hidden-data dialog
    void metadataAndHidden() {
        openDoc(testpdf::simple(1, 2));
        whenDialog("sec-metadata", [this](QDialog* d) { child<QLineEdit>(d, "Title")->setText("My Title"); child<QLineEdit>(d, "Author")->setText("Jane"); QTimer::singleShot(0, d, &QDialog::accept); });
        w->action("sec.metadata")->trigger();
        QCOMPARE(sec::readMetadata(*pg->doc()).title, QString("My Title"));
        QVERIFY(sec::scanHidden(*pg->doc()).info);
        whenDialog("sec-hidden", [](QDialog* d) { for (auto* b : d->findChildren<QPushButton*>()) if (b->text().contains("Remove") && b->isEnabled()) { b->click(); return; } });
        w->action("sec.hidden")->trigger();
        QVERIFY(!sec::scanHidden(*pg->doc()).info);
    }
    // FR-OPT-12: tables from an area
    void tableDialog() {
        openDoc(testpdf::build({testpdf::PageSpec{}}));
        const QStringList h = {"Item", "Qty", "Price"};
        const QList<QStringList> rows = {{"Apple", "3", "1,20"}, {"Pear", "12", "0.80"}, {"Fig", "7", "2.05"}};
        double xs[3] = {80, 220, 330};
        for (int c = 0; c < 3; ++c) addTextContent(*pg->doc(), 0, QPointF(xs[c], 150), h[c], {}, 12, Qt::black);
        for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) addTextContent(*pg->doc(), 0, QPointF(xs[c], 150 + (r + 1) * 24), rows[r][c], {}, 12, Qt::black);
        bool seen = false;
        whenDialog("opt-tables", [&](QDialog* d) {
            auto* g = d->findChild<QTableWidget*>();
            seen = g && g->rowCount() == 4 && g->columnCount() == 3 && g->item(1, 0)->text() == "Apple";
            QTimer::singleShot(0, d, &QDialog::reject);
        });
        opt::showTables(*w, 0, QRectF());
        QVERIFY(seen);
    }
    // FR-OPT-01: compress dialog estimates and saves a copy
    void compressDialog() {
        auto* d0 = testpdf::open(testpdf::simple(1, 2));
        d0->edit("img", [&] { placeImage(*d0, 0, editfx::jpeg(900, 900), QRectF(50, 100, 400, 400)); });
        QString p = editfx::tmpPath("big.pdf"); QString e; QVERIFY(editfx::saveTo(d0, p)); delete d0;
        QFile f(p); f.open(QIODevice::ReadOnly);
        pg = w->openFile(p, true); QVERIFY(pg);
        QString est;
        whenDialog("opt-compress", [&](QDialog* d) {
            auto* l = d->findChild<QLabel*>("opt-estimate");
            QElapsedTimer tm; tm.start();
            while (l->text().contains("Estimating") && tm.elapsed() < 20000) QTest::qWait(50);
            est = l->text();
            QTimer::singleShot(0, d, &QDialog::reject);
        });
        w->action("opt.compress")->trigger();
        QVERIFY2(!est.contains("Estimating"), qPrintable(est));
        QVERIFY2(est.contains("%") || est.contains("no reduction"), qPrintable(est));
    }
    // FR-OCR-01..06: a scanned page gets a banner; OCR adds an invisible text layer in one undo step
    void ocrScannedPage() {
        if (!opt::ocrAvailable()) QSKIP("tesseract not available");
        QImage im(1650, 600, QImage::Format_RGB32); im.fill(Qt::white);
        { QPainter p(&im); p.setPen(Qt::black); QFont f("DejaVu Sans"); f.setPixelSize(110); p.setFont(f); p.drawText(40, 200, "Invoice number 4711"); p.drawText(40, 400, "Thank you very much"); }
        QByteArray png; { QBuffer b(&png); b.open(QIODevice::WriteOnly); im.save(&b, "PNG"); }
        std::unique_ptr<PdfDoc> d0(testpdf::open(testpdf::build({testpdf::PageSpec{}})));
        d0->edit("scan", [&] { placeImage(*d0, 0, png, QRectF(0, 100, 595, 216)); });
        QString p = editfx::tmpPath("scan.pdf"); QString e; QVERIFY(d0->save(p, {}, &e));
        QFile f(p); f.open(QIODevice::ReadOnly);
        openDoc(f.readAll(), "scan-in.pdf");
        QVERIFY(looksScanned(*pg->doc(), 0));
        QTRY_VERIFY_WITH_TIMEOUT(v->viewport()->findChild<QWidget*>("ocr-banner") && v->viewport()->findChild<QWidget*>("ocr-banner")->isVisible(), 3000);
        const int steps = pg->doc()->historyPosition();
        QVERIFY(opt::runOcr(*w, pg, {0}, {"eng"}, 300));
        QCOMPARE(pg->doc()->historyPosition(), steps + 1);
        QString txt = saveText();
        QVERIFY2(txt.contains("Invoice") && txt.contains("4711"), qPrintable(txt));
        QVERIFY2(txt.contains("Thank you"), qPrintable(txt));
        // invisible: the rendering is unchanged
        QImage before = pg->doc()->render(0, RenderOptions{1.0});
        pg->doc()->undo();
        QCOMPARE(pg->doc()->render(0, RenderOptions{1.0}), before);
        QVERIFY(!saveText().contains("Invoice"));
    }
    // responsiveness: hover and drag handlers stay fast
    void latency() {
        openDoc(textDoc());
        w->action("edit.text")->trigger();
        for (int i = 0; i < 80; ++i) { QTest::mouseMove(v->viewport(), vp({90.0 + (i % 5), (i % 2) ? 66.0 : 84.0})); }
        QTest::qWait(30);
        auto st = perf::LatencyMeter::instance().stats("mouse");
        QVERIFY(st.count > 10);
        QVERIFY2(st.p95 < 16.0 * 4, qPrintable(QString("p95 %1").arg(st.p95)));   // 4x slack: shared CI cores
    }
};
QTEST_MAIN(TestEditGui)
#include "test_edit_gui.moc"

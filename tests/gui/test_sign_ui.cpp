// Signature / initials / date / stamp UI through the real MainWindow (offscreen), with modal dialogs driven by a timer.
#include "features/fill_ctl.h"
#include "testpdf.h"
#include "ui/textselect.h"
#include <QAbstractButton>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QLineEdit>
#include <QBuffer>
#include <QDialog>
#include <QMessageBox>
#include <QListWidget>
#include <QMenu>
#include <QPainter>
#include <QProcess>
#include <QPushButton>
#include <QSlider>
#include <QTabWidget>
#include <QtTest>
using namespace folio;
using namespace folio::fillsign;

class TestSignUi : public QObject {
    Q_OBJECT
    struct Ctx { std::unique_ptr<MainWindow> w; DocumentPage* p; FillController* c; DocView* v; };
    Ctx open(int pages, const QString& name) {
        Ctx x; x.w = std::make_unique<MainWindow>(); x.w->resize(1300, 900); x.w->show();
        x.p = x.w->openFile(testpdf::writeTemp(testpdf::simple(pages, 12), name));
        x.c = controller(x.p); x.v = x.p->view();
        x.w->setMode(Mode::FillSign);
        x.v->setFitMode(DocView::FitMode::Width);
        QTest::qWait(150);
        return x;
    }
    static QPoint vp(DocView* v, int page, const QPointF& pt) { return v->toViewport(page, pt).toPoint(); }
    static double p95(QVector<double> v) { std::sort(v.begin(), v.end()); return v.isEmpty() ? 0 : v[int(v.size() * 0.95)]; }
    /// Calls `handler` for every modal widget that shows up while the test code runs a nested event loop (dialog exec()).
    struct Dialogs {
        QTimer t; std::function<void(QWidget*)> h;
        explicit Dialogs(std::function<void(QWidget*)> fn) : h(std::move(fn)) {
            QObject::connect(&t, &QTimer::timeout, [this] { if (QWidget* m = QApplication::activeModalWidget()) h(m); });
            t.start(15);
        }
    };
    static void clickButton(QWidget* d, const char* name) { auto* b = d->findChild<QAbstractButton*>(name); QVERIFY2(b, name); b->click(); }
    static void resetDb() { for (auto& s : db().signatures()) db().removeSignature(s.id); for (auto& s : db().stamps()) db().removeStamp(s.id); }
    static QByteArray pngOf(const QImage& im) { QByteArray b; QBuffer buf(&b); buf.open(QIODevice::WriteOnly); im.save(&buf, "PNG"); return b; }
    static QRectF ink(const QImage& im) {
        int x0 = im.width(), y0 = im.height(), x1 = -1, y1 = -1;
        for (int y = 0; y < im.height(); ++y) for (int x = 0; x < im.width(); ++x)
            if (qGray(im.pixel(x, y)) < 200) { x0 = qMin(x0, x); x1 = qMax(x1, x); y0 = qMin(y0, y); y1 = qMax(y1, y); }
        return x1 < 0 ? QRectF() : QRectF(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
    }
private slots:
    void initTestCase() { qputenv("FOLIO_DATA_DIR", QDir::tempPath().toUtf8() + "/folio-sign-test"); QDir(QDir::tempPath() + "/folio-sign-test").removeRecursively(); }

    void firstUseOpensCreationThenPlaces_FR_STM_09_03_12() {
        resetDb();
        auto x = open(1, "sign1.pdf");
        QVERIFY(x.w->action("sign.sign"));
        int dialogs = 0, notes = 0;
        Dialogs d([&](QWidget* m) {
            if (m->objectName() == "sig-dialog") {
                ++dialogs;
                m->findChild<QTabWidget*>("sig-tabs")->setCurrentIndex(1);
                m->findChild<QLineEdit*>("sig-type-text")->setText("Ada Lovelace");
                m->findChild<QCheckBox*>("sig-default")->setChecked(true);
                clickButton(m, "sig-save");
            } else if (m->objectName() == "sig-note") { ++notes; static_cast<QDialog*>(m)->accept(); }
        });
        x.w->action("sign.sign")->trigger();
        QCOMPARE(dialogs, 1);
        QCOMPARE(notes, 1);                                           // FR-STM-12: shown the first time
        QCOMPARE(db().signatures().size(), 1);
        QVERIFY(db().signatures()[0].isDefault);
        QCOMPARE(db().signatures()[0].source, QString("typed"));
        QVERIFY(x.c->place->active());
        QVERIFY(x.v->tool() == x.c->place);
        // ghost follows the pointer, click drops, Enter places
        QSizeF ps = x.p->doc()->pageSize(0);
        QTest::mouseMove(x.v->viewport(), vp(x.v, 0, QPointF(ps.width() * 0.5, ps.height() * 0.5)));
        QVERIFY(!x.c->place->placed());
        QTest::mouseClick(x.v->viewport(), Qt::LeftButton, {}, vp(x.v, 0, QPointF(ps.width() * 0.6, ps.height() * 0.8)));
        QVERIFY(x.c->place->placed());
        QTest::keyClick(x.v, Qt::Key_Return);
        QVERIFY(!x.c->place->active());
        QCOMPARE(x.p->doc()->undoLabel(), QString("Place signature"));
        auto st = sign::stampsOnPage(*x.p->doc(), 0);
        QCOMPARE(st.size(), 1);
        QVERIFY(qAbs(st[0].rect.center().x() - ps.width() * 0.6) < 2);
        // second use: default signature straight away, no dialog, no note
        x.w->action("sign.sign")->trigger();
        QCOMPARE(dialogs, 1); QCOMPARE(notes, 1);
        QVERIFY(x.c->place->active());
        QTest::keyClick(x.v, Qt::Key_Escape);                        // Esc cancels
        QVERIFY(!x.c->place->active());
        QCOMPARE(sign::stampsOnPage(*x.p->doc(), 0).size(), 1);
        // renders in another viewer
        QString out = QDir::tempPath() + "/sign-ui1.pdf"; QString err;
        QVERIFY(x.p->doc()->save(out, {}, &err));
        QProcess q; q.start("qpdf", {"--check", out}); q.waitForFinished();
        QCOMPARE(q.exitCode(), 0);
        QProcess pp; pp.start("pdftoppm", {"-r", "72", "-png", "-singlefile", out, out + ".r"}); pp.waitForFinished();
        QImage im(out + ".r.png");
        QRectF r = st[0].rect;
        QVERIFY(!ink(im.copy(r.toRect().adjusted(-4, -4, 4, 4))).isNull());
    }
    void drawSignatureWithUndoClearColour_FR_STM_01_02() {
        resetDb();
        auto x = open(1, "sign2.pdf");
        Dialogs d([&](QWidget* m) {
            if (m->objectName() != "sig-dialog") return;
            auto* pad = m->findChild<QWidget*>("sig-pad");
            QVERIFY(pad);
            // stroke 1, stroke 2, undo -> one stroke left; clear -> none; then draw two strokes again
            auto stroke = [&](int y) {
                QTest::mousePress(pad, Qt::LeftButton, {}, QPoint(30, y));
                for (int i = 1; i < 30; ++i) QTest::mouseMove(pad, QPoint(30 + i * 8, y + int(20 * std::sin(i / 3.0))));
                QTest::mouseRelease(pad, Qt::LeftButton, {}, QPoint(270, y));
            };
            auto* save = m->findChild<QPushButton*>("sig-save");
            QVERIFY(!save->isEnabled());
            stroke(60); stroke(100);
            QVERIFY(save->isEnabled());
            clickButton(m, "sig-undo");
            clickButton(m, "sig-clear");
            QVERIFY(!save->isEnabled());
            stroke(60); stroke(100);
            clickButton(m, "sig-ink-blue");
            m->findChild<QLineEdit*>("sig-name")->setText("My scribble");
            clickButton(m, "sig-save");
        });
        QString id = createSignatureDialog(x.w.get(), "signature");
        QVERIFY(!id.isEmpty());
        auto r = db().signature(id);
        QVERIFY(r);
        QCOMPARE(r->name, QString("My scribble"));
        QCOMPARE(r->source, QString("drawn"));
        QVERIFY(r->svg.contains("<path"));
        QVERIFY(!r->png.isEmpty());
        sign::Art a = artFor(*r);
        QVERIFY(!a.isEmpty() && a.shapes.size() == 2);
        QVERIFY(a.shapes[0].color.blue() > a.shapes[0].color.red());   // blue ink
    }
    void imageSignatureWithBackgroundRemoval_FR_STM_02() {
        resetDb();
        auto x = open(1, "sign3.pdf");
        QImage im(200, 100, QImage::Format_ARGB32); im.fill(Qt::white);
        QPainter p(&im); p.setPen(QPen(Qt::black, 5)); p.drawLine(30, 80, 100, 20); p.drawLine(100, 20, 170, 80); p.end();
        QString f = QDir::tempPath() + "/sig-img.png"; im.save(f);
        Dialogs d([&](QWidget* m) {
            if (m->objectName() != "sig-dialog") return;
            m->findChild<QTabWidget*>("sig-tabs")->setCurrentIndex(2);
            auto* save = m->findChild<QPushButton*>("sig-save");
            QVERIFY(!save->isEnabled());
            m->findChild<QLineEdit*>("sig-image-path")->setText(f);
            QVERIFY(save->isEnabled());
            m->findChild<QSlider*>("sig-threshold")->setValue(200);
            clickButton(m, "sig-save");
        });
        QString id = createSignatureDialog(x.w.get(), "initials");
        auto r = db().signature(id);
        QVERIFY(r);
        QCOMPARE(r->kind, QString("initials"));
        QCOMPARE(r->source, QString("image"));
        QVERIFY(r->svg.isEmpty());
        QImage saved = QImage::fromData(r->png);
        QVERIFY(!saved.isNull());
        QVERIFY(saved.hasAlphaChannel());
        QCOMPARE(qAlpha(saved.pixel(saved.width() - 1, 0)) < 255, true);   // corner background became transparent
        QVERIFY(saved.width() < 3 * 200);                                  // cropped
        sign::Art a = artFor(*r);
        QVERIFY(a.isRaster());
        QCOMPARE(sign::stampsOnPage(*x.p->doc(), 0).size(), 0);
    }
    void handlesMoveResizeRotateAndPages_FR_STM_03_04() {
        resetDb();
        sign::SignatureRec rec; rec.name = "S"; rec.kind = "signature"; rec.source = "typed";
        sign::Art a = sign::fromText("Zed", sign::handwritingFonts().first(), Qt::black, 40);
        rec.svg = sign::toSvg(a); rec.png = pngOf(sign::rasterize(a, 3)); rec.width = a.size.width(); rec.height = a.size.height();
        QString id = db().addSignature(rec);
        db().setNote("visual-signature-note", "1");
        auto x = open(4, "sign4.pdf");
        beginSignature(x.c, id);
        QSizeF ps = x.p->doc()->pageSize(0);
        QTest::mouseClick(x.v->viewport(), Qt::LeftButton, {}, vp(x.v, 0, QPointF(ps.width() * 0.7, ps.height() * 0.85)));
        QVERIFY(x.c->place->placed());
        QRectF r0 = x.c->place->current().rect;
        // move
        QPoint c = vp(x.v, 0, r0.center());
        QTest::mousePress(x.v->viewport(), Qt::LeftButton, {}, c);
        QTest::mouseMove(x.v->viewport(), c + QPoint(-40, -30));
        QTest::mouseRelease(x.v->viewport(), Qt::LeftButton, {}, c + QPoint(-40, -30));
        QRectF r1 = x.c->place->current().rect;
        QVERIFY(r1.center().x() < r0.center().x() - 20);
        // resize via corner keeps the aspect ratio
        QPoint corner = vp(x.v, 0, r1.bottomRight());
        QTest::mousePress(x.v->viewport(), Qt::LeftButton, {}, corner);
        QTest::mouseMove(x.v->viewport(), corner + QPoint(40, 40));
        QTest::mouseRelease(x.v->viewport(), Qt::LeftButton, {}, corner + QPoint(40, 40));
        QRectF r2 = x.c->place->current().rect;
        QVERIFY(r2.width() > r1.width() * 1.1);
        QVERIFY(qAbs(r2.width() / r2.height() - r1.width() / r1.height()) < 0.01);
        // rotate via the top handle
        QPointF cen = r2.center();
        QPoint top = vp(x.v, 0, QPointF(cen.x(), r2.top() - 18 / x.v->zoom()));
        QPoint side = vp(x.v, 0, QPointF(cen.x() + 80, cen.y()));
        QTest::mousePress(x.v->viewport(), Qt::LeftButton, {}, top);
        QTest::mouseMove(x.v->viewport(), side);
        QTest::mouseRelease(x.v->viewport(), Qt::LeftButton, {}, side);
        QVERIFY2(qAbs(x.c->place->current().rotation - 90) < 8, qPrintable(QString::number(x.c->place->current().rotation)));
        // arrows nudge
        QRectF before = x.c->place->current().rect;
        QTest::keyClick(x.v, Qt::Key_Left);
        QVERIFY(qAbs(x.c->place->current().rect.left() - before.left() + 1) < 0.01);
        // apply to every page: one undo step, one stamp per page
        auto* scope = x.v->viewport()->findChild<QComboBox*>("sign-scope");
        QVERIFY(scope);
        scope->setCurrentIndex(1);
        int steps = x.p->doc()->historyPosition();
        QTest::keyClick(x.v, Qt::Key_Return);
        QCOMPARE(x.p->doc()->historyPosition(), steps + 1);
        for (int pg = 0; pg < 4; ++pg) QCOMPARE(sign::stampsOnPage(*x.p->doc(), pg).size(), 1);
        x.p->doc()->undo();
        for (int pg = 0; pg < 4; ++pg) QCOMPARE(sign::stampsOnPage(*x.p->doc(), pg).size(), 0);
        // page list
        beginSignature(x.c, id);
        QTest::mouseClick(x.v->viewport(), Qt::LeftButton, {}, vp(x.v, 0, QPointF(300, 700)));
        scope->setCurrentIndex(2);
        x.v->viewport()->findChild<QLineEdit*>("sign-pages")->setText("2,4");
        QTest::keyClick(x.v, Qt::Key_Return);
        QCOMPARE(sign::stampsOnPage(*x.p->doc(), 0).size(), 1);       // the current page is always included
        QCOMPARE(sign::stampsOnPage(*x.p->doc(), 1).size(), 1);
        QCOMPARE(sign::stampsOnPage(*x.p->doc(), 2).size(), 0);
        QCOMPARE(sign::stampsOnPage(*x.p->doc(), 3).size(), 1);
    }
    void ghostLatency_FR_STM_03() {
        resetDb();
        auto x = open(1, "sign5.pdf");
        auto art = sign::fromText("Latency Test", sign::handwritingFonts().first(), Qt::black, 40);
        beginStamp(x.c, art, "Stamp", "x");
        QVector<double> t;
        for (int i = 0; i < 100; ++i) {
            QElapsedTimer tm; tm.start();
            QTest::mouseMove(x.v->viewport(), QPoint(200 + i * 3, 300 + i));
            QCoreApplication::processEvents();
            t << tm.nsecsElapsed() / 1e6;
        }
        QVERIFY2(p95(t) < 16.0, qPrintable(QString::number(p95(t))));
        QTest::keyClick(x.v, Qt::Key_Escape);
    }
    void dateAndBuiltinStamps_FR_STM_05_06_08() {
        resetDb();
        auto x = open(1, "sign6.pdf");
        for (const char* id : {"stamp.approved", "stamp.rejected", "stamp.draft", "stamp.confidential", "stamp.paid", "stamp.copy", "stamp.final", "stamp.notapproved", "stamp.check", "stamp.cross", "stamp.dot", "sign.date.iso", "sign.date.dmy", "sign.date.mdy", "sign.date.long"})
            QVERIFY2(x.w->action(id), id);
        QSizeF ps = x.p->doc()->pageSize(0);
        x.w->action("stamp.approved")->trigger();
        QVERIFY(x.c->place->active());
        QTest::mouseClick(x.v->viewport(), Qt::LeftButton, {}, vp(x.v, 0, QPointF(150, 200)));
        QTest::keyClick(x.v, Qt::Key_Return);
        QCOMPARE(x.p->doc()->undoLabel(), QString("Place stamp"));
        x.w->action("sign.date.dmy")->trigger();
        QTest::mouseClick(x.v->viewport(), Qt::LeftButton, {}, vp(x.v, 0, QPointF(300, 400)));
        double h1 = x.c->place->current().rect.height();
        QTest::keyClick(x.v, Qt::Key_Return);
        QCOMPARE(x.p->doc()->undoLabel(), QString("Insert date"));
        auto st = sign::stampsOnPage(*x.p->doc(), 0);
        QCOMPARE(st.size(), 2);
        QCOMPARE(st[1].contents, QDate::currentDate().toString("dd/MM/yyyy"));
        QVERIFY(h1 > 6 && h1 < 40);
        // click on the Date button uses the remembered format
        x.w->action("sign.date")->trigger();
        QTest::mouseClick(x.v->viewport(), Qt::LeftButton, {}, vp(x.v, 0, QPointF(300, 500)));
        QTest::keyClick(x.v, Qt::Key_Return);
        QCOMPARE(sign::stampsOnPage(*x.p->doc(), 0).last().contents, QDate::currentDate().toString("dd/MM/yyyy"));
        x.w->action("stamp.check")->trigger();
        QTest::mouseClick(x.v->viewport(), Qt::LeftButton, {}, vp(x.v, 0, QPointF(100, 100)));
        QTest::keyClick(x.v, Qt::Key_Return);
        QCOMPARE(sign::stampsOnPage(*x.p->doc(), 0).size(), 4);
        QString out = QDir::tempPath() + "/sign-ui6.pdf"; QString err;
        QVERIFY(x.p->doc()->save(out, {}, &err));
        QProcess q; q.start("qpdf", {"--check", out}); q.waitForFinished();
        QCOMPARE(q.exitCode(), 0);
        Q_UNUSED(ps);
    }
    void customTextStampLibrary_FR_STM_07() {
        resetDb();
        auto x = open(1, "sign7.pdf");
        Dialogs d([&](QWidget* m) {
            if (m->objectName() == "stamp-text-dialog") {
                m->findChild<QLineEdit*>("stamp-text")->setText("RECEIVED");
                clickButton(m, "stamp-save");
            }
        });
        createTextStampDialog(x.w.get());
        QCOMPARE(db().stamps().size(), 1);
        QCOMPARE(db().stamps()[0].name, QString("RECEIVED"));
        QCOMPARE(db().stamps()[0].kind, QString("text"));
        QVERIFY(!db().stamps()[0].png.isEmpty());
        db().addStamp([] { sign::StampRec r; r.name = "Second"; r.kind = "text"; r.payload = QJsonObject{{"text", "SECOND"}}; return r; }());
        // the stamp menu lists custom stamps and placing one works
        auto* menu = x.w->findChild<QMenu*>("sign-stamp-menu");
        QVERIFY(menu);
        emit menu->aboutToShow();
        QStringList names; for (auto* a : menu->actions()) names << a->text();
        QVERIFY2(names.contains("RECEIVED") && names.contains("Second"), qPrintable(names.join("|")));
        for (auto* a : menu->actions()) if (a->text() == "RECEIVED") a->trigger();
        QVERIFY(x.c->place->active());
        QTest::mouseClick(x.v->viewport(), Qt::LeftButton, {}, vp(x.v, 0, QPointF(200, 300)));
        QTest::keyClick(x.v, Qt::Key_Return);
        QCOMPARE(sign::stampsOnPage(*x.p->doc(), 0).size(), 1);
        QCOMPARE(sign::stampsOnPage(*x.p->doc(), 0)[0].contents, QString("RECEIVED"));
        // manage: rename, reorder, delete
        Dialogs m([&](QWidget* w) {
            if (w->objectName() != "stamp-manage") return;
            auto* list = w->findChild<QListWidget*>("stamp-list");
            QVERIFY(list && list->count() == 2);
            list->setCurrentRow(1);
            clickButton(w, "stamp-up");
            QCOMPARE(list->item(0)->text(), QString("Second"));
            list->setCurrentRow(1);
            clickButton(w, "stamp-delete");
            QCOMPARE(list->count(), 1);
            static_cast<QDialog*>(w)->accept();
        });
        manageStampsDialog(x.w.get());
        QCOMPARE(db().stamps().size(), 1);
        QCOMPARE(db().stamps()[0].name, QString("Second"));
    }
    void stampFromSelection_FR_STM_07() {
        resetDb();
        auto x = open(1, "sign8.pdf");
        auto* sel = x.p->data<TextSelection>("text-selection");
        QVERIFY(sel);
        x.w->action("stamp.newselection")->trigger();                 // nothing selected: no stamp, a hint only
        QCOMPARE(db().stamps().size(), 0);
        sel->selectAll();
        x.w->action("stamp.newselection")->trigger();
        QCOMPARE(db().stamps().size(), 1);
        QCOMPARE(db().stamps()[0].kind, QString("selection"));
        QVERIFY(!QImage::fromData(db().stamps()[0].png).isNull());
    }
    void manageSignatures_FR_STM_01() {
        resetDb();
        auto x = open(1, "sign9.pdf");
        for (const char* n : {"One", "Two"}) {
            sign::SignatureRec r; r.name = n; r.kind = "signature"; r.source = "typed";
            auto a = sign::fromText(n, sign::handwritingFonts().first(), Qt::black, 40);
            r.svg = sign::toSvg(a); r.png = pngOf(sign::rasterize(a, 3)); r.width = a.size.width(); r.height = a.size.height();
            db().addSignature(r);
        }
        QVERIFY(db().signatures()[0].isDefault);
        Dialogs m([&](QWidget* w) {
            if (w->objectName() != "sig-manage") return;
            auto* list = w->findChild<QListWidget*>("sig-list");
            QCOMPARE(list->count(), 2);
            list->setCurrentRow(1);
            clickButton(w, "sig-make-default");
            static_cast<QDialog*>(w)->accept();
        });
        manageSignaturesDialog(x.w.get());
        QCOMPARE(db().defaultSignature("signature")->name, QString("Two"));
        // the Sign menu lists the library
        auto* menu = x.w->findChild<QMenu*>("sign-menu");
        QVERIFY(menu);
        emit menu->aboutToShow();
        QStringList names; for (auto* a : menu->actions()) names << a->text();
        QVERIFY2(names.contains("Two (default)") && names.contains("One"), qPrintable(names.join("|")));
    }
};
QTEST_MAIN(TestSignUi)
#include "test_sign_ui.moc"

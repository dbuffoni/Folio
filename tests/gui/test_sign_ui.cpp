// Signature / initials / date / stamp UI through the real Qt Quick MainWindow (offscreen). Modal QML dialogs run in a nested
// event loop, so a timer drives them by clicking their real items.
#include "features/fill_ctl.h"
#include "fillsign_ui.h"
#include "testpdf.h"
#include "ui/actionlist.h"
#include "ui/qmlregister.h"
#include "ui/textselect.h"
#include <QBuffer>
#include <QPainter>
#include <QProcess>
#include <QtTest>
using namespace folio;
using namespace folio::fillsign;

class TestSignUi : public QObject {
    Q_OBJECT
    struct Ctx { MainWindow* w; DocumentPage* p; FillController* c; DocView* v; };
    std::unique_ptr<MainWindow> m_win;
    Ctx open(int pages, const QString& name) {
        Ctx x; x.w = m_win.get();
        for (auto* pg : x.w->pages()) x.w->closeDocument(pg, false);
        x.w->resize(1500, 1300);
        x.p = x.w->openFile(testpdf::writeTemp(testpdf::simple(pages, 12), name));
        x.c = controller(x.p); x.v = x.p->view();
        x.w->setMode(Mode::FillSign);
        x.v->setFitMode(DocView::FitMode::Width);
        QTest::qWait(250);
        return x;
    }
    static QPoint vp(DocView* v, int page, const QPointF& pt) { return v->mapToScene(v->toViewport(page, pt)).toPoint(); }
    static QWindow* W(Ctx& x) { return x.w->window(); }
    static double p95(QVector<double> v) { std::sort(v.begin(), v.end()); return v.isEmpty() ? 0 : v[int(v.size() * 0.95)]; }
    /// Runs `fn` once each time the QML dialog `name` becomes visible (while the test code sits in the dialog's nested loop).
    struct Dialogs {
        MainWindow& w; QString name; std::function<void()> fn; QTimer t; bool active = false; int count = 0;
        Dialogs(MainWindow& win, const QString& n, std::function<void()> f) : w(win), name(n), fn(std::move(f)) {
            QObject::connect(&t, &QTimer::timeout, [this] {
                // dialogs are Popups (not Items): watch a known item inside instead
                static const QHash<QString, QString> probe{{"sig-dialog", "sig-tab-draw"}, {"stamp-text-dialog", "stamp-text"}, {"stamp-manage", "stamp-list"}, {"sig-manage", "sig-list"}};
                bool v = fstest::vis(w, probe.value(name, name)) != nullptr;
                if (v && !active) { active = true; ++count; QTimer::singleShot(30, [this] { fn(); }); }
                else if (!v) active = false;
            });
            t.start(15);
        }
    };
    bool clickN(MainWindow& w, const char* name) { bool ok = fstest::click(w, name); if (!ok) qWarning("not clickable: %s", name); return ok; }
    static void setText(MainWindow& w, const char* name, const QString& text) {
        auto* it = fstest::vis(w, name); QVERIFY2(it, name);
        it->setProperty("text", text);
        QMetaObject::invokeMethod(it, "textEdited");
    }
    static void resetDb() { db().setNote("visual-signature-note", ""); for (auto& s : db().signatures()) db().removeSignature(s.id); for (auto& s : db().stamps()) db().removeStamp(s.id); }
    static QByteArray pngOf(const QImage& im) { QByteArray b; QBuffer buf(&b); buf.open(QIODevice::WriteOnly); im.save(&buf, "PNG"); return b; }
    static QRectF ink(const QImage& im) {
        int x0 = im.width(), y0 = im.height(), x1 = -1, y1 = -1;
        for (int y = 0; y < im.height(); ++y) for (int x = 0; x < im.width(); ++x)
            if (qGray(im.pixel(x, y)) < 200) { x0 = qMin(x0, x); x1 = qMax(x1, x); y0 = qMin(y0, y); y1 = qMax(y1, y); }
        return x1 < 0 ? QRectF() : QRectF(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
    }
    static ActionList* menuOf(MainWindow& w, const char* name) { auto* m = w.findChild<ActionList*>(name); return m; }
    static QStringList namesOf(ActionList* m) { QStringList n; for (auto* a : m->actions()) n << a->text(); return n; }
private slots:
    void initTestCase() { registerQmlTypes(); m_win = std::make_unique<MainWindow>(); m_win->resize(1500, 1300); m_win->show(); }
    void cleanupTestCase() { MainWindow::setDialogHook(nullptr); m_win.reset(); }
    void cleanup() { MainWindow::setDialogHook(nullptr); }

    void firstUseOpensCreationThenPlaces_FR_STM_09_03_12() {
        resetDb();
        auto x = open(1, "sign1.pdf");
        QVERIFY(x.w->action("sign.sign"));
        int notes = 0;
        MainWindow::setDialogHook([&](const QString& n, const QVariantMap&, QVariantMap& res) {
            if (n != "MessageDialog") return false;
            ++notes; res["accepted"] = true; return true;                  // the one-time "visual signature" note
        });
        Dialogs d(*x.w, "sig-dialog", [&] {
            clickN(*x.w, "sig-tab-type");
            setText(*x.w, "sig-type-text", "Ada Lovelace");
            if (auto* cb = fstest::vis(*x.w, "sig-default")) QTest::mouseClick(W(x), Qt::LeftButton, {}, uitest::centerOf(cb));
            clickN(*x.w, "dialog-accept");
        });
        x.w->action("sign.sign")->trigger();
        QCOMPARE(d.count, 1);
        QCOMPARE(db().signatures().size(), 1);
        QVERIFY(db().signatures()[0].isDefault);
        QCOMPARE(db().signatures()[0].source, QString("typed"));
        QCOMPARE(notes, 1);                                           // FR-STM-12: shown the first time
        QVERIFY(x.c->place->active());
        QVERIFY(x.v->tool() == x.c->place);
        // ghost follows the pointer, click drops, Enter places
        QSizeF ps = x.p->doc()->pageSize(0);
        QTest::mouseMove(W(x), vp(x.v, 0, QPointF(ps.width() * 0.5, ps.height() * 0.5)));
        QVERIFY(!x.c->place->placed());
        QTest::mouseClick(W(x), Qt::LeftButton, {}, vp(x.v, 0, QPointF(ps.width() * 0.6, ps.height() * 0.5)));
        QVERIFY(x.c->place->placed());
        QTest::keyClick(W(x), Qt::Key_Return);
        QVERIFY(!x.c->place->active());
        QCOMPARE(x.p->doc()->undoLabel(), QString("Place signature"));
        auto st = sign::stampsOnPage(*x.p->doc(), 0);
        QCOMPARE(st.size(), 1);
        QVERIFY(qAbs(st[0].rect.center().x() - ps.width() * 0.6) < 2);
        // second use: default signature straight away, no dialog
        x.w->action("sign.sign")->trigger();
        QCOMPARE(d.count, 1); QCOMPARE(notes, 1);
        QVERIFY(x.c->place->active());
        QTest::keyClick(W(x), Qt::Key_Escape);                        // Esc cancels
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
        Dialogs d(*x.w, "sig-dialog", [&] {
            auto* pad = fstest::vis(*x.w, "sig-pad");
            QVERIFY(pad);
            auto stroke = [&](int y) {
                QPointF o = pad->mapToScene(QPointF(30, y));
                QTest::mousePress(W(x), Qt::LeftButton, {}, o.toPoint());
                for (int i = 1; i < 30; ++i) QTest::mouseMove(W(x), (o + QPointF(i * 8, int(20 * std::sin(i / 3.0)))).toPoint());
                QTest::mouseRelease(W(x), Qt::LeftButton, {}, (o + QPointF(240, 0)).toPoint());
            };
            auto* save = fstest::vis(*x.w, "dialog-accept");
            QVERIFY(!save->isEnabled());
            stroke(60); stroke(100);
            QTRY_VERIFY(save->isEnabled());
            clickN(*x.w, "sig-undo");
            clickN(*x.w, "sig-clear");
            QVERIFY(!save->isEnabled());
            stroke(60); stroke(100);
            QVERIFY(save->isEnabled());
            clickN(*x.w, "sig-ink-blue");
            setText(*x.w, "sig-name", "My scribble");
            clickN(*x.w, "dialog-accept");
        });
        QString id = createSignatureDialog(*x.w, "signature");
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
        Dialogs d(*x.w, "sig-dialog", [&] {
            clickN(*x.w, "sig-tab-image");
            auto* save = fstest::vis(*x.w, "dialog-accept");
            QVERIFY(!save->isEnabled());
            setText(*x.w, "sig-image-path", f);
            QTRY_VERIFY(save->isEnabled());
            auto* sl = fstest::vis(*x.w, "sig-threshold");
            QVERIFY(sl);
            sl->setProperty("value", 200);
            QMetaObject::invokeMethod(sl, "moved");
            clickN(*x.w, "dialog-accept");
        });
        QString id = createSignatureDialog(*x.w, "initials");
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
    void imagePickerUsesFileHook_FR_STM_02() {
        resetDb();
        auto x = open(1, "sign3b.pdf");
        QImage im(120, 60, QImage::Format_ARGB32); im.fill(Qt::white);
        QPainter p(&im); p.setPen(QPen(Qt::black, 4)); p.drawLine(10, 50, 60, 10); p.end();
        QString f = QDir::tempPath() + "/sig-img2.png"; im.save(f);
        MainWindow::setFileHook([&](const QString&, const QString&, const QString&) { return QStringList{f}; });
        Dialogs d(*x.w, "sig-dialog", [&] {
            clickN(*x.w, "sig-tab-image");
            clickN(*x.w, "sig-image-browse");
            QTRY_VERIFY(fstest::vis(*x.w, "dialog-accept")->isEnabled());
            clickN(*x.w, "dialog-accept");
        });
        QString id = createSignatureDialog(*x.w, "signature");
        MainWindow::setFileHook(nullptr);
        QVERIFY(!id.isEmpty());
        QCOMPARE(db().signature(id)->source, QString("image"));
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
        QTest::mouseClick(W(x), Qt::LeftButton, {}, vp(x.v, 0, QPointF(ps.width() * 0.7, ps.height() * 0.5)));
        QVERIFY(x.c->place->placed());
        QRectF r0 = x.c->place->current().rect;
        // move
        QPoint c = vp(x.v, 0, r0.center());
        QTest::mousePress(W(x), Qt::LeftButton, {}, c);
        QTest::mouseMove(W(x), c + QPoint(-40, -30));
        QTest::mouseRelease(W(x), Qt::LeftButton, {}, c + QPoint(-40, -30));
        QRectF r1 = x.c->place->current().rect;
        QVERIFY(r1.center().x() < r0.center().x() - 8);
        // resize via corner keeps the aspect ratio
        QPoint corner = vp(x.v, 0, r1.bottomRight());
        QTest::mousePress(W(x), Qt::LeftButton, {}, corner);
        QTest::mouseMove(W(x), corner + QPoint(40, 40));
        QTest::mouseRelease(W(x), Qt::LeftButton, {}, corner + QPoint(40, 40));
        QRectF r2 = x.c->place->current().rect;
        QVERIFY(r2.width() > r1.width() * 1.1);
        QVERIFY(qAbs(r2.width() / r2.height() - r1.width() / r1.height()) < 0.01);
        // rotate via the top handle
        QPointF cen = r2.center();
        QPoint top = vp(x.v, 0, QPointF(cen.x(), r2.top() - 18 / x.v->zoom()));
        QPoint side = vp(x.v, 0, QPointF(cen.x() + 80, cen.y()));
        QTest::mousePress(W(x), Qt::LeftButton, {}, top);
        QTest::mouseMove(W(x), side);
        QTest::mouseRelease(W(x), Qt::LeftButton, {}, side);
        QVERIFY2(qAbs(x.c->place->current().rotation - 90) < 8, qPrintable(QString::number(x.c->place->current().rotation)));
        // arrows nudge
        QRectF before = x.c->place->current().rect;
        QTest::keyClick(W(x), Qt::Key_Left);
        QVERIFY(qAbs(x.c->place->current().rect.left() - before.left() + 1) < 0.01);
        // apply to every page: one undo step, one stamp per page (the bar's combo is a real QML item)
        QTRY_VERIFY(fstest::vis(*x.w, "sign-scope"));
        x.c->place->setScopeIndex(1);
        int steps = x.p->doc()->historyPosition();
        QTest::keyClick(W(x), Qt::Key_Return);
        QCOMPARE(x.p->doc()->historyPosition(), steps + 1);
        for (int pg = 0; pg < 4; ++pg) QCOMPARE(sign::stampsOnPage(*x.p->doc(), pg).size(), 1);
        x.p->doc()->undo();
        for (int pg = 0; pg < 4; ++pg) QCOMPARE(sign::stampsOnPage(*x.p->doc(), pg).size(), 0);
        // page list
        beginSignature(x.c, id);
        QTest::mouseClick(W(x), Qt::LeftButton, {}, vp(x.v, 0, QPointF(300, 300)));
        x.c->place->setScopeIndex(2);
        QTRY_VERIFY(fstest::vis(*x.w, "sign-pages"));
        x.c->place->setPagesText("2,4");
        QTest::keyClick(W(x), Qt::Key_Return);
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
            QPoint sp(200 + i * 3, 300 + i);
            QTest::mouseMove(W(x), sp);
            QPointF lp = x.v->mapFromScene(sp);                              // offscreen mouse moves do not generate item hovers
            QHoverEvent he(QEvent::HoverMove, lp, lp, QPointF());
            QCoreApplication::sendEvent(x.v, &he);
            QCoreApplication::processEvents();
            t << tm.nsecsElapsed() / 1e6;
        }
        QVERIFY2(p95(t) < 16.0, qPrintable(QString::number(p95(t))));
        QTest::keyClick(W(x), Qt::Key_Escape);
    }
    void dateAndBuiltinStamps_FR_STM_05_06_08() {
        resetDb();
        auto x = open(1, "sign6.pdf");
        for (const char* id : {"stamp.approved", "stamp.rejected", "stamp.draft", "stamp.confidential", "stamp.paid", "stamp.copy", "stamp.final", "stamp.notapproved", "stamp.check", "stamp.cross", "stamp.dot", "sign.date.iso", "sign.date.dmy", "sign.date.mdy", "sign.date.long"})
            QVERIFY2(x.w->action(id), id);
        x.w->action("stamp.approved")->trigger();
        QVERIFY(x.c->place->active());
        QTest::mouseClick(W(x), Qt::LeftButton, {}, vp(x.v, 0, QPointF(150, 200)));
        QTest::keyClick(W(x), Qt::Key_Return);
        QCOMPARE(x.p->doc()->undoLabel(), QString("Place stamp"));
        x.w->action("sign.date.dmy")->trigger();
        QTest::mouseClick(W(x), Qt::LeftButton, {}, vp(x.v, 0, QPointF(300, 400)));
        double h1 = x.c->place->current().rect.height();
        QTest::keyClick(W(x), Qt::Key_Return);
        QCOMPARE(x.p->doc()->undoLabel(), QString("Insert date"));
        auto st = sign::stampsOnPage(*x.p->doc(), 0);
        QCOMPARE(st.size(), 2);
        QCOMPARE(st[1].contents, QDate::currentDate().toString("dd/MM/yyyy"));
        QVERIFY(h1 > 6 && h1 < 40);
        // click on the Date button uses the remembered format
        x.w->action("sign.date")->trigger();
        QTest::mouseClick(W(x), Qt::LeftButton, {}, vp(x.v, 0, QPointF(300, 350)));
        QTest::keyClick(W(x), Qt::Key_Return);
        QCOMPARE(sign::stampsOnPage(*x.p->doc(), 0).last().contents, QDate::currentDate().toString("dd/MM/yyyy"));
        x.w->action("stamp.check")->trigger();
        QTest::mouseClick(W(x), Qt::LeftButton, {}, vp(x.v, 0, QPointF(100, 100)));
        QTest::keyClick(W(x), Qt::Key_Return);
        QCOMPARE(sign::stampsOnPage(*x.p->doc(), 0).size(), 4);
        QString out = QDir::tempPath() + "/sign-ui6.pdf"; QString err;
        QVERIFY(x.p->doc()->save(out, {}, &err));
        QProcess q; q.start("qpdf", {"--check", out}); q.waitForFinished();
        QCOMPARE(q.exitCode(), 0);
    }
    void customTextStampLibrary_FR_STM_07() {
        resetDb();
        auto x = open(1, "sign7.pdf");
        {
            Dialogs d(*x.w, "stamp-text-dialog", [&] {
                setText(*x.w, "stamp-text", "RECEIVED");
                clickN(*x.w, "dialog-accept");
            });
            createTextStampDialog(*x.w);
        }
        QCOMPARE(db().stamps().size(), 1);
        QCOMPARE(db().stamps()[0].name, QString("RECEIVED"));
        QCOMPARE(db().stamps()[0].kind, QString("text"));
        QVERIFY(!db().stamps()[0].png.isEmpty());
        db().addStamp([] { sign::StampRec r; r.name = "Second"; r.kind = "text"; r.payload = QJsonObject{{"text", "SECOND"}}; return r; }());
        // the stamp menu lists custom stamps and placing one works
        auto* menu = menuOf(*x.w, "sign-stamp-menu");
        QVERIFY(menu);
        menu->prepare();
        QStringList names = namesOf(menu);
        QVERIFY2(names.contains("RECEIVED") && names.contains("Second"), qPrintable(names.join("|")));
        for (auto* a : menu->actions()) if (a->text() == "RECEIVED") a->trigger();
        QVERIFY(x.c->place->active());
        QTest::mouseClick(W(x), Qt::LeftButton, {}, vp(x.v, 0, QPointF(200, 300)));
        QTest::keyClick(W(x), Qt::Key_Return);
        QCOMPARE(sign::stampsOnPage(*x.p->doc(), 0).size(), 1);
        QCOMPARE(sign::stampsOnPage(*x.p->doc(), 0)[0].contents, QString("RECEIVED"));
        // manage: reorder, delete
        Dialogs m(*x.w, "stamp-manage", [&] {
            auto* list = fstest::vis(*x.w, "stamp-list");
            QVERIFY(list && list->property("count").toInt() == 2);
            list->setProperty("currentIndex", 1);
            clickN(*x.w, "stamp-up");
            QTRY_COMPARE(list->property("currentIndex").toInt(), 0);
            list->setProperty("currentIndex", 1);
            clickN(*x.w, "stamp-delete");
            QTRY_COMPARE(list->property("count").toInt(), 1);
            clickN(*x.w, "dialog-accept");
        });
        manageStampsDialog(*x.w);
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
        Dialogs m(*x.w, "sig-manage", [&] {
            auto* list = fstest::vis(*x.w, "sig-list");
            QVERIFY(list && list->property("count").toInt() == 2);
            list->setProperty("currentIndex", 1);
            clickN(*x.w, "sig-make-default");
            clickN(*x.w, "dialog-accept");
        });
        manageSignaturesDialog(*x.w);
        QCOMPARE(db().defaultSignature("signature")->name, QString("Two"));
        // the Sign menu lists the library
        auto* menu = menuOf(*x.w, "sign-menu");
        QVERIFY(menu);
        menu->prepare();
        QStringList names = namesOf(menu);
        QVERIFY2(names.contains("Two (default)") && names.contains("One"), qPrintable(names.join("|")));
    }
    // FR-STM-11: export the library through the command, wipe it, import it back
    void libraryExportImportCommands_FR_STM_11() {
        resetDb();
        auto x = open(1, "sign-lib.pdf");
        sign::SignatureRec r; r.name = "Lib one"; r.kind = "signature"; r.source = "drawn"; r.svg = "<svg/>"; r.png = "PNGBYTES"; r.width = 100; r.height = 40;
        db().addSignature(r);
        const QString f = QDir::tempPath() + "/folio-lib-test.json";
        QFile::remove(f);
        MainWindow::setFileHook([&](const QString&, const QString&, const QString&) { return QStringList{f}; });
        QVERIFY(x.w->action("sign.export"));
        x.w->action("sign.export")->trigger();
        QVERIFY(QFileInfo::exists(f));
        resetDb();
        QCOMPARE(db().signatures().size(), 0);
        x.w->action("sign.import")->trigger();
        MainWindow::setFileHook(nullptr);
        QCOMPARE(db().signatures().size(), 1);
        QCOMPARE(db().signatures().first().name, QString("Lib one"));
        QFile::remove(f);
        resetDb();
    }
};
QTEST_MAIN(TestSignUi)
#include "test_sign_ui.moc"

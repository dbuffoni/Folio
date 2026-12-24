// Release 0.3.5: mode buttons (322), Fill & Sign tools released after one placement and re-selecting placed items
// (326, 325, 324), detected areas shown with the tool (331), tint by mode (328), Edit form mode (329), toolbar (330, 332).
#include "features/fill_ctl.h"
#include "features/annotate_ctrl.h"
#include "fill_fixtures.h"
#include "fillsign_ui.h"
#include "testpdf.h"
#include "ui/qmlregister.h"
#include <QElapsedTimer>
#include <QtTest>
using namespace folio;
using namespace folio::fillsign;

class TestRelease035 : public QObject {
    Q_OBJECT
    struct Ctx { DocumentPage* p; FillController* c; DocView* v; };
    MainWindow* w = nullptr;
    static QPoint vp(DocView* v, int page, const QPointF& pt) { return v->mapToScene(v->toViewport(page, pt)).toPoint(); }
    void click(Ctx& x, int page, const QPointF& pt, Qt::KeyboardModifiers m = {}) {
        x.v->ensureVisible(page, QRectF(pt - QPointF(2, 2), QSizeF(4, 4)), 80);
        QTest::qWait(20);
        QTest::mouseClick(w->window(), Qt::LeftButton, m, vp(x.v, page, pt));
        QTest::qWait(20);
    }
    Ctx open(const QByteArray& pdf, const QString& name, Mode m = Mode::FillSign) {
        for (auto* pg : w->pages()) w->closeDocument(pg, false);
        w->resize(1300, 900);
        Ctx x; x.p = w->openFile(testpdf::writeTemp(pdf, name));
        x.c = controller(x.p); x.v = x.p->view();
        w->setMode(m);
        x.v->setFitMode(DocView::FitMode::Width);
        QTest::qWait(300);
        return x;
    }
    static const fill::Area* squareOf(const QVector<fill::Area>& a) { for (auto& r : a) if (r.kind == fill::AreaKind::Checkbox) return &r; return nullptr; }
private slots:
    void initTestCase() { registerQmlTypes(); w = new MainWindow(); w->resize(1300, 900); w->show(); }
    void cleanupTestCase() { delete w; }

    // 322: re-clicking the selected mode keeps it checked, changes nothing, in the bar and in the narrow menu
    void modeButtonsStayChecked_322() {
        auto x = open(fillfx::flatFormPdf(), "m322.pdf", Mode::View);
        const QStringList names = {"view", "organise", "annotate", "fillsign", "edit", "editform"};
        const int n = int(w->property("modeCount").toInt());
        QVERIFY(n == 5 || n == 6);
        for (int i = 0; i < n; ++i) {
            w->setMode(Mode(i));
            QTest::qWait(60);
            auto* b = fstest::vis(*w, "mode-" + names[i]);
            QVERIFY2(b, qPrintable(names[i]));
            int changes = 0;
            auto cn = connect(w, &MainWindow::modeChanged, this, [&](Mode) { ++changes; });
            QVERIFY(fstest::click(*w, "mode-" + names[i]));
            QTest::qWait(40);
            QVERIFY2(b->property("checked").toBool(), qPrintable(names[i] + " lost its checked look"));
            QCOMPARE(int(w->mode()), i);
            QCOMPARE(changes, 0);
            disconnect(cn);
        }
        // narrow bar: the menu rows keep their check too
        w->resize(800, 600);
        QTest::qWait(150);
        for (int i = 0; i < n; ++i) {
            w->setMode(Mode(i));
            QTest::qWait(60);
            QVERIFY(fstest::click(*w, "mode-menu"));
            QTest::qWait(80);
            auto* row = fstest::findTop(*w, "mode-menu-" + names[i]);
            QVERIFY2(row, qPrintable(names[i]));
            QTest::mouseClick(w->window(), Qt::LeftButton, {}, uitest::centerOf(row));
            QTest::qWait(80);
            QCOMPARE(int(w->mode()), i);
            QVERIFY(fstest::click(*w, "mode-menu"));
            QTest::qWait(80);
            row = fstest::findTop(*w, "mode-menu-" + names[i]);
            QVERIFY(row && row->property("checked").toBool());
            QTest::keyClick(w->window(), Qt::Key_Escape);
            QTest::qWait(60);
        }
        w->resize(1300, 900);
    }

    // 326: one placement, then back to the pointer; Shift+click keeps the tool
    void toolReleasesAfterOnePlacement_326() {
        auto x = open(fillfx::flatFormPdf(), "t326.pdf");
        auto areas = x.c->cover->areas(0);
        const fill::Area* sq = squareOf(areas);
        QVERIFY(sq);
        w->action("fill.cover.check")->trigger();
        QCOMPARE(x.v->tool(), static_cast<Overlay*>(x.c->cover));
        QVERIFY(w->action("fill.cover.check")->isChecked());
        click(x, 0, sq->rect.center());
        QVERIFY(x.v->tool() != static_cast<Overlay*>(x.c->cover));
        QVERIFY(!w->action("fill.cover.check")->isChecked());
        QCOMPARE(sign::stampsOnPage(*x.p->doc(), 0).size(), 1);
        // pressing the button again returns to the pointer, Esc releases an unused tool
        w->action("fill.cover.cross")->trigger();
        QCOMPARE(x.v->tool(), static_cast<Overlay*>(x.c->cover));
        w->action("fill.cover.cross")->trigger();
        QVERIFY(x.v->tool() != static_cast<Overlay*>(x.c->cover));
        // Shift+click: the tool stays for several in a row
        w->action("fill.cover.cross")->trigger();
        click(x, 0, QPointF(300, 700), Qt::ShiftModifier);
        QCOMPARE(x.v->tool(), static_cast<Overlay*>(x.c->cover));
        click(x, 0, QPointF(350, 700), Qt::ShiftModifier);
        QCOMPARE(x.v->tool(), static_cast<Overlay*>(x.c->cover));
        QCOMPARE(sign::stampsOnPage(*x.p->doc(), 0).size(), 3);
        click(x, 0, QPointF(400, 700));
        QVERIFY(x.v->tool() != static_cast<Overlay*>(x.c->cover));
        QCOMPARE(sign::stampsOnPage(*x.p->doc(), 0).size(), 4);
    }

    // 325: a placed item is picked with the pointer (and with its own tool), moved, nudged, deleted, all undoable
    void placedItemsCanBeReselected_325() {
        auto x = open(fillfx::flatFormPdf(), "t325.pdf");
        auto* ac = annot::AnnotController::of(x.p);
        QVERIFY(ac);
        w->action("fill.cover.cross")->trigger();
        click(x, 0, QPointF(300, 700));
        auto st = sign::stampsOnPage(*x.p->doc(), 0);
        QCOMPARE(st.size(), 1);
        const QPointF c0 = st[0].rect.center();
        QVERIFY(ac->selection().isEmpty());
        click(x, 0, c0);                                                   // plain pointer
        QCOMPARE(ac->selection().size(), 1);
        QTest::keyClick(w->window(), Qt::Key_Right, Qt::ShiftModifier);    // nudge 10 pt
        QTest::qWait(40);
        st = sign::stampsOnPage(*x.p->doc(), 0);
        QVERIFY(qAbs(st[0].rect.center().x() - c0.x() - 10) < 0.5);
        // drag to move
        QPoint a = vp(x.v, 0, st[0].rect.center()), b = a + QPoint(0, 40);
        QTest::mousePress(w->window(), Qt::LeftButton, {}, a);
        QTest::mouseMove(w->window(), a + QPoint(0, 20)); QTest::mouseMove(w->window(), b);
        QTest::mouseRelease(w->window(), Qt::LeftButton, {}, b);
        QTest::qWait(40);
        st = sign::stampsOnPage(*x.p->doc(), 0);
        QVERIFY(st[0].rect.center().y() > c0.y() + 10);
        QTest::keyClick(w->window(), Qt::Key_Delete);
        QTest::qWait(40);
        QCOMPARE(sign::stampsOnPage(*x.p->doc(), 0).size(), 0);
        w->action("edit.undo")->trigger();
        QTest::qWait(40);
        QCOMPARE(sign::stampsOnPage(*x.p->doc(), 0).size(), 1);
        // with the tool of the same kind active, clicking the item selects it instead of adding another
        w->action("fill.cover.cross")->trigger();
        click(x, 0, sign::stampsOnPage(*x.p->doc(), 0)[0].rect.center());
        QCOMPARE(sign::stampsOnPage(*x.p->doc(), 0).size(), 1);
        QCOMPARE(ac->selection().size(), 1);
        QVERIFY(x.v->tool() != static_cast<Overlay*>(x.c->cover));
        // clicks elsewhere in Fill & Sign still reach the form layer and the text selection (nothing selected)
        click(x, 0, QPointF(20, 20));
        QVERIFY(ac->selection().isEmpty());
    }

    // 324: Add text on an already typed area edits that text, no overlapping second one
    void addTextOnFilledAreaEditsIt_324() {
        auto x = open(fillfx::flatFormPdf(), "t324.pdf");
        auto areas = x.c->cover->areas(0);
        const fill::Area* box = nullptr; for (auto& a : areas) if (a.label == "Address") box = &a;
        QVERIFY(box);
        w->action("fill.cover.text")->trigger();
        click(x, 0, box->rect.center());
        QVERIFY(fstest::vis(*w, "fill-cover-edit"));
        for (QChar ch : QStringLiteral("Main")) QTest::keyClick(w->window(), ch.toLatin1());
        QTest::keyClick(w->window(), Qt::Key_Return);
        QTest::qWait(40);
        QCOMPARE(fill::coverTexts(*x.p->doc(), 0).size(), 1);
        w->action("fill.cover.text")->trigger();
        click(x, 0, fill::coverTexts(*x.p->doc(), 0)[0].rect.center());
        QTest::qWait(60);
        QCOMPARE(fill::coverTexts(*x.p->doc(), 0).size(), 1);               // no second text on top of it
        // an empty area still creates a new one
        const fill::Area* other = nullptr; for (auto& a : areas) if (a.label != "Address" && a.kind != fill::AreaKind::Checkbox) { other = &a; break; }
        QVERIFY(other);
        w->action("fill.cover.text")->trigger();
        click(x, 0, other->rect.center());
        QVERIFY(fstest::vis(*w, "fill-cover-edit"));
        for (QChar ch : QStringLiteral("Other")) QTest::keyClick(w->window(), ch.toLatin1());
        QTest::keyClick(w->window(), Qt::Key_Return);
        QCOMPARE(fill::coverTexts(*x.p->doc(), 0).size(), 2);
    }

    // 331: the detected areas appear when the tool is picked, without any "show areas" switch, and fast
    void areasShowWithTheTool_331() {
        auto x = open(fillfx::flatFormPdf(), "t331.pdf");
        QVERIFY(!w->action("fill.areas"));
        x.p->doc()->generation();
        QImage a = w->window()->grabWindow();
        QElapsedTimer t; t.start();
        w->action("fill.cover.text")->trigger();
        QTest::qWait(30);
        QImage b = w->window()->grabWindow();
        qInfo() << "areas first paint ms" << t.elapsed();
        QVERIFY(a != b);
        QVERIFY2(t.elapsed() < 400, qPrintable(QString::number(t.elapsed())));
        w->action("fill.cover.text")->trigger();                            // released: the ghosts go away
        QTest::qWait(30);
        QImage c = w->window()->grabWindow();
        QVERIFY(c != b);
    }
};
QTEST_MAIN(TestRelease035)
#include "test_release035.moc"

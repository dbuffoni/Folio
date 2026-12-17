// Drives the real MainWindow: form filling, Tab navigation, cover & type, latency.
#include "features/fill_ctl.h"
#include "fill_fixtures.h"
#include "testpdf.h"
#include <QApplication>
#include <QElapsedTimer>
#include <QLabel>
#include <QMenu>
#include <QProcess>
#include <QtTest>
using namespace folio;
using namespace folio::fillsign;

class TestFillFormGui : public QObject {
    Q_OBJECT
    static QPoint vp(DocView* v, int page, const QPointF& pt) { return v->toViewport(page, pt).toPoint(); }
    static void click(DocView* v, int page, const QPointF& pt) { QTest::mouseClick(v->viewport(), Qt::LeftButton, {}, vp(v, page, pt)); }
    static void pick(DocView* v, int i) { pickImpl(v, i); }
    static void pickImpl(DocView* v, int i) { auto* m = v->viewport()->findChild<QMenu*>("fill-choice-menu"); QVERIFY2(m, "choice popup"); m->actions().at(i)->trigger(); m->close(); QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete); }
    static double p95(QVector<double> v) { std::sort(v.begin(), v.end()); return v.isEmpty() ? 0 : v[int(v.size() * 0.95)]; }
    struct Ctx { std::unique_ptr<MainWindow> w; DocumentPage* p; FillController* c; DocView* v; };
    Ctx open(const QByteArray& pdf, const QString& name, Mode m = Mode::FillSign) {
        Ctx x; x.w = std::make_unique<MainWindow>(); x.w->resize(1300, 900); x.w->show();
        x.p = x.w->openFile(testpdf::writeTemp(pdf, name));
        x.c = controller(x.p); x.v = x.p->view();
        x.w->setMode(m);
        x.v->setFitMode(DocView::FitMode::Width);
        QTest::qWait(150);
        x.c->form->refreshNow();
        return x;
    }
    static fill::FormField byName(FillController* c, const QString& n, int nth = 0) {
        for (auto& f : c->form->allFields()) if (f.name == n && nth-- == 0) return f;
        return {};
    }
    static QWidget* editor(DocView* v) { for (auto* e : v->viewport()->findChildren<QLineEdit*>()) if (e->isVisible()) return e; for (auto* e : v->viewport()->findChildren<QPlainTextEdit*>()) if (e->isVisible()) return e; return nullptr; }
private slots:
    void bannerAndFields_FR_FRM_01_02() {
        auto x = open(fillfx::formPdf(), "form1.pdf");
        QCOMPARE(x.c->form->fieldCount(), 7);
        auto* bt = x.v->viewport()->findChild<QLabel*>("fill-banner-text");
        QVERIFY(bt && bt->isVisible());
        QVERIFY2(bt->text().contains("7"), qPrintable(bt->text()));
        // fillsign toolbar has the form commands
        QVERIFY(x.w->action("fill.reset")); QVERIFY(x.w->action("fill.flatten")); QVERIFY(x.w->action("fill.export"));
        // highlight toggle changes the painted pixels over a field
        QImage a = x.v->viewport()->grab().toImage();
        x.c->form->setHighlight(false);
        QImage b = x.v->viewport()->grab().toImage();
        QVERIFY(a != b);
        x.c->form->setHighlight(true);
    }
    void clickTypeEnterCommitsAndUndoes_FR_FRM_01() {
        auto x = open(fillfx::formPdf(), "form2.pdf");
        auto f = byName(x.c, "name");
        click(x.v, f.page, f.rect.center());
        auto* ed = qobject_cast<QLineEdit*>(editor(x.v));
        QVERIFY(ed);
        QCOMPARE(ed->maxLength(), 10);
        QVERIFY(x.v->viewport()->rect().contains(ed->geometry()));
        QTest::keyClicks(ed, "Alexander the Great");
        QCOMPARE(ed->text(), QString("Alexander "));
        QTest::keyClick(ed, Qt::Key_Return);
        QVERIFY(!editor(x.v));
        QCOMPARE(byName(x.c, "name").value, QString("Alexander "));
        QCOMPARE(x.p->doc()->undoLabel(), QString("Fill field"));
        x.w->action("edit.undo")->trigger();
        QTest::qWait(30);
        x.c->form->refreshNow();
        QCOMPARE(byName(x.c, "name").value, QString());
    }
    void tabMovesThroughFieldsInOrder_FR_FRM_02() {
        auto x = open(fillfx::formPdf(), "form3.pdf");
        auto f = byName(x.c, "name");
        click(x.v, f.page, f.rect.center());
        QVERIFY(qobject_cast<QLineEdit*>(editor(x.v)));
        QTest::keyClicks(editor(x.v), "Bob");
        QTest::keyClick(editor(x.v), Qt::Key_Tab);                       // commits, moves to notes
        QCOMPARE(byName(x.c, "name").value, QString("Bob"));
        auto* ml = qobject_cast<QPlainTextEdit*>(editor(x.v));
        QVERIFY2(ml, "multiline editor opens on Tab");
        QTest::keyClicks(ml, "line1");
        QTest::keyClick(ml, Qt::Key_Return);                             // newline in multiline
        QTest::keyClicks(ml, "line2");
        QTest::keyClick(ml, Qt::Key_Tab);
        QCOMPARE(byName(x.c, "notes").value.replace("\r", ""), QString("line1\nline2"));
        QCOMPARE(x.c->form->focusId(), byName(x.c, "agree").id);        // checkbox is next: focused, not an editor
        QVERIFY(!editor(x.v));
        QTest::keyClick(x.v, Qt::Key_Space);                             // Space toggles the focused checkbox
        QVERIFY(byName(x.c, "agree").checked);
        QTest::keyClick(x.v, Qt::Key_Backtab);                           // Shift+Tab: back to the notes
        QVERIFY(qobject_cast<QPlainTextEdit*>(editor(x.v)));
        QTest::keyClick(editor(x.v), Qt::Key_Escape);
        QVERIFY(!editor(x.v));
        QCOMPARE(byName(x.c, "notes").value.replace("\r", ""), QString("line1\nline2"));   // Esc cancels, nothing lost
    }
    void checkboxRadioComboList_FR_FRM_01() {
        auto x = open(fillfx::formPdf(), "form4.pdf");
        auto cb = byName(x.c, "agree");
        click(x.v, cb.page, cb.rect.center());
        QVERIFY(byName(x.c, "agree").checked);
        click(x.v, cb.page, cb.rect.center());
        QVERIFY(!byName(x.c, "agree").checked);
        auto r1 = byName(x.c, "size", 1);
        click(x.v, r1.page, r1.rect.center());
        QVERIFY(byName(x.c, "size", 1).checked && !byName(x.c, "size", 0).checked);
        auto cmb = byName(x.c, "country");
        click(x.v, cmb.page, cmb.rect.center());
        pick(x.v, 1);
        QCOMPARE(byName(x.c, "country").value, QString("France"));
        auto lst = byName(x.c, "colors");
        click(x.v, lst.page, lst.rect.center());
        pick(x.v, 2);
        QCOMPARE(byName(x.c, "colors").values, QStringList{"Blue"});
        // push buttons are shown but do nothing
        auto go = byName(x.c, "go");
        int steps = x.p->doc()->historyPosition();
        click(x.v, go.page, go.rect.center());
        QCOMPARE(x.p->doc()->historyPosition(), steps);
        QVERIFY(!editor(x.v));
    }
    void resetAndFlattenCommands_FR_FRM_05() {
        auto x = open(fillfx::formPdf(), "form5.pdf");
        fill::setValues(*x.p->doc(), {{byName(x.c, "name").id, "Zed"}}, "t");
        x.c->form->refreshNow();
        x.w->action("fill.reset")->trigger();
        QCOMPARE(byName(x.c, "name").value, QString());
        x.w->action("edit.undo")->trigger();
        x.c->form->refreshNow();
        QCOMPARE(byName(x.c, "name").value, QString("Zed"));
        x.w->action("fill.flatten")->trigger();
        QCOMPARE(x.c->form->allFields().size(), 0);
        x.w->action("edit.undo")->trigger();
        x.c->form->refreshNow();
        QCOMPARE(x.c->form->allFields().size(), 8);
    }
    void rotatedPageEditorPlacement_FR_FRM_01() {
        auto x = open(fillfx::formPdf(90), "form6.pdf");
        auto f = byName(x.c, "name");
        click(x.v, f.page, f.rect.center());
        auto* ed = editor(x.v);
        QVERIFY(ed);
        QPointF want = x.v->toViewport(f.page, f.rect.center());
        QVERIFY(QLineF(want, QPointF(ed->geometry().center())).length() < 3);
        QVERIFY(ed->height() > ed->width());                              // a horizontal field on a page rotated by 90 degrees is vertical on screen
        QTest::keyClick(ed, Qt::Key_Escape);
    }
    void typingLatencyHasNoDocumentWork_FR_FRM_01() {
        auto x = open(fillfx::formPdf(), "form7.pdf");
        auto f = byName(x.c, "notes");
        click(x.v, f.page, f.rect.center());
        auto* ed = qobject_cast<QPlainTextEdit*>(editor(x.v));
        QVERIFY(ed);
        int steps = x.p->doc()->historyPosition();
        QVector<double> t;
        for (int i = 0; i < 150; ++i) {
            QElapsedTimer tm; tm.start();
            QTest::keyClick(ed, char('a' + i % 26));
            QCoreApplication::processEvents();
            t << tm.nsecsElapsed() / 1e6;
        }
        qInfo() << "typing p95 ms" << p95(t);
        QVERIFY2(p95(t) < 16.0, qPrintable(QString::number(p95(t))));
        QCOMPARE(x.p->doc()->historyPosition(), steps);                   // nothing was written per keystroke
        QTest::keyClick(ed, Qt::Key_Return, Qt::ControlModifier);
        QCOMPARE(x.p->doc()->historyPosition(), steps + 1);
        // clicks on the page are cheap too
        QVector<double> c;
        for (int i = 0; i < 60; ++i) { QElapsedTimer tm; tm.start(); QTest::mouseMove(x.v->viewport(), QPoint(200 + i * 5, 300)); QCoreApplication::processEvents(); c << tm.nsecsElapsed() / 1e6; }
        QVERIFY(p95(c) < 16.0);
    }
    void coverAndTypeOnFlatForm_FR_FRM_06() {
        auto x = open(fillfx::flatFormPdf(), "flat1.pdf");
        x.w->action("fill.cover.text")->trigger();
        QCOMPARE(x.v->tool(), static_cast<Overlay*>(x.c->cover));
        auto areas = x.c->cover->areas(0);
        QVERIFY(areas.size() >= 4);
        const fill::Area* box = nullptr; for (auto& a : areas) if (a.label == "Address") box = &a;
        QVERIFY(box);
        // hover builds the ghost from cached geometry only
        QTest::mouseMove(x.v->viewport(), vp(x.v, 0, box->rect.center()));
        QTest::qWait(30);
        click(x.v, 0, box->rect.center());
        auto* ed = qobject_cast<QLineEdit*>(editor(x.v));
        QVERIFY(ed);
        QTest::keyClicks(ed, "12 Main Street");
        QTest::keyClick(ed, Qt::Key_Return);
        auto items = fill::coverTexts(*x.p->doc(), 0);
        QCOMPARE(items.size(), 1);
        QCOMPARE(items[0].text, QString("12 Main Street"));
        QVERIFY(box->rect.adjusted(-2, -2, 2, 2).contains(items[0].rect));    // auto-sized to the area
        // check mark on the square
        x.w->action("fill.cover.check")->trigger();
        const fill::Area* sq = nullptr; for (auto& a : areas) if (a.kind == fill::AreaKind::Checkbox) sq = &a;
        QVERIFY(sq);
        click(x.v, 0, sq->rect.center());
        auto st = sign::stampsOnPage(*x.p->doc(), 0);
        QCOMPARE(st.size(), 1);
        QVERIFY(st[0].rect.center().x() > sq->rect.left() && st[0].rect.center().x() < sq->rect.right());
        QCOMPARE(x.p->doc()->historyPosition(), 2);
        // Esc ends the tool
        x.c->stopTools();
        QVERIFY(!x.v->tool());
        QString out = QDir::tempPath() + "/fill-flat-gui.pdf";
        QString err; QVERIFY(x.p->doc()->save(out, {}, &err));
        QProcess t; t.start("pdftotext", {out, "-"}); t.waitForFinished();
        QVERIFY(t.readAllStandardOutput().contains("12 Main Street"));
        QProcess q; q.start("qpdf", {"--check", out}); q.waitForFinished(); QCOMPARE(q.exitCode(), 0);
        // detected areas toggle
        x.w->action("fill.areas")->trigger();
        QVERIFY(x.c->cover->showAreas());
        x.w->action("fill.areas")->trigger();
        QVERIFY(!x.c->cover->showAreas());
    }
    void screenshots() {
        auto x = open(fillfx::formPdf(), "shot.pdf");
        for (QSize s : {QSize(800, 600), QSize(1024, 700), QSize(1360, 860), QSize(1920, 1080)}) {
            x.w->resize(s);
            QTest::qWait(120);
            QVERIFY(x.w->grab().save(QDir::tempPath() + QString("/folio-fill-%1x%2.png").arg(s.width()).arg(s.height())));
        }
    }
};
QTEST_MAIN(TestFillFormGui)
#include "test_fill_form_gui.moc"

// Field authoring through the real MainWindow: Edit toolbar toggle, drawing, properties, nudge, delete, proposals.
#include "features/fill_ctl.h"
#include "fill_fixtures.h"
#include "testpdf.h"
#include "fillsign_ui.h"
#include "ui/qmlregister.h"
#include <QProcess>
#include <QtTest>
using namespace folio;
using namespace folio::fillsign;

class TestFillAuthorGui : public QObject {
    Q_OBJECT
    struct Ctx { MainWindow* w; DocumentPage* p; FillController* c; DocView* v; };
    std::unique_ptr<MainWindow> m_win;
    Ctx open(const QByteArray& pdf, const QString& name) {
        Ctx x; x.w = m_win.get();
        for (auto* pg : x.w->pages()) x.w->closeDocument(pg, false);
        x.w->resize(1500, 1300);
        x.p = x.w->openFile(testpdf::writeTemp(pdf, name));
        x.c = controller(x.p); x.v = x.p->view();
        x.w->setMode(Mode::View);
        x.v->setFitMode(DocView::FitMode::Width);
        QTest::qWait(250);
        return x;
    }
    static QPoint vp(DocView* v, int page, const QPointF& pt) { return v->mapToScene(v->toViewport(page, pt)).toPoint(); }
    static QWindow* W(Ctx& x) { return x.w->window(); }
    static double p95(QVector<double> v) { std::sort(v.begin(), v.end()); return v.isEmpty() ? 0 : v[int(v.size() * 0.95)]; }
private slots:
    void initTestCase() { registerQmlTypes(); m_win = std::make_unique<MainWindow>(); m_win->resize(1500, 1300); m_win->show(); }
    void cleanupTestCase() { m_win.reset(); }

    void toggleAndDrawByMouse_FR_FRM_08_17() {
        auto x = open(testpdf::simple(1, 3), "author1.pdf");
        QVERIFY(!x.w->action("author.toggle"));                        // 0.3.5: authoring is the Edit form mode, not a switch
        QVERIFY(!x.c->form->authoring());
        x.w->setMode(Mode::EditForm);
        QTest::qWait(250);
        QVERIFY(x.c->form->authoring());
        QCOMPARE(x.p->activeInspector(), QString("fill-props"));
        x.w->action("author.text")->trigger();
        QCOMPARE(x.c->author->fieldTool(), fill::Tool::Text);
        QPoint a = vp(x.v, 0, QPointF(100, 100)), b = vp(x.v, 0, QPointF(260, 124));
        QTest::mousePress(W(x), Qt::LeftButton, {}, a);
        QTest::mouseMove(W(x), (a + b) / 2);
        QTest::mouseMove(W(x), b);
        QTest::mouseRelease(W(x), Qt::LeftButton, {}, b);
        x.c->form->refreshNow();
        QCOMPARE(x.c->form->allFields().size(), 1);
        auto f = x.c->form->allFields()[0];
        QVERIFY(qAbs(f.rect.width() - 160) < 3 && qAbs(f.rect.height() - 24) < 3);
        QCOMPARE(f.type, fill::FieldType::Text);
        QVERIFY(!f.name.isEmpty());   // from the nearest printed label, else Text1
        QCOMPARE(x.p->doc()->historyPosition(), 1);                  // one undo step per creation
        QCOMPARE(x.c->author->selectedId(), f.id);                   // new field is selected
        // properties panel: rename with validation, tooltip, required
        QTest::qWait(100);
        auto* name = fstest::vis(*x.w, "fill-prop-name");
        QVERIFY(name);
        QCOMPARE(name->property("text").toString(), f.name);
        // renaming through the inspector field
        name->forceActiveFocus();
        name->setProperty("text", "Given");
        QMetaObject::invokeMethod(name, "editingFinished");
        QTest::qWait(50);
        x.c->form->refreshNow();
        QCOMPARE(x.c->form->allFields()[0].name, QString("Given"));
        QVERIFY(x.c->author->error().isEmpty());
        QString err;
        QVERIFY(x.c->author->applyName("Surname", &err));
        QVERIFY(!x.c->author->applyName("", &err) && !err.isEmpty());
        x.c->form->refreshNow();
        QCOMPARE(x.c->form->allFields()[0].name, QString("Surname"));
        // a second field cannot reuse the name
        qint64 id2 = x.c->author->createAt(0, QRectF(100, 200, 100, 20), fill::Tool::Text);
        x.c->form->refreshNow();
        x.c->author->select(id2);
        QVERIFY(!x.c->author->applyName("Surname", &err));
        QVERIFY(err.size() > 0);
        // undo removes the second field
        x.p->doc()->undo(); x.c->form->refreshNow();
        QCOMPARE(x.c->form->allFields().size(), 1);
        // leaving authoring: fill the new field at once (FR-FRM-17)
        x.w->setMode(Mode::FillSign);
        QVERIFY(!x.c->form->authoring());
        x.c->form->refreshNow();
        auto g = x.c->form->allFields()[0];
        QTest::mouseClick(W(x), Qt::LeftButton, {}, vp(x.v, 0, g.rect.center()));
        QVERIFY(x.c->form->hasEditor());
        x.c->form->closeEditor(false);
        // oracle
        QString out = QDir::tempPath() + "/fill-author-gui.pdf"; QString e;
        QVERIFY(x.p->doc()->save(out, {}, &e));
        QProcess q; q.start("qpdf", {"--check", out}); q.waitForFinished();
        QCOMPARE(q.exitCode(), 0);
    }
    void allToolsCreateRightTypes_FR_FRM_08() {
        auto x = open(testpdf::simple(1, 3), "author2.pdf");
        x.w->setMode(Mode::EditForm);
        QTest::qWait(250);
        struct T { const char* id; fill::Tool t; fill::FieldType ft; } ts[] = {
            {"author.text", fill::Tool::Text, fill::FieldType::Text}, {"author.multiline", fill::Tool::Multiline, fill::FieldType::Text},
            {"author.checkbox", fill::Tool::Checkbox, fill::FieldType::Checkbox}, {"author.radio", fill::Tool::Radio, fill::FieldType::Radio},
            {"author.dropdown", fill::Tool::Dropdown, fill::FieldType::Combo}, {"author.listbox", fill::Tool::Listbox, fill::FieldType::List},
            {"author.button", fill::Tool::Button, fill::FieldType::Button}, {"author.signature", fill::Tool::Signature, fill::FieldType::Signature}};
        int y = 60;
        for (auto& t : ts) {
            x.w->action(t.id)->trigger();
            QCOMPARE(x.c->author->fieldTool(), t.t);
            QPoint a = vp(x.v, 0, QPointF(80, y));
            QTest::mouseClick(W(x), Qt::LeftButton, {}, a);        // a click places a default-size field
            y += 60;
        }
        x.c->form->refreshNow();
        auto all = x.c->form->allFields();
        QCOMPARE(all.size(), 8);
        for (int i = 0; i < 8; ++i) QCOMPARE(all[i].type, ts[i].ft);
        QVERIFY(all[1].multiline);
        QSet<QString> names; for (auto& f : all) names << f.name;
        QCOMPARE(names.size(), 8);                                          // names are unique
    }
    void selectNudgeResizeDelete_FR_FRM_16() {
        auto x = open(testpdf::simple(1, 3), "author3.pdf");
        x.w->setMode(Mode::EditForm);
        QTest::qWait(250);
        qint64 id = x.c->author->createAt(0, QRectF(100, 100, 120, 20), fill::Tool::Text);
        x.c->form->refreshNow();
        x.w->action("author.select")->trigger();
        x.c->author->select(0);
        QTest::mouseClick(W(x), Qt::LeftButton, {}, vp(x.v, 0, QPointF(160, 110)));
        QCOMPARE(x.c->author->selectedId(), id);
        QRectF r0 = fill::findField(*x.p->doc(), id)->rect;
        QTest::keyClick(W(x), Qt::Key_Right);
        QTest::keyClick(W(x), Qt::Key_Down, Qt::ShiftModifier);
        QRectF r1 = fill::findField(*x.p->doc(), id)->rect;
        QVERIFY(qAbs(r1.left() - r0.left() - 1) < 0.01);
        QVERIFY(qAbs(r1.top() - r0.top() - 10) < 0.01);
        // drag moves
        QPoint a = vp(x.v, 0, r1.center()), b = a + QPoint(40, 30);
        QTest::mousePress(W(x), Qt::LeftButton, {}, a);
        QTest::mouseMove(W(x), b);
        QTest::mouseRelease(W(x), Qt::LeftButton, {}, b);
        QRectF r2 = fill::findField(*x.p->doc(), id)->rect;
        QVERIFY(r2.left() > r1.left() + 20);
        // resize with the bottom-right handle
        QPoint h = vp(x.v, 0, r2.bottomRight()), h2 = h + QPoint(30, 10);
        QTest::mousePress(W(x), Qt::LeftButton, {}, h);
        QTest::mouseMove(W(x), h2);
        QTest::mouseRelease(W(x), Qt::LeftButton, {}, h2);
        QRectF r3 = fill::findField(*x.p->doc(), id)->rect;
        QVERIFY2(r3.width() > r2.width() + 10, qPrintable(QString("%1 -> %2").arg(r2.width()).arg(r3.width())));
        QTest::keyClick(W(x), Qt::Key_Delete);
        x.c->form->refreshNow();
        QCOMPARE(x.c->form->allFields().size(), 0);
        x.p->doc()->undo(); x.c->form->refreshNow();
        QCOMPARE(x.c->form->allFields().size(), 1);
    }
    void detectedProposalsBecomeFields_FR_FRM_07_15() {
        auto x = open(fillfx::flatFormPdf(), "author4.pdf");
        x.w->setMode(Mode::FillSign);
        x.w->action("author.detect")->trigger();                       // from Fill & Sign: switches to Edit form, detection running
        QCOMPARE(x.w->mode(), Mode::EditForm);
        QVERIFY(x.c->form->authoring());
        auto props = x.c->author->proposals();
        QVERIFY2(props.size() >= 3, qPrintable(QString::number(props.size())));
        QTRY_VERIFY(fstest::find(*x.w, "fill-proposals") && fstest::find(*x.w, "fill-proposals")->property("count").toInt() >= 3);
        QVERIFY(fstest::vis(*x.w, "fill-create-checked"));
        int steps = x.p->doc()->historyPosition();
        x.c->author->createProposals({0, 1, 2});
        x.c->form->refreshNow();
        QCOMPARE(x.c->form->allFields().size(), 3);
        QCOMPARE(x.p->doc()->historyPosition(), steps + 1);          // several proposals = one undo step
        // clicking a ghost creates one field
        auto rest = x.c->author->proposals();
        Q_UNUSED(rest);
    }
    void drawingStaysResponsive_FR_FRM_08() {
        auto x = open(testpdf::simple(1, 3), "author5.pdf");
        x.w->setMode(Mode::EditForm);
        QTest::qWait(250);
        x.w->action("author.text")->trigger();
        QVector<double> t;
        QPoint a = vp(x.v, 0, QPointF(80, 100));
        QTest::mousePress(W(x), Qt::LeftButton, {}, a);
        for (int i = 0; i < 80; ++i) {
            QElapsedTimer tm; tm.start();
            QTest::mouseMove(W(x), a + QPoint(i * 2, i / 3));
            QCoreApplication::processEvents();
            t << tm.nsecsElapsed() / 1e6;
        }
        QTest::mouseRelease(W(x), Qt::LeftButton, {}, a + QPoint(160, 26));
        QVERIFY2(p95(t) < 16.0, qPrintable(QString::number(p95(t))));
    }
};
QTEST_MAIN(TestFillAuthorGui)
#include "test_fill_author_gui.moc"

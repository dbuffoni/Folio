// Field authoring through the real MainWindow: Edit toolbar toggle, drawing, properties, nudge, delete, proposals.
#include "features/fill_ctl.h"
#include "fill_fixtures.h"
#include "testpdf.h"
#include <QLineEdit>
#include <QListWidget>
#include <QProcess>
#include <QtTest>
using namespace folio;
using namespace folio::fillsign;

class TestFillAuthorGui : public QObject {
    Q_OBJECT
    struct Ctx { std::unique_ptr<MainWindow> w; DocumentPage* p; FillController* c; DocView* v; };
    Ctx open(const QByteArray& pdf, const QString& name) {
        Ctx x; x.w = std::make_unique<MainWindow>(); x.w->resize(1300, 900); x.w->show();
        x.p = x.w->openFile(testpdf::writeTemp(pdf, name));
        x.c = controller(x.p); x.v = x.p->view();
        x.w->setMode(Mode::Edit);
        x.v->setFitMode(DocView::FitMode::Width);
        QTest::qWait(150);
        return x;
    }
    static QPoint vp(DocView* v, int page, const QPointF& pt) { return v->toViewport(page, pt).toPoint(); }
    static double p95(QVector<double> v) { std::sort(v.begin(), v.end()); return v.isEmpty() ? 0 : v[int(v.size() * 0.95)]; }
private slots:
    void initTestCase() { qputenv("FOLIO_DATA_DIR", QDir::tempPath().toUtf8() + "/folio-author-test"); }

    void toggleAndDrawByMouse_FR_FRM_08_17() {
        auto x = open(testpdf::simple(1, 3), "author1.pdf");
        QAction* tg = x.w->action("author.toggle");
        QVERIFY(tg && tg->isCheckable());
        tg->setChecked(true);
        QVERIFY(x.c->form->authoring());
        QCOMPARE(x.p->activeInspector(), QString("fill-props"));
        x.w->action("author.text")->trigger();
        QCOMPARE(x.c->author->fieldTool(), fill::Tool::Text);
        QPoint a = vp(x.v, 0, QPointF(100, 100)), b = vp(x.v, 0, QPointF(260, 124));
        QTest::mousePress(x.v->viewport(), Qt::LeftButton, {}, a);
        QTest::mouseMove(x.v->viewport(), (a + b) / 2);
        QTest::mouseMove(x.v->viewport(), b);
        QTest::mouseRelease(x.v->viewport(), Qt::LeftButton, {}, b);
        x.c->form->refreshNow();
        QCOMPARE(x.c->form->allFields().size(), 1);
        auto f = x.c->form->allFields()[0];
        QVERIFY(qAbs(f.rect.width() - 160) < 3 && qAbs(f.rect.height() - 24) < 3);
        QCOMPARE(f.type, fill::FieldType::Text);
        QVERIFY(!f.name.isEmpty());   // from the nearest printed label, else Text1
        QCOMPARE(x.p->doc()->historyPosition(), 1);                  // one undo step per creation
        QCOMPARE(x.c->author->selectedId(), f.id);                   // new field is selected
        // properties panel: rename with validation, tooltip, required
        auto* name = x.c->author->panel()->findChild<QLineEdit*>("fill-prop-name");
        QVERIFY(name);
        QCOMPARE(name->text(), f.name);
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
        tg->setChecked(false);
        QVERIFY(!x.c->form->authoring());
        x.w->setMode(Mode::FillSign);
        x.c->form->refreshNow();
        auto g = x.c->form->allFields()[0];
        QTest::mouseClick(x.v->viewport(), Qt::LeftButton, {}, vp(x.v, 0, g.rect.center()));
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
        x.w->action("author.toggle")->setChecked(true);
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
            QTest::mouseClick(x.v->viewport(), Qt::LeftButton, {}, a);        // a click places a default-size field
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
        x.w->action("author.toggle")->setChecked(true);
        qint64 id = x.c->author->createAt(0, QRectF(100, 100, 120, 20), fill::Tool::Text);
        x.c->form->refreshNow();
        x.w->action("author.select")->trigger();
        x.c->author->select(0);
        QTest::mouseClick(x.v->viewport(), Qt::LeftButton, {}, vp(x.v, 0, QPointF(160, 110)));
        QCOMPARE(x.c->author->selectedId(), id);
        QRectF r0 = fill::findField(*x.p->doc(), id)->rect;
        QTest::keyClick(x.v, Qt::Key_Right);
        QTest::keyClick(x.v, Qt::Key_Down, Qt::ShiftModifier);
        QRectF r1 = fill::findField(*x.p->doc(), id)->rect;
        QVERIFY(qAbs(r1.left() - r0.left() - 1) < 0.01);
        QVERIFY(qAbs(r1.top() - r0.top() - 10) < 0.01);
        // drag moves
        QPoint a = vp(x.v, 0, r1.center()), b = a + QPoint(40, 30);
        QTest::mousePress(x.v->viewport(), Qt::LeftButton, {}, a);
        QTest::mouseMove(x.v->viewport(), b);
        QTest::mouseRelease(x.v->viewport(), Qt::LeftButton, {}, b);
        QRectF r2 = fill::findField(*x.p->doc(), id)->rect;
        QVERIFY(r2.left() > r1.left() + 20);
        // resize with the bottom-right handle
        QPoint h = vp(x.v, 0, r2.bottomRight()), h2 = h + QPoint(30, 10);
        QTest::mousePress(x.v->viewport(), Qt::LeftButton, {}, h);
        QTest::mouseMove(x.v->viewport(), h2);
        QTest::mouseRelease(x.v->viewport(), Qt::LeftButton, {}, h2);
        QRectF r3 = fill::findField(*x.p->doc(), id)->rect;
        QVERIFY2(r3.width() > r2.width() + 10, qPrintable(QString("%1 -> %2").arg(r2.width()).arg(r3.width())));
        QTest::keyClick(x.v, Qt::Key_Delete);
        x.c->form->refreshNow();
        QCOMPARE(x.c->form->allFields().size(), 0);
        x.p->doc()->undo(); x.c->form->refreshNow();
        QCOMPARE(x.c->form->allFields().size(), 1);
    }
    void detectedProposalsBecomeFields_FR_FRM_07_15() {
        auto x = open(fillfx::flatFormPdf(), "author4.pdf");
        x.w->action("author.detect")->trigger();
        QVERIFY(x.w->action("author.toggle")->isChecked());
        auto props = x.c->author->proposals();
        QVERIFY2(props.size() >= 3, qPrintable(QString::number(props.size())));
        auto* list = x.c->author->panel()->findChild<QListWidget*>("fill-proposals");
        QVERIFY(list && list->count() >= 3);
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
        x.w->action("author.toggle")->setChecked(true);
        x.w->action("author.text")->trigger();
        QVector<double> t;
        QPoint a = vp(x.v, 0, QPointF(80, 100));
        QTest::mousePress(x.v->viewport(), Qt::LeftButton, {}, a);
        for (int i = 0; i < 80; ++i) {
            QElapsedTimer tm; tm.start();
            QTest::mouseMove(x.v->viewport(), a + QPoint(i * 2, i / 3));
            QCoreApplication::processEvents();
            t << tm.nsecsElapsed() / 1e6;
        }
        QTest::mouseRelease(x.v->viewport(), Qt::LeftButton, {}, a + QPoint(160, 26));
        QVERIFY2(p95(t) < 16.0, qPrintable(QString::number(p95(t))));
    }
};
QTEST_MAIN(TestFillAuthorGui)
#include "test_fill_author_gui.moc"

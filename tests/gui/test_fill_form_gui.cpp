// Drives the real MainWindow (Qt Quick): form filling, Tab navigation, cover & type, latency.
#include "features/fill_ctl.h"
#include "fill_fixtures.h"
#include "testpdf.h"
#include "fillsign_ui.h"
#include "ui/qmlregister.h"
#include <QElapsedTimer>
#include <QProcess>
#include <QQuickItem>
#include <QtTest>
using namespace folio;
using namespace folio::fillsign;

class TestFillFormGui : public QObject {
    Q_OBJECT
    struct Ctx { MainWindow* w; DocumentPage* p; FillController* c; DocView* v; };
    static QPoint vp(DocView* v, int page, const QPointF& pt) { return v->mapToScene(v->toViewport(page, pt)).toPoint(); }
    static void click(Ctx& x, int page, const QPointF& pt) { x.v->ensureVisible(page, QRectF(pt - QPointF(2, 2), QSizeF(4, 4)), 80); QTest::qWait(20); QTest::mouseClick(x.w->window(), Qt::LeftButton, {}, vp(x.v, page, pt)); }
    static void keys(Ctx& x, const QString& t) { for (QChar c : t) QTest::keyClick(x.w->window(), c.toLatin1()); }
    static void key(Ctx& x, Qt::Key k, Qt::KeyboardModifiers m = {}) { QTest::keyClick(x.w->window(), k, m); }
    static QQuickItem* vis(Ctx& x, const char* name) { return fstest::vis(*x.w, name); }
    static QQuickItem* anyEditor(Ctx& x) { auto* e = vis(x, "fill-editor"); return e ? e : vis(x, "fill-editor-multi-box"); }
    static double p95(QVector<double> v) { std::sort(v.begin(), v.end()); return v.isEmpty() ? 0 : v[int(v.size() * 0.95)]; }
    Ctx open(const QByteArray& pdf, const QString& name, Mode m = Mode::FillSign) {
        Ctx x; x.w = m_win.get();
        for (auto* pg : x.w->pages()) x.w->closeDocument(pg, false);
        x.w->resize(1300, 900);
        x.p = x.w->openFile(testpdf::writeTemp(pdf, name));
        x.c = controller(x.p); x.v = x.p->view();
        x.w->setMode(m);
        x.v->setFitMode(DocView::FitMode::Width);
        QTest::qWait(300);
        x.c->form->refreshNow();
        return x;
    }
    std::unique_ptr<MainWindow> m_win;
    static fill::FormField byName(FillController* c, const QString& n, int nth = 0) {
        for (auto& f : c->form->allFields()) if (f.name == n && nth-- == 0) return f;
        return {};
    }
private slots:
    void initTestCase() { registerQmlTypes(); m_win = std::make_unique<MainWindow>(); m_win->resize(1300, 900); m_win->show(); }
    void cleanupTestCase() { m_win.reset(); }

    void bannerAndFields_FR_FRM_01_02() {
        auto x = open(fillfx::formPdf(), "form1.pdf");
        QCOMPARE(x.c->form->fieldCount(), 7);
        auto* bt = vis(x, "fill-guide-text");                      // the field count is part of the one banner (card 343)
        QVERIFY(bt);
        QVERIFY2(bt->property("text").toString().contains("7"), qPrintable(bt->property("text").toString()));
        QVERIFY(!vis(x, "fill-banner"));                           // never a second banner
        QVERIFY(x.w->action("fill.reset")); QVERIFY(x.w->action("fill.flatten")); QVERIFY(x.w->action("fill.export"));
        // FR-FRM-02 (0.3.5): the tint follows the mode (Fill & Sign tinted, View plain) and View is read-only for forms
        QImage a = x.w->window()->grabWindow();
        x.w->setMode(Mode::View);
        QTest::qWait(60);
        QImage b = x.w->window()->grabWindow();
        QVERIFY(a != b);
        auto nf = byName(x.c, "name");
        click(x, nf.page, nf.rect.center());
        QVERIFY2(!vis(x, "fill-editor"), "View does not open form fields");
        x.w->setMode(Mode::FillSign);
        QTest::qWait(60);
        // the banner can be dismissed
        QVERIFY(fstest::click(*x.w, "fill-guide-dismiss"));
        QTest::qWait(30);
        QVERIFY(!vis(x, "fill-guide"));
    }
    void clickTypeEnterCommitsAndUndoes_FR_FRM_01() {
        auto x = open(fillfx::formPdf(), "form2.pdf");
        auto f = byName(x.c, "name");
        click(x, f.page, f.rect.center());
        auto* ed = vis(x, "fill-editor");
        QVERIFY(ed);
        QCOMPARE(ed->property("maximumLength").toInt(), 10);
        QVERIFY(QRectF(0, 0, x.v->width(), x.v->height()).contains(QRectF(ed->x(), ed->y(), ed->width(), ed->height())));
        keys(x, "Alexander the Great");
        QCOMPARE(ed->property("text").toString(), QString("Alexander "));
        key(x, Qt::Key_Return);
        QVERIFY(!vis(x, "fill-editor"));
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
        click(x, f.page, f.rect.center());
        QVERIFY(vis(x, "fill-editor"));
        keys(x, "Bob");
        key(x, Qt::Key_Tab);                                              // commits, moves to notes
        QCOMPARE(byName(x.c, "name").value, QString("Bob"));
        QVERIFY2(vis(x, "fill-editor-multi-box"), "multiline editor opens on Tab");
        keys(x, "line1");
        key(x, Qt::Key_Return);                                           // newline in multiline
        keys(x, "line2");
        key(x, Qt::Key_Tab);
        QCOMPARE(byName(x.c, "notes").value.replace("\r", ""), QString("line1\nline2"));
        QCOMPARE(x.c->form->focusId(), byName(x.c, "agree").id);         // checkbox is next: focused, not an editor
        QVERIFY(!anyEditor(x));
        key(x, Qt::Key_Space);                                            // Space toggles the focused checkbox
        QVERIFY(byName(x.c, "agree").checked);
        key(x, Qt::Key_Backtab);                                          // Shift+Tab: back to the notes
        QVERIFY(vis(x, "fill-editor-multi-box"));
        key(x, Qt::Key_Escape);
        QVERIFY(!anyEditor(x));
        QCOMPARE(byName(x.c, "notes").value.replace("\r", ""), QString("line1\nline2"));   // Esc cancels, nothing lost
    }
    void checkboxRadioComboList_FR_FRM_01() {
        auto x = open(fillfx::formPdf(), "form4.pdf");
        auto cb = byName(x.c, "agree");
        click(x, cb.page, cb.rect.center());
        QVERIFY(byName(x.c, "agree").checked);
        click(x, cb.page, cb.rect.center());
        QVERIFY(!byName(x.c, "agree").checked);
        auto r1 = byName(x.c, "size", 1);
        click(x, r1.page, r1.rect.center());
        QVERIFY(byName(x.c, "size", 1).checked && !byName(x.c, "size", 0).checked);
        auto cmb = byName(x.c, "country");
        click(x, cmb.page, cmb.rect.center());
        QTest::qWait(50);
        QVERIFY(x.c->form->choiceOpen());
        QVERIFY(vis(x, "fill-choice-list"));                              // the QML popup shows the options
        QVERIFY(x.c->form->choiceOptions().size() >= 2);
        x.c->form->chooseOption(1);
        QCOMPARE(byName(x.c, "country").value, QString("France"));
        QVERIFY(!x.c->form->choiceOpen());
        auto lst = byName(x.c, "colors");
        click(x, lst.page, lst.rect.center());
        QVERIFY(x.c->form->choiceOpen());
        x.c->form->chooseOption(2);
        QCOMPARE(byName(x.c, "colors").values, QStringList{"Blue"});
        // push buttons are shown but do nothing
        auto go = byName(x.c, "go");
        int steps = x.p->doc()->historyPosition();
        click(x, go.page, go.rect.center());
        QCOMPARE(x.p->doc()->historyPosition(), steps);
        QVERIFY(!anyEditor(x));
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
    void exportAndImportFieldData_FR_FRM_05() {
        auto x = open(fillfx::formPdf(), "form5b.pdf");
        fill::setValues(*x.p->doc(), {{byName(x.c, "name").id, "Zed"}}, "t");
        x.c->form->refreshNow();
        const QString json = QDir::tempPath() + "/fill-data.json";
        QFile::remove(json);
        MainWindow::setFileHook([&](const QString& kind, const QString&, const QString&) { Q_UNUSED(kind) return QStringList{json}; });
        x.w->action("fill.export")->trigger();
        QVERIFY(QFile::exists(json));
        x.w->action("fill.reset")->trigger();
        QCOMPARE(byName(x.c, "name").value, QString());
        x.w->action("fill.import")->trigger();
        x.c->form->refreshNow();
        QCOMPARE(byName(x.c, "name").value, QString("Zed"));
        MainWindow::setFileHook(nullptr);
    }
    void rotatedPageEditorPlacement_FR_FRM_01() {
        auto x = open(fillfx::formPdf(90), "form6.pdf");
        auto f = byName(x.c, "name");
        click(x, f.page, f.rect.center());
        auto* ed = vis(x, "fill-editor");
        QVERIFY(ed);
        QPointF want = x.v->mapToScene(x.v->toViewport(f.page, f.rect.center()));
        QPointF got = ed->mapToScene(QPointF(ed->width() / 2, ed->height() / 2));
        QVERIFY(QLineF(want, got).length() < 3);
        QVERIFY(ed->height() > ed->width());                              // a horizontal field on a page rotated by 90 degrees is vertical on screen
        key(x, Qt::Key_Escape);
    }
    void editorFollowsScrolling_FR_FRM_01() {
        auto x = open(fillfx::formPdf(), "form6b.pdf");
        auto f = byName(x.c, "notes");
        click(x, f.page, f.rect.center());
        auto* ed = vis(x, "fill-editor-multi-box");
        QVERIFY(ed);
        double y0 = ed->y();
        x.v->setScrollY(x.v->scrollY() + 30);
        QTest::qWait(30);
        QVERIFY2(ed->y() < y0 - 20 || x.v->scrollY() == 0, qPrintable(QString("%1 -> %2").arg(y0).arg(ed->y())));
        key(x, Qt::Key_Escape);
    }
    void typingLatencyHasNoDocumentWork_FR_FRM_01() {
        auto x = open(fillfx::formPdf(), "form7.pdf");
        auto f = byName(x.c, "notes");
        click(x, f.page, f.rect.center());
        QVERIFY(vis(x, "fill-editor-multi-box"));
        int steps = x.p->doc()->historyPosition();
        QVector<double> t;
        for (int i = 0; i < 150; ++i) {
            QElapsedTimer tm; tm.start();
            QTest::keyClick(x.w->window(), char('a' + i % 26));
            QCoreApplication::processEvents();
            t << tm.nsecsElapsed() / 1e6;
        }
        qInfo() << "typing p95 ms" << p95(t);
        QVERIFY2(p95(t) < 16.0, qPrintable(QString::number(p95(t))));
        QCOMPARE(x.p->doc()->historyPosition(), steps);                   // nothing was written per keystroke
        key(x, Qt::Key_Return, Qt::ControlModifier);
        QCOMPARE(x.p->doc()->historyPosition(), steps + 1);
        // pointer moves over the page are cheap too
        QVector<double> c;
        QPoint base = x.v->mapToScene(QPointF(200, 300)).toPoint();
        for (int i = 0; i < 60; ++i) { QElapsedTimer tm; tm.start(); QTest::mouseMove(x.w->window(), base + QPoint(i * 5, 0)); QCoreApplication::processEvents(); c << tm.nsecsElapsed() / 1e6; }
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
        QTest::mouseMove(x.w->window(), vp(x.v, 0, box->rect.center()));
        QTest::qWait(30);
        click(x, 0, box->rect.center());
        auto* ed = vis(x, "fill-cover-edit");
        QVERIFY(ed);
        keys(x, "12 Main Street");
        key(x, Qt::Key_Return);
        QVERIFY(!vis(x, "fill-cover-edit"));
        QVERIFY2(x.v->tool() != static_cast<Overlay*>(x.c->cover), "FR-FRM-06: the tool is released after one placement");
        auto items = fill::coverTexts(*x.p->doc(), 0);
        QCOMPARE(items.size(), 1);
        QCOMPARE(items[0].text, QString("12 Main Street"));
        QVERIFY(box->rect.adjusted(-2, -2, 2, 2).contains(items[0].rect));    // auto-sized to the area
        // check mark on the square
        x.w->action("fill.cover.check")->trigger();
        const fill::Area* sq = nullptr; for (auto& a : areas) if (a.kind == fill::AreaKind::Checkbox) sq = &a;
        QVERIFY(sq);
        click(x, 0, sq->rect.center());
        auto st = sign::stampsOnPage(*x.p->doc(), 0);
        QCOMPARE(st.size(), 1);
        QVERIFY(st[0].rect.center().x() > sq->rect.left() && st[0].rect.center().x() < sq->rect.right());
        QCOMPARE(x.p->doc()->historyPosition(), 2);
        QVERIFY(x.v->tool() != static_cast<Overlay*>(x.c->cover));
        // Esc ends a tool that was picked but not used
        x.w->action("fill.cover.check")->trigger();
        QCOMPARE(x.v->tool(), static_cast<Overlay*>(x.c->cover));
        key(x, Qt::Key_Escape);
        QVERIFY(x.v->tool() != static_cast<Overlay*>(x.c->cover));
        QString out = QDir::tempPath() + "/fill-flat-gui.pdf";
        QString err; QVERIFY(x.p->doc()->save(out, {}, &err));
        QProcess t; t.start("pdftotext", {out, "-"}); t.waitForFinished();
        QVERIFY(t.readAllStandardOutput().contains("12 Main Street"));
        QProcess q; q.start("qpdf", {"--check", out}); q.waitForFinished(); QCOMPARE(q.exitCode(), 0);
        QVERIFY(!x.w->action("fill.areas"));                                  // FR-FRM-07: no switch, the areas show with the tool
    }
    void fieldsInspectorListsAndSearches_FR_FRM_09() {
        auto x = open(fillfx::formPdf(), "form8.pdf");
        x.w->action("fill.fieldslist")->trigger();
        QTest::qWait(150);
        QCOMPARE(x.p->activeInspector(), QString("fill-props"));
        auto* list = fstest::find(*x.w, "fill-fieldlist");
        QVERIFY(list);
        QCOMPARE(list->property("count").toInt(), 8);
        x.c->form->fieldsModel()->setFilter("not");
        QCOMPARE(list->property("count").toInt(), 1);
        x.c->form->fieldsModel()->setFilter({});
        // clicking a row focuses (opens) that field
        QVERIFY(fstest::click(*x.w, "fill-field-0"));
        QTest::qWait(60);
        QVERIFY(x.c->form->focusId() != 0);
        x.c->form->closeEditor(false);
        x.w->action("fill.fieldslist")->trigger();
        QVERIFY(x.p->activeInspector().isEmpty());
    }
};
QTEST_MAIN(TestFillFormGui)
#include "test_fill_form_gui.moc"

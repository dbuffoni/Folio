// Release 0.3.7: no Detect fields button on the Edit form toolbar (338), Cover and type creates a form field that fits a fill-in line (339),
// no orange or yellow in the UI (337).
#include "features/fill_ctl.h"
#include "fill_fixtures.h"
#include "fillsign_ui.h"
#include "testpdf.h"
#include "ui/qmlregister.h"
#include "ui/themestate.h"
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QtTest>
using namespace folio;
using namespace folio::fillsign;

class TestRelease037 : public QObject {
    Q_OBJECT
    struct Ctx { DocumentPage* p; FillController* c; DocView* v; };
    MainWindow* w = nullptr;
    Ctx open(const QByteArray& pdf, const QString& name, Mode m = Mode::EditForm) {
        for (auto* pg : w->pages()) w->closeDocument(pg, false);
        w->resize(1300, 900);
        Ctx x; x.p = w->openFile(testpdf::writeTemp(pdf, name));
        x.c = controller(x.p); x.v = x.p->view();
        w->setMode(m);
        x.v->setFitMode(DocView::FitMode::Width);
        QTest::qWait(250);
        return x;
    }
    QStringList toolbarTexts() {
        ActionList* tb = w->toolbar(Mode::EditForm);
        QStringList ids;
        for (int i = 0; i < tb->rowCount(); ++i) {
            const QModelIndex ix = tb->index(i, 0);
            if (tb->data(ix, ActionList::KindRole).toString() == "action") ids << tb->data(ix, ActionList::TextRole).toString();
        }
        return ids;
    }
    // the leader area the detector finds on the flat form ("Surname: ____")
    static fill::Area leaderArea(Ctx& x) {
        for (const auto& a : fill::detectPage(*x.p->doc(), 0)) if (a.leader) return a;
        return {};
    }
private slots:
    void initTestCase() { registerQmlTypes(); w = new MainWindow(); w->resize(1300, 900); w->show(); }
    void cleanupTestCase() { delete w; }

    // ---- 338 ----
    void toolbarHasNoDetectFields_338() {
        open(fillfx::flatFormPdf(), "t338a.pdf");
        const QStringList ids = toolbarTexts();
        QVERIFY2(!ids.contains("Detect fields"), qPrintable(ids.join("|")));
        QCOMPARE(ids.first(), QString("Select field"));
        QVERIFY(w->action("author.detect"));                                    // still a command: palette, D key and the banner
    }
    void detectStillRunsFromCommandAndPanel_338() {
        auto x = open(fillfx::flatFormPdf(), "t338b.pdf", Mode::FillSign);
        w->action("author.detect")->trigger();                                  // the Fill & Sign banner and the D key use this
        QTRY_COMPARE(w->mode(), Mode::EditForm);
        QVERIFY(x.c->author->detected());
        QVERIFY(!x.c->author->proposals().isEmpty());
        x.c->author->clearProposals();
        x.c->author->detect();                                                  // the panel button
        QVERIFY(!x.c->author->proposals().isEmpty());
    }

    // ---- 339 ----
    void clickOnLeaderCreatesFittingField_339() {
        auto x = open(fillfx::flatFormPdf(), "t339a.pdf");
        const fill::Area a = leaderArea(x);
        QVERIFY(a.rect.isValid());
        x.c->useTool(x.c->author);
        x.c->author->setSnapTool();
        QTest::qWait(100);                                                      // deferred geometry warm-up
        const int before = x.c->form->allFields().size(), steps = x.p->doc()->historyPosition();
        QVERIFY(x.c->author->snapClick(0, a.rect.center(), false));
        x.c->form->refreshNow();
        QCOMPARE(x.c->form->allFields().size(), before + 1);
        QCOMPARE(x.p->doc()->historyPosition(), steps + 1);                     // one undo step
        auto f = x.c->form->fieldAt(0, a.rect.center());
        QVERIFY(f);
        QCOMPARE(f->type, fill::FieldType::Text);
        QVERIFY(std::abs(f->rect.left() - a.rect.left()) <= 1.0 && std::abs(f->rect.width() - a.rect.width()) <= 1.0);
        QCOMPARE(x.c->author->selectedId(), f->id);
        QCOMPARE(x.c->author->op(), AuthorTool::Op::Select);                    // released after one placement
        // same spot again: nothing new, the existing field is selected
        x.c->author->setSnapTool();
        QVERIFY(x.c->author->snapAt(0, a.rect.center()).taken);
        x.c->author->snapClick(0, a.rect.center(), false);
        x.c->form->refreshNow();
        QCOMPARE(x.c->form->allFields().size(), before + 1);
        QCOMPARE(x.c->author->selectedId(), f->id);
        // undo removes it in one step
        x.p->doc()->undo();
        x.c->form->refreshNow();
        QCOMPARE(x.c->form->allFields().size(), before);
    }
    void shiftKeepsTheTool_339() {
        auto x = open(fillfx::flatFormPdf(), "t339b.pdf");
        const fill::Area a = leaderArea(x);
        x.c->useTool(x.c->author);
        x.c->author->setSnapTool();
        QTest::qWait(100);
        x.c->author->snapClick(0, a.rect.center(), true);
        QCOMPARE(x.c->author->op(), AuthorTool::Op::Snap);
    }
    void spotWithCoverTextIsTaken_339() {
        auto x = open(fillfx::flatFormPdf(), "t339c.pdf");
        const fill::Area a = leaderArea(x);
        fill::addCoverText(*x.p->doc(), 0, a.rect, "Lovelace", fill::CoverStyle{});
        x.c->useTool(x.c->author);
        x.c->author->setSnapTool();
        QTest::qWait(100);
        const int before = x.c->form->allFields().size();
        QVERIFY(x.c->author->snapAt(0, a.rect.center()).taken);
        x.c->author->snapClick(0, a.rect.center(), false);
        QCOMPARE(x.c->form->allFields().size(), before);
    }
    void fallsBackToLineHeightAndAvailableFromPalette_339() {
        auto x = open(fillfx::flatFormPdf(), "t339d.pdf");
        QVERIFY(w->action("author.snap"));
        w->action("author.snap")->trigger();
        QCOMPARE(x.c->author->op(), AuthorTool::Op::Snap);
        QTest::qWait(100);
        const auto r = x.c->author->snapAt(0, QPointF(300, 500));              // open page: no leader here
        QVERIFY(!r.snapped);
        QVERIFY(r.rect.height() < 40 && r.rect.width() < 400);                  // never an arbitrary huge box
        const QStringList ids = toolbarTexts();
        QVERIFY2(ids.contains("Cover and type"), qPrintable(ids.join("|")));
    }
    void hoverIsQuick_339() {
        auto x = open(fillfx::flatFormPdf(), "t339e.pdf");
        x.c->useTool(x.c->author); x.c->author->setSnapTool();
        QTest::qWait(100);
        QVector<double> ts;
        for (int i = 0; i < 20; ++i) { QElapsedTimer t; t.start(); x.c->author->snapAt(0, QPointF(100 + i * 5, 70)); ts << t.nsecsElapsed() / 1e6; }
        std::sort(ts.begin(), ts.end());
        QVERIFY2(ts.last() < 50, qPrintable(QString::number(ts.last())));
    }

    // ---- 337 ----
    void noQmlUsesTheWarningColour_337() {
        const QString dir = QFileInfo(QStringLiteral(__FILE__)).absoluteDir().absoluteFilePath("../../qml");
        QVERIFY(QDir(dir).exists());
        QDirIterator it(dir, {"*.qml"}, QDir::Files, QDirIterator::Subdirectories);
        int n = 0;
        while (it.hasNext()) {
            const QString f = it.next(); QFile fl(f); QVERIFY(fl.open(QIODevice::ReadOnly));
            const QString s = QString::fromUtf8(fl.readAll()); ++n;
            for (const char* bad : {"Theme.warning", "#d97706", "#fbbf24", "#fff0c8"}) QVERIFY2(!s.contains(QLatin1String(bad)), qPrintable(f + " " + bad));
        }
        QVERIFY(n > 20);
    }

    // Visual checks (FOLIO_SHOTS_DIR=/tmp/x build/test_release037 screenshots).
    void screenshots() {
        if (uishots::shotsDir().isEmpty()) QSKIP("set FOLIO_SHOTS_DIR to write the screenshots");
        const QList<QSize> sizes = {{800, 600}, {1024, 700}, {1360, 860}, {1920, 1080}};
        for (bool dark : {false, true}) {
            ThemeState::instance().setDark(dark);
            const QString th = dark ? "dark" : "light";
            for (QSize sz : sizes) {
                const QString tag = QString("%1x%2-%3").arg(sz.width()).arg(sz.height()).arg(th);
                auto x = open(fillfx::flatFormPdf(), "shots037.pdf");
                w->resize(sz.width(), sz.height());
                const fill::Area a = leaderArea(x);
                x.c->useTool(x.c->author); x.c->author->setSnapTool();
                QTest::qWait(300);
                { PageHit hh; hh.page = 0; hh.pt = a.rect.center(); x.c->author->mouseMove(*x.v, hh, nullptr); }
                uishots::save(uishots::shoot(*w, sz, 400), QString("editform-cover-type-ghost-%1").arg(tag));
                x.c->author->snapClick(0, a.rect.center(), false);
                uishots::save(uishots::shoot(*w, sz, 400), QString("editform-cover-type-created-%1").arg(tag));
            }
        }
        ThemeState::instance().setDark(false);
        w->resize(1300, 900);
    }
};
QTEST_MAIN(TestRelease037)
#include "test_release037.moc"

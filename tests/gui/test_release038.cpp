// Release 0.3.8: one coherent OCR / Detect / Auto-fill / AI pipeline (342), Cover and type in Fill & Sign (340), Read text with AI (281),
// the one banner (343). No network: the AI is a fake override. Tags: FR-FRM-15, FR-AIF-xx, FR-OCR-xx.
#include "core/edit_content.h"
#include "core/edit_text.h"
#include "core/netfetch.h"
#include "core/opt_ocr.h"
#include "core/secrets.h"
#include "core/smartfill.h"
#include "features/fill_ctl.h"
#include "features/fill_guide.h"
#include "features/opt_ocr_ui.h"
#include "fill_fixtures.h"
#include "fillsign_ui.h"
#include "testpdf.h"
#include "ui/qmlregister.h"
#include "ui/settings.h"
#include "ui/themestate.h"
#include <QBuffer>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QPainter>
#include <QJsonDocument>
#include <QProcess>
#include <QtTest>
using namespace folio;
using namespace folio::fillsign;

class TestRelease038 : public QObject {
    Q_OBJECT
    struct Ctx { DocumentPage* p; FillController* c; DocView* v; GuideController* g; };
    MainWindow* w = nullptr;
    Ctx open(const QByteArray& pdf, const QString& name, Mode m = Mode::FillSign) {
        for (auto* pg : w->pages()) w->closeDocument(pg, false);
        w->resize(1300, 900);
        Ctx x; x.p = w->openFile(testpdf::writeTemp(pdf, name));
        x.c = controller(x.p); x.v = x.p->view(); x.g = x.p->findChild<GuideController*>("fill-guide");
        w->setMode(m);
        x.v->setFitMode(DocView::FitMode::Width);
        QTest::qWait(250);
        return x;
    }
    static QByteArray scanPdf() {
        QImage im(1275, 825, QImage::Format_RGB32); im.fill(Qt::white);
        QByteArray png; { QBuffer b(&png); b.open(QIODevice::WriteOnly); im.save(&b, "PNG"); }
        std::unique_ptr<PdfDoc> d0(testpdf::open(testpdf::build({testpdf::PageSpec{}})));
        d0->edit("scan", [&] { edit::placeImage(*d0, 0, png, QRectF(0, 0, 595, 385)); });
        return d0->toBytes();
    }
    static QByteArray namedForm(const QStringList& names) {
        std::unique_ptr<PdfDoc> d(testpdf::open(testpdf::simple(1, 3)));
        QVector<fill::FieldSpec> specs;
        double y = 200;
        for (const QString& n : names) { fill::FieldSpec f; f.tool = fill::Tool::Text; f.name = n; f.page = 0; f.rect = QRectF(72, y, 220, 20); f.tooltip = n; specs << f; y += 40; }
        fill::createFields(*d, specs, "Add");
        return d->toBytes();
    }
    static QByteArray envelope(const QJsonObject& content) {
        return QJsonDocument(QJsonObject{{"choices", QJsonArray{QJsonObject{{"message", QJsonObject{{"content", QString::fromUtf8(QJsonDocument(content).toJson(QJsonDocument::Compact))}}}}}}}).toJson(QJsonDocument::Compact);
    }
    static void configureAi() {
        secrets::setMemoryOnly(true);
        smartfill::AiConfig c; c.baseUrl = "https://ai.example.test/v1"; c.model = "m-test"; c.apiKey = "sk-test";
        smartfill::saveConfig(c);
        settings::store().remove("ai/preflightOk");
    }
    static void resetProfiles() { for (auto& p : profiles().profiles()) profiles().remove(p.id); invalidateProfile(); }
    static void makeProfile() {
        QString id = profiles().create("Me", {"identity", "address", "contacts"});
        profiles().setValue(id, "full_name", "Ada Lovelace");
        profiles().setValue(id, "first_name", "Ada");
        profiles().setValue(id, "last_name", "Lovelace");
        profiles().setValue(id, "email", "ada@example.org");
        profiles().setValue(id, "city", "London");
        invalidateProfile();
    }
    // the fake service answers the three requests by what they ask for
    struct Fake { int read = 0, locate = 0, match = 0; };
    static void fakeAi(Fake* f) {
        net::setOverride([f](const net::Request& r) {
            const QByteArray b = r.body;
            net::Response a; a.status = 200;
            if (b.contains("Read all the text")) {
                ++f->read;
                QJsonArray lines{QJsonObject{{"text", "Surname: ______"}, {"box", QJsonArray{60, 100, 560, 160}}}, QJsonObject{{"text", "City: ______"}, {"box", QJsonArray{60, 300, 560, 360}}}};
                a.body = envelope(QJsonObject{{"lines", lines}});
            } else if (b.contains("List every blank")) {
                ++f->locate;
                QJsonArray fields{QJsonObject{{"label", "Surname"}, {"kind", "line"}, {"box", QJsonArray{300, 200, 900, 208}}}, QJsonObject{{"label", "City"}, {"kind", "line"}, {"box", QJsonArray{300, 400, 900, 408}}}};
                a.body = envelope(QJsonObject{{"fields", fields}});
            } else {
                ++f->match;
                a.body = envelope(QJsonObject{{"mappings", QJsonArray{}}});
            }
            return a;
        });
    }
    static fill::Area leaderArea(Ctx& x) {
        for (const auto& a : fill::detectPage(*x.p->doc(), 0)) if (a.leader) return a;
        return {};
    }
private slots:
    void initTestCase() { registerQmlTypes(); w = new MainWindow(); w->resize(1300, 900); w->show(); }
    void cleanup() { MainWindow::setDialogHook(nullptr); net::setOverride({}); }
    void cleanupTestCase() { MainWindow::setDialogHook(nullptr); delete w; }

    // ---- 342: one pipeline ----
    void oneAreaCacheServesEveryone_342() {
        auto x = open(fillfx::flatFormPdf(), "t342a.pdf");
        const auto direct = fill::detectPage(*x.p->doc(), 0);
        const auto& shared = x.c->areas->get(0).areas;
        QCOMPARE(shared.size(), direct.size());                                   // the same detector as Detect fields
        QCOMPARE(x.c->cover->areas(0).size(), direct.size());                     // Cover and type and Auto-fill read the one cache
        const void* first = &x.c->areas->get(0);
        QCOMPARE(&x.c->areas->get(0), first);                                     // cached for the generation: no second computation
        x.p->doc()->edit("touch", [&] {}, {});
        QVERIFY(!x.c->areas->cached(0));                                          // a changed document drops it
    }
    void autofillRunsOnlyWhenPressed_342() {
        resetProfiles(); makeProfile();
        auto x = open(namedForm({"Full name", "Email", "City"}), "t342b.pdf");
        x.p->showInspector("fill-autofill");                                      // opening the panel does not match anything
        QTest::qWait(300);
        QCOMPARE(x.c->autofill->rowCount(), 0);
        QVERIFY(fstest::vis(*w, "autofill-run"));
        QVERIFY(fstest::click(*w, "autofill-run"));                               // pressing Auto-fill does
        QTRY_VERIFY(x.c->autofill->rowCount() >= 3);
        resetProfiles();
    }
    void flatPageAutofillCreatesRealFieldsInOneStep_342() {
        resetProfiles(); makeProfile();
        auto x = open(fillfx::flatFormPdf(), "t342c.pdf");
        QCOMPARE(fill::listFields(*x.p->doc()).size(), 0);
        x.c->autofill->run();                                                     // detects the fields itself, then matches
        QVERIFY(x.c->autofill->rowCount() >= 2);
        const int steps = x.p->doc()->historyPosition();
        x.c->autofill->apply();
        QCOMPARE(x.p->doc()->historyPosition(), steps + 1);                       // create + fill together: one undo step
        const auto fields = fill::listFields(*x.p->doc());
        int filled = 0; for (const auto& f : fields) filled += !f.value.isEmpty();
        QVERIFY(fields.size() >= 2 && filled >= 2);
        QVERIFY(fill::coverTexts(*x.p->doc(), 0).isEmpty());                      // real fields, not cover text
        const QString out = QDir::tempPath() + "/t342c-out.pdf"; QString err;
        QVERIFY(x.p->doc()->save(out, {}, &err));
        QProcess q; q.start("qpdf", {"--check", out}); q.waitForFinished();
        QVERIFY2(q.exitCode() == 0, qPrintable(QString::fromUtf8(q.readAllStandardError() + q.readAllStandardOutput())));
        QProcess t; t.start("mutool", {"show", out, "trailer"}); t.waitForFinished();
        QVERIFY(t.exitCode() == 0);
        x.p->doc()->undo();
        QCOMPARE(fill::listFields(*x.p->doc()).size(), 0);
        resetProfiles();
    }
    void scopeIsThePageOrAllPages_342() {
        resetProfiles(); makeProfile();
        std::unique_ptr<PdfDoc> d(testpdf::open(testpdf::simple(2, 3)));
        fill::FieldSpec f1; f1.tool = fill::Tool::Text; f1.name = "Full name"; f1.page = 0; f1.rect = QRectF(72, 200, 220, 20); f1.tooltip = "Full name";
        fill::FieldSpec f2 = f1; f2.name = "City"; f2.page = 1; f2.tooltip = "City";
        fill::createFields(*d, {f1, f2}, "Add");
        auto x = open(d->toBytes(), "t342d.pdf");
        x.c->autofill->run();
        QCOMPARE(x.c->autofill->scopePages(), QList<int>({0}));
        const int one = x.c->autofill->rowCount();
        x.c->autofill->setAllPages(true);
        QCOMPARE(x.c->autofill->scopePages().size(), 2);
        x.c->autofill->run();
        QVERIFY(x.c->autofill->rowCount() > one);                                 // the same "All N pages" choice as Detect fields
        x.p->showInspector("fill-autofill"); QTest::qWait(300);
        QVERIFY(fstest::vis(*w, "autofill-all-pages"));
        resetProfiles();
    }
    void scanIsReadDetectedAndMatchedInOneStep_342() {
        if (!opt::ocrAvailable()) QSKIP("tesseract not available");
        resetProfiles(); makeProfile();
        QImage im(1650, 700, QImage::Format_RGB32); im.fill(Qt::white);
        { QPainter p(&im); p.setPen(Qt::black); QFont f("DejaVu Sans"); f.setPixelSize(100); p.setFont(f); p.drawText(40, 200, "Surname:"); p.drawText(40, 450, "City:"); }
        QByteArray png; { QBuffer b(&png); b.open(QIODevice::WriteOnly); im.save(&b, "PNG"); }
        std::unique_ptr<PdfDoc> d0(testpdf::open(testpdf::build({testpdf::PageSpec{}})));
        d0->edit("scan", [&] { edit::placeImage(*d0, 0, png, QRectF(0, 100, 595, 248)); });
        auto x = open(d0->toBytes(), "t342e.pdf");
        QVERIFY(x.p->doc()->textLines(0).isEmpty());
        x.g->refresh();
        QCOMPARE(x.g->state(), QString("scan-no-text"));
        QElapsedTimer t; t.start();
        x.g->run();                                                               // the one primary button: OCR, detect, match, review list
        QVERIFY2(!x.p->doc()->textLines(0).isEmpty(), "the text was read first");
        QCOMPARE(w->mode(), Mode::FillSign);                                      // without leaving the mode
        QVERIFY2(x.c->autofill->rowCount() >= 1, "a reviewable list of matched values");
        QCOMPARE(x.p->activeInspector(), QString("fill-autofill"));
        resetProfiles();
    }
    void aiIsOfferedNeverStartedAndAsksOncePerAction_342() {
        resetProfiles(); makeProfile(); configureAi();
        auto x = open(scanPdf(), "t342f.pdf");
        Fake f; fakeAi(&f);
        int prompts = 0; QVariantMap seen;
        MainWindow::setDialogHook([&](const QString& n, const QVariantMap& props, QVariantMap& res) {
            if (n != "fillsign/FillSmartPreflight") return false;
            ++prompts; seen = props; res["accepted"] = true; res["remember"] = false; return true;
        });
        x.c->autofill->run();                                                     // local only
        QTest::qWait(150);
        QCOMPARE(prompts, 0); QCOMPARE(f.read + f.locate + f.match, 0);          // offered, never started
        QVERIFY(x.c->ai->active());
        QVERIFY(x.c->ai->has(AiStep::DetectFields));
        x.c->ai->setChecked(0, true);
        QVERIFY(!x.c->ai->checked().isEmpty());
        x.c->ai->run();                                                           // "Try with AI": every ticked step, ONE permission
        QCOMPARE(prompts, 1);
        QVERIFY(seen.value("pages").toInt() >= 1);
        QVERIFY(!seen.value("host").toString().isEmpty());
        QVERIFY(f.locate >= 1);
        resetProfiles();
    }
    void declinedPermissionSendsNothing_342() {
        resetProfiles(); makeProfile(); configureAi();
        auto x = open(scanPdf(), "t342g.pdf");
        Fake f; fakeAi(&f);
        int prompts = 0;
        MainWindow::setDialogHook([&](const QString& n, const QVariantMap&, QVariantMap& res) { if (n != "fillsign/FillSmartPreflight") return false; ++prompts; res["accepted"] = false; return true; });
        x.c->autofill->run();
        x.c->ai->run();
        QCOMPARE(prompts, 1);
        QCOMPARE(f.read + f.locate + f.match, 0);
        resetProfiles();
    }
    void autofillWithAiCallsOnePermissionForAllSteps_342() {
        resetProfiles(); makeProfile(); configureAi();
        auto x = open(scanPdf(), "t342h.pdf");
        Fake f; fakeAi(&f);
        int prompts = 0; QVariantMap seen;
        MainWindow::setDialogHook([&](const QString& n, const QVariantMap& props, QVariantMap& res) {
            if (n != "fillsign/FillSmartPreflight") return false;
            ++prompts; seen = props; res["accepted"] = true; res["remember"] = false; return true;
        });
        x.c->autofill->runAi({AiStep::ReadText, AiStep::DetectFields, AiStep::MatchValues});
        QCOMPARE(prompts, 1);                                                     // one dialog for three steps
        QVERIFY(seen.value("steps").toStringList().size() == 3);
        QVERIFY(!seen.value("estimate").toString().isEmpty());                    // one total cost
        QVERIFY(f.read >= 1 && f.locate >= 1);
        resetProfiles();
    }
    void sharedReasonTexts_342() {
        QVERIFY(!aiReasonText(AiStep::DetectFields, fill::AiReason::Scanned).isEmpty());
        QVERIFY(!aiReasonText(AiStep::MatchValues, fill::AiReason::Few).isEmpty());
        QVERIFY(!aiReasonReadText().isEmpty());
        QCOMPARE(aiStepName(AiStep::ReadText), QString("Read text with AI"));
        QCOMPARE(aiStepName(AiStep::DetectFields), QString("Detect fields with AI"));
        QCOMPARE(aiStepName(AiStep::MatchValues), QString("Auto-fill with AI"));
        // the commands of the fallbacks exist (menu and palette) and have no shortcut of their own
        for (const char* id : {"ai.readtext", "ai.detect", "ai.autofill"}) { QVERIFY(w->action(id)); QVERIFY(w->action(id)->shortcut().isEmpty()); }
    }
    void oldNamesAreGone_342() {
        QStringList ids;
        for (const QString& s : {QStringLiteral("Find boxes and auto-fill"), QStringLiteral("Find fields with AI"), QStringLiteral("Recognise text"), QStringLiteral("Read the text")})
            for (const QString& f : {QStringLiteral("src/features/fill_guide.cpp"), QStringLiteral("src/features/fill_author_tool.cpp"), QStringLiteral("src/features/profile_ui.cpp"), QStringLiteral("src/features/opt_feature.cpp"), QStringLiteral("qml/fillsign/FillGuideBanner.qml")}) {
                QFile file(QFileInfo(QStringLiteral(__FILE__)).dir().absoluteFilePath("../../" + f));
                if (!file.open(QIODevice::ReadOnly)) continue;
                QVERIFY2(!QString::fromUtf8(file.readAll()).contains(s), qPrintable(s + " in " + f));
            }
    }

    // ---- 340: Cover and type in Fill & Sign ----
    void coverAndTypeIsInFillSign_340() {
        auto x = open(fillfx::flatFormPdf(), "t340a.pdf");
        QVERIFY(w->action("fill.cover.snap"));
        QVERIFY(w->action("author.snap"));                                        // one tool, two entry points
        ActionList* tb = w->toolbar(Mode::FillSign);
        bool found = false;
        for (int i = 0; i < tb->rowCount(); ++i) found = found || tb->data(tb->index(i, 0), ActionList::TextRole).toString().contains("Cover and");
        QVERIFY(found);
        QVERIFY(!w->action("fill.cover.snap")->shortcut().isEmpty());
    }
    void clickCreatesFieldAndTypingIsEnabled_340() {
        auto x = open(fillfx::flatFormPdf(), "t340b.pdf");
        const fill::Area a = leaderArea(x);
        QVERIFY(a.rect.isValid());
        w->action("fill.cover.snap")->trigger();
        QCOMPARE(w->mode(), Mode::FillSign);                                      // no switch of mode
        QVERIFY(x.v->tool() == x.c->author);
        QTest::qWait(150);                                                        // deferred geometry warm-up, never in the mouse handler
        const int steps = x.p->doc()->historyPosition();
        QVERIFY(x.c->author->snapClick(0, a.rect.center(), false));
        x.c->form->refreshNow();
        QCOMPARE(x.p->doc()->historyPosition(), steps + 1);                       // one undo step per placement
        auto f = x.c->form->fieldAt(0, a.rect.center());
        QVERIFY(f);
        QCOMPARE(f->type, fill::FieldType::Text);
        QVERIFY(std::abs(f->rect.left() - a.rect.left()) <= 1.0 && std::abs(f->rect.width() - a.rect.width()) <= 1.0);
        QCOMPARE(x.c->form->editorKind(), QString("text"));                       // the caret is already in the new field
        QCOMPARE(x.c->form->focusId(), f->id);
        QVERIFY(x.v->tool() != x.c->author);                                      // released after one placement
        QCOMPARE(w->mode(), Mode::FillSign);
        x.c->form->setEditorText("Lovelace");
        x.c->form->closeEditor(true);
        QCOMPARE(fill::findField(*x.p->doc(), f->id)->value, QString("Lovelace"));
        // taken spot: nothing new, the existing field opens for editing
        w->action("fill.cover.snap")->trigger();
        QTest::qWait(100);
        const int count = fill::listFields(*x.p->doc()).size();
        x.c->author->snapClick(0, a.rect.center(), false);
        QCOMPARE(fill::listFields(*x.p->doc()).size(), count);
        QCOMPARE(x.c->form->focusId(), f->id);
        // the written PDF
        const QString out = QDir::tempPath() + "/t340b-out.pdf"; QString err;
        QVERIFY(x.p->doc()->save(out, {}, &err));
        QProcess q; q.start("qpdf", {"--check", out}); q.waitForFinished();
        QVERIFY(q.exitCode() == 0);
        QProcess t; t.start("pdftotext", {out, "-"}); t.waitForFinished();
        QVERIFY(t.exitCode() == 0);
        x.p->doc()->undo(); x.p->doc()->undo();
        QCOMPARE(fill::listFields(*x.p->doc()).size(), 0);
    }
    void shiftKeepsToolAndEscapeReleases_340() {
        auto x = open(fillfx::flatFormPdf(), "t340c.pdf");
        const fill::Area a = leaderArea(x);
        w->action("fill.cover.snap")->trigger();
        QTest::qWait(150);
        x.c->author->snapClick(0, a.rect.center(), true);
        QVERIFY(x.v->tool() == x.c->author);
        QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        x.c->author->keyPress(*x.v, &esc);
        QVERIFY(x.v->tool() != x.c->author);
    }
    void modeChangeReleasesTheTool_340() {
        auto x = open(fillfx::flatFormPdf(), "t340d.pdf");
        w->action("fill.cover.snap")->trigger();
        QVERIFY(x.v->tool() == x.c->author);
        w->setMode(Mode::View);
        QVERIFY(x.v->tool() != x.c->author);
    }
    void hoverStaysFast_340() {
        auto x = open(fillfx::flatFormPdf(), "t340e.pdf");
        const fill::Area a = leaderArea(x);
        w->action("fill.cover.snap")->trigger();
        QTest::qWait(200);
        QVector<double> ts;
        for (int i = 0; i < 60; ++i) {
            PageHit hh; hh.page = 0; hh.pt = a.rect.center() + QPointF(i, 0);
            QElapsedTimer t; t.start();
            x.c->author->mouseMove(*x.v, hh, nullptr);
            ts << t.nsecsElapsed() / 1e6;
        }
        std::sort(ts.begin(), ts.end());
        QVERIFY2(ts[int(ts.size() * 0.95)] < 8.0, qPrintable(QString::number(ts[int(ts.size() * 0.95)])));       // p95 under the 8 ms budget
    }
    void detectionNeverRunsInTheMouseHandlerOn300Pages_340() {
        auto x = open(testpdf::simple(300, 3), "t340f.pdf");
        w->action("fill.cover.snap")->trigger();
        QVERIFY(!x.c->areas->cached(0));
        PageHit hh; hh.page = 0; hh.pt = QPointF(100, 100);
        QElapsedTimer t; t.start();
        x.c->author->mouseMove(*x.v, hh, nullptr);
        QVERIFY2(t.elapsed() < 8, qPrintable(QString::number(t.elapsed())));      // geometry not cached yet: the handler does not wait for it
        QTRY_VERIFY(x.c->areas->cached(0));
    }

    // ---- 281: Read text with AI ----
    void parseAndSplitTranscription_281() {
        const QByteArray body = envelope(QJsonObject{{"lines", QJsonArray{QJsonObject{{"text", "Hello big world"}, {"box", QJsonArray{100, 100, 700, 150}}},
                                                                       QJsonObject{{"text", ""}, {"box", QJsonArray{0, 0, 10, 10}}},
                                                                       QJsonObject{{"text", "bad"}, {"box", QJsonArray{1, 2}}}}}});
        const auto r = smartfill::parseTranscribe(body, QSize(1000, 1000), QSizeF(500, 500));
        QVERIFY(r.error.isEmpty());
        QCOMPARE(r.lines.size(), 1);                                              // empty and malformed lines are dropped
        QCOMPARE(r.lines[0].box, QRectF(50, 50, 300, 25));                        // pixels to points
        const auto words = opt::wordsFromLine(r.lines[0].text, r.lines[0].box);
        QCOMPARE(words.size(), 3);
        QVERIFY(words[0].box.right() <= words[1].box.left() && words[1].box.right() <= words[2].box.left());
        QVERIFY(words.last().box.right() <= r.lines[0].box.right() + 0.01);
        QVERIFY(smartfill::parseTranscribe("{\"error\":{\"message\":\"boom\"}}", QSize(10, 10), QSizeF(10, 10)).error == "boom");
    }
    void readTextWithAiWritesTheTextLayer_281() {
        resetProfiles(); makeProfile(); configureAi();
        auto x = open(scanPdf(), "t281a.pdf");
        Fake f; fakeAi(&f);
        int prompts = 0; QVariantMap seen;
        MainWindow::setDialogHook([&](const QString& n, const QVariantMap& props, QVariantMap& res) {
            if (n != "fillsign/FillSmartPreflight") return false;
            ++prompts; seen = props; res["accepted"] = true; res["remember"] = false; return true;
        });
        QVERIFY(x.p->doc()->textLines(0).isEmpty());
        const int steps = x.p->doc()->historyPosition();
        w->action("ai.readtext")->trigger();                                      // menu / palette command, reached from the notice
        QCOMPARE(prompts, 1);
        QVERIFY(!seen.value("steps").toStringList().isEmpty());                   // the same pre-flight, with the image and the cost
        QCOMPARE(f.read, 1);
        QVERIFY2(!x.p->doc()->textLines(0).isEmpty(), "the text is in the document");
        QCOMPARE(x.p->doc()->historyPosition(), steps + 1);                       // the usual Undo, one step
        const QString out = QDir::tempPath() + "/t281a-out.pdf"; QString err;
        QVERIFY(x.p->doc()->save(out, {}, &err));
        QProcess t; t.start("pdftotext", {out, "-"}); t.waitForFinished();
        QVERIFY2(QString::fromUtf8(t.readAllStandardOutput()).contains("Surname"), "the model's text is searchable");
        QProcess q; q.start("qpdf", {"--check", out}); q.waitForFinished();
        QVERIFY(q.exitCode() == 0);
        x.p->doc()->undo();
        QVERIFY(x.p->doc()->textLines(0).isEmpty());
        resetProfiles();
    }
    void fewWordsOffersReadTextWithAi_281() {
        if (!opt::ocrAvailable()) QSKIP("tesseract not available");
        resetProfiles(); makeProfile(); configureAi();
        auto x = open(scanPdf(), "t281b.pdf");                                     // a blank scan: the local reading finds nothing
        Fake f; fakeAi(&f);
        x.c->autofill->run();
        QVERIFY(x.c->ai->has(AiStep::ReadText));                                  // a notice, not a toast; offered, never started
        QCOMPARE(f.read, 0);
        QVERIFY(x.c->ai->reason(AiStep::ReadText).contains("recognised"));
        resetProfiles();
    }
    void declinedReadTextSendsNothing_281() {
        resetProfiles(); makeProfile(); configureAi();
        auto x = open(scanPdf(), "t281c.pdf");
        Fake f; fakeAi(&f);
        MainWindow::setDialogHook([&](const QString& n, const QVariantMap&, QVariantMap& res) { if (n != "fillsign/FillSmartPreflight") return false; res["accepted"] = false; return true; });
        w->action("ai.readtext")->trigger();
        QCOMPARE(f.read, 0);
        QVERIFY(x.p->doc()->textLines(0).isEmpty());
        resetProfiles();
    }

    // ---- 343: the one banner ----
    void bannerNamesAndSecondaries_343() {
        resetProfiles(); makeProfile();
        auto x = open(fillfx::flatFormPdf(), "t343a.pdf");
        x.g->refresh();
        QVERIFY(x.g->shown());
        QCOMPARE(x.g->state(), QString("flat"));
        QCOMPARE(x.g->actionText(), QString("Auto-fill"));
        QCOMPARE(x.g->secondaryText(), QString("Detect fields"));
        QVERIFY(x.g->secondary2Text().isEmpty());
        auto y = open(namedForm({"Name", "City"}), "t343b.pdf");
        y.g->refresh();
        QCOMPARE(y.g->state(), QString("fillable"));
        QVERIFY2(y.g->text().contains("2 field"), qPrintable(y.g->text()));       // the field count is part of the one banner
        QCOMPARE(y.g->actionText(), QString("Auto-fill"));
        resetProfiles();
    }
    void neverTwoBannersAtOnce_343() {
        auto x = open(fillfx::formPdf(), "t343c.pdf");
        x.g->refresh();
        QTest::qWait(100);
        QList<QQuickItem*> banners;
        for (const char* n : {"fill-guide", "fill-banner", "ocr-banner"}) { QList<QQuickItem*> l; fstest::collect(w->window()->contentItem(), n, l); for (auto* i : l) if (i->isVisible() && i->width() > 0) banners << i; }
        QCOMPARE(banners.size(), 1);
        QVERIFY(!fstest::find(*w, "fill-banner"));
        QVERIFY(!fstest::find(*w, "ocr-banner"));
        for (Mode m : {Mode::View, Mode::Annotate, Mode::Edit, Mode::EditForm, Mode::FillSign}) {
            w->setMode(m); QTest::qWait(50); x.g->refresh();
            QList<QQuickItem*> l; fstest::collect(w->window()->contentItem(), "fill-guide", l);
            int visible = 0; for (auto* i : l) visible += i->isVisible() && i->width() > 0;
            QVERIFY2(visible <= 1, qPrintable(QString::number(int(m))));
        }
    }
    void scanBannerInOtherModesIsTheOcrAction_343() {
        if (!opt::ocrAvailable()) QSKIP("tesseract not available");
        auto x = open(scanPdf(), "t343d.pdf", Mode::View);
        x.g->refresh();
        QCOMPARE(x.g->kind(), QString("scan"));
        QCOMPARE(x.g->actionText(), QString("Read text (OCR)"));
        w->setMode(Mode::FillSign); x.g->refresh();
        QCOMPARE(x.g->kind(), QString("scanned"));                                // still one banner, now with the Fill & Sign next step
    }
    void aiOfferShowsInTheBannerWithTicks_343() {
        resetProfiles(); makeProfile(); configureAi();
        auto x = open(scanPdf(), "t343e.pdf");
        Fake f; fakeAi(&f);
        x.g->refresh();
        x.g->run();                                                               // Auto-fill on a scan with little to find
        x.g->refresh();
        QVERIFY(x.g->shown());
        QCOMPARE(x.g->kind(), QString("ai"));
        QCOMPARE(x.g->actionText(), QString("Try with AI"));
        QVERIFY(x.c->ai->stepList().size() >= 1);
        QCOMPARE(f.read + f.locate + f.match, 0);                                 // never started by itself
        x.g->dismiss();
        QVERIFY(!x.g->shown());
        x.g->refresh();
        QVERIFY(!x.g->shown());                                                   // dismissed for this page and state
        resetProfiles();
    }
    void dismissedBannerReturnsWhenTheStateChanges_343() {
        auto x = open(scanPdf(), "t343f.pdf");
        x.g->refresh(); QVERIFY(x.g->shown());
        x.g->dismiss(); x.g->refresh();
        QVERIFY(!x.g->shown());
        x.p->setMode(Mode::FillSign); x.g->refresh();
        QVERIFY(!x.g->shown());                                                   // same page state: stays away
        opt::OcrResult r; r[0] = {opt::OcrWord{"Surname", QRectF(60, 60, 80, 14), 90}, opt::OcrWord{"City", QRectF(60, 120, 40, 14), 90}};
        opt::addTextLayer(*x.p->doc(), r);                                        // the text was read: another state
        x.g->refresh();
        QVERIFY(x.g->shown());
        QCOMPARE(x.g->state(), QString("scan-text"));
        // making fields on a dismissed flat page does not bring it back
        auto y = open(fillfx::flatFormPdf(), "t343h.pdf");
        y.g->refresh(); y.g->dismiss();
        fill::FieldSpec s; s.tool = fill::Tool::Text; s.name = "A"; s.page = 0; s.rect = QRectF(100, 100, 100, 20);
        fill::createFields(*y.p->doc(), {s}, "Add");
        y.g->refresh();
        QVERIFY(!y.g->shown());
    }
    void classifyingNeverBlocksOn300Pages_343() {
        auto x = open(testpdf::simple(300, 3), "t343g.pdf");
        QVector<double> ts;
        for (int i = 0; i < 5; ++i) { QElapsedTimer t; t.start(); x.g->refresh(); ts << t.nsecsElapsed() / 1e6; }
        std::sort(ts.begin(), ts.end());
        QVERIFY2(ts.last() < 250, qPrintable(QString::number(ts.last())));
    }

    // Visual checks (FOLIO_SHOTS_DIR=/tmp/x build/test_release038 screenshots), four sizes, light and dark.
    void screenshots() {
        if (uishots::shotsDir().isEmpty()) QSKIP("set FOLIO_SHOTS_DIR to write the screenshots");
        const QList<QSize> sizes = {{800, 600}, {1024, 700}, {1360, 860}, {1920, 1080}};
        resetProfiles(); makeProfile(); configureAi();
        for (bool dark : {false, true}) {
            ThemeState::instance().setDark(dark);
            const QString th = dark ? "dark" : "light";
            for (QSize sz : sizes) {
                const QString tag = QString("%1x%2-%3").arg(sz.width()).arg(sz.height()).arg(th);
                { auto x = open(namedForm({"Name", "City"}), "s038a.pdf"); w->resize(sz.width(), sz.height()); x.g->refresh();
                  uishots::save(uishots::shoot(*w, sz, 500), "banner-fillable-" + tag); }
                { auto x = open(fillfx::flatFormPdf(), "s038b.pdf"); w->resize(sz.width(), sz.height()); x.g->refresh();
                  uishots::save(uishots::shoot(*w, sz, 500), "banner-flat-" + tag);
                  w->action("fill.cover.snap")->trigger(); QTest::qWait(250);
                  const fill::Area a = leaderArea(x);
                  PageHit hh; hh.page = 0; hh.pt = a.rect.center(); x.c->author->mouseMove(*x.v, hh, nullptr);
                  uishots::save(uishots::shoot(*w, sz, 400), "cover-type-ghost-" + tag);
                  x.c->author->snapClick(0, a.rect.center(), false);
                  QTest::qWait(150);
                  uishots::save(uishots::shoot(*w, sz, 400), "cover-type-typing-" + tag); }
                { auto x = open(scanPdf(), "s038c.pdf"); w->resize(sz.width(), sz.height()); x.g->refresh();
                  uishots::save(uishots::shoot(*w, sz, 500), "banner-scan-" + tag);
                  x.g->run(); x.g->refresh();
                  uishots::save(uishots::shoot(*w, sz, 500), "banner-ai-offer-" + tag); }
                { auto x = open(scanPdf(), "s038d.pdf", Mode::View); w->resize(sz.width(), sz.height()); x.g->refresh();
                  uishots::save(uishots::shoot(*w, sz, 500), "banner-scan-view-" + tag); }
            }
        }
        ThemeState::instance().setDark(false);
        w->resize(1300, 900);
        resetProfiles();
    }
};
QTEST_MAIN(TestRelease038)
#include "test_release038.moc"

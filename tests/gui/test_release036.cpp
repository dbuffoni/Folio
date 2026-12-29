// Release 0.3.6: Delete only in the panel (335), Field size preview (334), one Detect fields button with AI only on permission (333),
// Auto-fill panel with local auto-run and AI offered on demand (336). No network: the AI is a fake override.
#include "core/edit_content.h"
#include "core/edit_text.h"
#include "core/opt_ocr.h"
#include <QPainter>
#include "core/netfetch.h"
#include "core/secrets.h"
#include "core/smartfill.h"
#include "features/fill_ctl.h"
#include "features/smart_ai.h"
#include "fill_fixtures.h"
#include "fillsign_ui.h"
#include "testpdf.h"
#include "ui/qmlregister.h"
#include "ui/settings.h"
#include "ui/themestate.h"
#include <QBuffer>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QtTest>
using namespace folio;
using namespace folio::fillsign;

class TestRelease036 : public QObject {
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
    static void noAi() { smartfill::saveConfig(smartfill::AiConfig{}); settings::store().remove("ai/preflightOk"); }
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
    static void fakeAiFields(int* calls) {
        net::setOverride([calls](const net::Request&) {
            ++*calls;
            QJsonArray fields{QJsonObject{{"label", "Surname"}, {"kind", "line"}, {"box", QJsonArray{300, 200, 900, 208}}}};
            net::Response a; a.status = 200; a.body = envelope(QJsonObject{{"fields", fields}});
            return a;
        });
    }
private slots:
    void initTestCase() { registerQmlTypes(); w = new MainWindow(); w->resize(1300, 900); w->show(); }
    void cleanup() { MainWindow::setDialogHook(nullptr); net::setOverride({}); }
    void cleanupTestCase() { MainWindow::setDialogHook(nullptr); delete w; }

    // ---- 335 ----
    void editFormToolbarHasNoDelete_335() {
        open(fillfx::flatFormPdf(), "t335a.pdf");
        ActionList* tb = w->toolbar(Mode::EditForm);
        QStringList ids;
        for (int i = 0; i < tb->rowCount(); ++i) {
            const QModelIndex ix = tb->index(i, 0);
            if (tb->data(ix, ActionList::KindRole).toString() == "action") ids << tb->data(ix, ActionList::TextRole).toString();
        }
        QVERIFY2(!ids.contains("Delete"), qPrintable(ids.join("|")));
        QCOMPARE(ids.first(), QString("Select field"));                       // Detect fields left the toolbar in 0.3.7 (338)
        QCOMPARE(ids.last(), QString("Flatten form"));
        QCOMPARE(ids[ids.size() - 2], QString("Cover and type"));                       // the field tools run straight into Cover and type, then Flatten form
        QVERIFY(w->action("author.delete"));                                 // still a command, so the palette finds it
    }
    void keyAndPanelButtonDeleteOneField_335() {
        auto x = open(fillfx::formPdf(), "t335b.pdf");
        const int before = x.c->form->allFields().size();
        // panel button
        x.c->author->createAt(0, QRectF(60, 500, 100, 20), fill::Tool::Text);
        x.c->form->refreshNow();
        QCOMPARE(x.c->form->allFields().size(), before + 1);
        QTRY_VERIFY(fstest::vis(*w, "fill-prop-delete"));
        QVERIFY(fstest::click(*w, "fill-prop-delete"));
        x.c->form->refreshNow();
        QCOMPARE(x.c->form->allFields().size(), before);
        w->action("edit.undo")->trigger(); x.c->form->refreshNow();
        QCOMPARE(x.c->form->allFields().size(), before + 1);
        // key: the new field is selected again by the undo? select it explicitly, then Delete / Backspace
        qint64 id = 0; for (auto& f : x.c->form->allFields()) if (f.rect.top() > 480 && f.rect.top() < 520) id = f.id;
        QVERIFY(id);
        x.c->author->select(id);
        QKeyEvent ev(QEvent::KeyPress, Qt::Key_Delete, Qt::NoModifier);
        x.c->author->keyPress(*x.v, &ev);
        x.c->form->refreshNow();
        QCOMPARE(x.c->form->allFields().size(), before);
        w->action("edit.undo")->trigger(); x.c->form->refreshNow();
        QCOMPARE(x.c->form->allFields().size(), before + 1);
        // nothing selected: no Delete button, the key does nothing
        x.c->author->select(0);
        QTRY_VERIFY(!fstest::vis(*w, "fill-prop-delete"));
        QKeyEvent ev2(QEvent::KeyPress, Qt::Key_Delete, Qt::NoModifier);
        QVERIFY(!x.c->author->keyPress(*x.v, &ev2));
        QCOMPARE(x.c->form->allFields().size(), before + 1);
    }

    // ---- 334 ----
    void fieldSizeRedrawsAndMatchesCreatedFields_334() {
        auto x = open(fillfx::flatFormPdf(), "t334.pdf");
        x.c->author->setFieldSize(0);
        x.c->author->detect();
        QVERIFY(x.c->author->detected());
        const int n = x.c->author->proposals().size();
        QVERIFY(n >= 3);
        int changed = 0;
        QSignalSpy spy(x.c->author, &AuthorTool::proposalsChanged);
        QElapsedTimer t; t.start();
        x.c->author->setFieldSize(2);
        QVERIFY2(t.elapsed() < 100, "size change must not stall the GUI");
        QVERIFY(spy.count() >= 1);                                           // the page and the list are told at once
        QVector<QRectF> compact, large;
        x.c->author->setFieldSize(0); for (int i = 0; i < n; ++i) compact << x.c->author->sizedProposal(i).rect;
        x.c->author->setFieldSize(2); for (int i = 0; i < n; ++i) large << x.c->author->sizedProposal(i).rect;
        for (int i = 0; i < n; ++i) if (compact[i] != large[i]) ++changed;
        QVERIFY2(changed >= 1, "Large must change at least one proposal");
        QVERIFY(!x.c->author->sizeDescription().isEmpty());
        // preview == created field
        QVector<QRectF> shown; for (int i = 0; i < n; ++i) shown << x.c->author->sizedProposal(i).rect;
        x.c->author->createChecked();
        x.c->form->refreshNow();
        int matched = 0;
        for (const auto& r : shown) for (auto& f : x.c->form->allFields()) if (qAbs(f.rect.left() - r.left()) < 0.6 && qAbs(f.rect.top() - r.top()) < 0.6 && qAbs(f.rect.height() - r.height()) < 0.6) { ++matched; break; }
        QVERIFY2(matched >= n - 1, qPrintable(QString("%1 of %2 created fields match the preview").arg(matched).arg(n)));
        x.c->author->setFieldSize(1);
    }
    void fieldSizeKeepsLabelEdits_334() {
        auto x = open(fillfx::flatFormPdf(), "t334b.pdf");
        x.c->author->detect();
        x.c->author->setProposalLabel(0, "Edited");
        x.c->author->setProposalChecked(1, false);
        x.c->author->setFieldSize(2);
        x.c->author->setFieldSize(0);
        QCOMPARE(x.c->author->proposals()[0].label, QString("Edited"));
        QVERIFY(!x.c->author->proposalList()[1].toMap().value("checked").toBool());
        x.c->author->setFieldSize(1);
    }

    // ---- 333 ----
    void goodResultNeverAsksForAi_333() {
        configureAi();
        auto x = open(fillfx::flatFormPdf(), "t333a.pdf");
        int prompts = 0, calls = 0;
        fakeAiFields(&calls);
        MainWindow::setDialogHook([&](const QString& n, const QVariantMap&, QVariantMap& res) { if (n == "fillsign/FillSmartPreflight") { ++prompts; res["accepted"] = true; return true; } return false; });
        x.c->author->detect();
        QTest::qWait(150);
        QVERIFY(!x.c->author->suggestAi());
        QCOMPARE(prompts, 0); QCOMPARE(calls, 0);
        QVERIFY(!fstest::vis(*w, "fill-find-ai"));                              // one button only
        QVERIFY(fstest::vis(*w, "fill-detect"));
    }
    void scanShowsLocalFirstThenAsksWithReason_333() {
        configureAi();
        auto x = open(scanPdf(), "t333b.pdf");
        int calls = 0; fakeAiFields(&calls);
        QVariantMap seen; int prompts = 0; bool localFirst = false;
        MainWindow::setDialogHook([&](const QString& n, const QVariantMap& props, QVariantMap& res) {
            if (n != "fillsign/FillSmartPreflight") return false;
            ++prompts; seen = props; localFirst = x.c->author->detected();    // the local result is already there when the question comes
            res["accepted"] = true; res["remember"] = false; return true;
        });
        QElapsedTimer t; t.start();
        x.c->author->detect();
        QVERIFY2(t.elapsed() < 2000, "the local step returns before the prompt");
        QTest::qWait(100);
        QCOMPARE(prompts, 0);                                                 // the AI is only OFFERED after a poor Detect, never opened by itself (card 342)
        QCOMPARE(calls, 0);
        x.c->author->findWithAi();                                            // the person presses "Detect fields with AI"
        QCOMPARE(prompts, 1);
        QVERIFY(localFirst);
        QVERIFY2(seen.value("reason").toString().contains("scan", Qt::CaseInsensitive), qPrintable(seen.value("reason").toString()));
        QVERIFY(!seen.value("host").toString().isEmpty());
        QVERIFY(!seen.value("estimate").toString().isEmpty());
        QCOMPARE(calls, 1);
        QVERIFY(x.c->author->proposalList().size() >= 1);
    }
    void declineKeepsLocalAndSendsNothing_333() {
        configureAi();
        auto x = open(scanPdf(), "t333c.pdf");
        int calls = 0; fakeAiFields(&calls); int prompts = 0;
        MainWindow::setDialogHook([&](const QString& n, const QVariantMap&, QVariantMap& res) { if (n == "fillsign/FillSmartPreflight") { ++prompts; res["accepted"] = false; return true; } return false; });
        x.c->author->detect();
        QTest::qWait(100);
        QCOMPARE(prompts, 0);
        x.c->author->findWithAi();
        QCOMPARE(prompts, 1);
        QCOMPARE(calls, 0);                                                   // declined: nothing sent
        QVERIFY(x.c->author->detected());
    }
    void noAiConfiguredOffersSettings_333() {
        noAi();
        auto x = open(scanPdf(), "t333d.pdf");
        QString text; int opened = 0;
        MainWindow::setDialogHook([&](const QString& n, const QVariantMap& props, QVariantMap& res) {
            if (n == "MessageDialog") { text = props.value("text").toString(); res["button"] = int(QMessageBox::Cancel); return true; }
            if (n.contains("AiDialog")) { ++opened; return false; }
            return false;
        });
        x.c->author->detect();
        QTest::qWait(100);
        QVERIFY(text.isEmpty());                                              // offered, not opened by itself
        x.c->author->findWithAi();
        QVERIFY(!text.isEmpty());
        QVERIFY2(text.contains("scan", Qt::CaseInsensitive) && text.contains("AI"), qPrintable(text));
        QCOMPARE(opened, 0);                                                  // declined: no settings, nothing sent
        QVERIFY(x.c->author->detected());
    }
    void aiErrorKeepsLocalProposals_333() {
        configureAi();
        auto x = open(scanPdf(), "t333e.pdf");
        net::setOverride([](const net::Request&) { net::Response a; a.status = 500; a.body = "boom"; return a; });
        MainWindow::setDialogHook([&](const QString& n, const QVariantMap&, QVariantMap& res) {
            if (n == "fillsign/FillSmartPreflight") { res["accepted"] = true; return true; }
            if (n == "MessageDialog") { res["button"] = int(QMessageBox::Ok); return true; }
            return false;
        });
        x.c->author->detect();
        QTRY_VERIFY(!x.c->author->busy() && x.c->author->detected());
        QTest::qWait(200);
        QVERIFY(x.c->author->detected());
        QVERIFY(!x.c->author->busy());
    }

    // ---- 323: Edit text must not leave black areas (page view, thumbnail, saved file) ----
    static QByteArray rawPdf(const QByteArray& content, const QByteArray& extraResources, const QList<QByteArray>& extraObjs) {
        QList<QByteArray> o;
        o << "<< /Type /Catalog /Pages 2 0 R >>" << "<< /Type /Pages /Kids [3 0 R] /Count 1 >>"
          << "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 595 842] /Resources << /Font << /F1 5 0 R >> " + extraResources + " >> /Contents 4 0 R >>"
          << "<< /Length " + QByteArray::number(content.size()) + " >>\nstream\n" + content + "\nendstream"
          << "<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>";
        o += extraObjs;
        QByteArray out = "%PDF-1.7\n";
        for (int i = 0; i < o.size(); ++i) out += QByteArray::number(i + 1) + " 0 obj\n" + o[i] + "\nendobj\n";
        out += "trailer\n<< /Size " + QByteArray::number(o.size() + 1) + " /Root 1 0 R >>\n%%EOF\n";
        return out;
    }
    static double darkShare(PdfDoc& d, int page) {
        RenderOptions ro; ro.scale = 0.5;
        const QImage im = d.render(page, ro).convertToFormat(QImage::Format_Grayscale8);
        qint64 dark = 0; for (int y = 0; y < im.height(); ++y) for (int x = 0; x < im.width(); ++x) dark += im.pixelColor(x, y).value() < 60;
        return double(dark) / (im.width() * im.height());
    }
    void checkEditText(const QByteArray& pdf, const QString& which, const QString& expectRun) {
        std::unique_ptr<PdfDoc> d(testpdf::open(pdf));
        const double before = darkShare(*d, 0), thumbBefore = [&] { const QImage t = d->thumbnail(0, 120).convertToFormat(QImage::Format_Grayscale8); qint64 k = 0; for (int y = 0; y < t.height(); ++y) for (int x = 0; x < t.width(); ++x) k += t.pixelColor(x, y).value() < 60; return double(k) / (t.width() * t.height()); }();
        const auto runs = edit::textRuns(*d, 0);
        edit::TextRun run; for (const auto& r : runs) if (r.text.contains(expectRun)) run = r;
        QVERIFY2(run.valid(), qPrintable(which + ": run not found"));
        QElapsedTimer t; t.start();
        edit::commitRun(*d, run, run.text + " x", edit::RunStyle{});
        QVERIFY2(t.elapsed() < 500, "the edit is quick");
        const double after = darkShare(*d, 0);
        const QImage th = d->thumbnail(0, 120).convertToFormat(QImage::Format_Grayscale8); qint64 k = 0; for (int y = 0; y < th.height(); ++y) for (int x = 0; x < th.width(); ++x) k += th.pixelColor(x, y).value() < 60;
        const double thumbAfter = double(k) / (th.width() * th.height());
        QVERIFY2(after < before + 0.01, qPrintable(which + ": black area appeared in the page"));
        QVERIFY2(thumbAfter < thumbBefore + 0.02, qPrintable(which + ": black area appeared in the thumbnail"));
    }
    void editTextLeavesNoBlackAreas_323() {
        // an image mask (1-bit scan) painted with the fill colour, over a coloured background, with an OCR text layer (invisible text)
        const QByteArray img = QByteArray("\xff\x00\xff\x00\xff\x00\xff\x00", 8);
        QList<QByteArray> objs;
        objs << "<< /Type /XObject /Subtype /Image /Width 8 /Height 8 /ImageMask true /BitsPerComponent 1 /Length 8 >>\nstream\n" + img + "\nendstream";
        checkEditText(rawPdf("0.9 g 0 0 595 842 re f 0 g q 595 0 0 842 0 0 cm /Im1 Do Q BT 3 Tr /F1 12 Tf 72 700 Td (Surname) Tj ET", "/XObject << /Im1 6 0 R >>", objs), "mask scan + OCR", "Surname");
        // vector page: coloured panel behind the text, text in a form XObject
        QList<QByteArray> forms;
        forms << "<< /Type /XObject /Subtype /Form /BBox [0 0 595 842] /Resources << /Font << /F1 5 0 R >> >> /Length 54 >>\nstream\nBT /F1 12 Tf 72 700 Td (Surname: Rossi) Tj ET\nendstream";
        checkEditText(rawPdf("0.8 0.9 1 rg 50 600 400 200 re f 0 g /Fm1 Do", "/XObject << /Fm1 6 0 R >>", forms), "form xobject", "Surname");
        checkEditText(rawPdf("0.8 0.9 1 rg 50 600 400 200 re f 0 g BT /F1 12 Tf 72 700 Td (Surname: Rossi) Tj ET", "", {}), "plain on panel", "Surname");
        checkEditText(fillfx::formPdf(), "acroform", "Name");
        checkEditText(fillfx::flatFormPdf(), "flat form", "Surname");
    }

    // a real scan: text drawn into a picture, recognised by the local OCR, edited run after run
    void editTextOnOcrScan_323() {
        if (!opt::ocrAvailable()) QSKIP("no OCR engine here");
        QImage im(1650, 1000, QImage::Format_RGB32); im.fill(Qt::white);
        { QPainter p(&im); p.setPen(Qt::black); QFont f("DejaVu Sans", 26); p.setFont(f);
          p.fillRect(100, 60, 1450, 70, QColor(40, 40, 40)); p.setPen(Qt::white); p.drawText(120, 110, "REGISTRATION FORM");
          p.setPen(Qt::black);
          const QStringList l = {"Surname: ______________________", "First name: ______________________", "Date of birth: ____ / ____ / ________", "Address: ____________________________"};
          int y = 260; for (const QString& t : l) { p.drawText(120, y, t); y += 130; } }
        QByteArray png; { QBuffer b(&png); b.open(QIODevice::WriteOnly); im.save(&b, "PNG"); }
        std::unique_ptr<PdfDoc> d0(testpdf::open(testpdf::build({testpdf::PageSpec{}})));
        d0->edit("scan", [&] { edit::placeImage(*d0, 0, png, QRectF(0, 0, 595, 360)); });
        std::unique_ptr<PdfDoc> d(testpdf::open(d0->toBytes()));
        QString err;
        const auto res = opt::recognizePages(*d, {0}, {"eng"}, 200, {}, nullptr, &err);
        QVERIFY2(!res.isEmpty(), qPrintable(err));
        opt::addTextLayer(*d, res);
        const auto runs = edit::textRuns(*d, 0);
        QVERIFY(runs.size() >= 3);
        auto share = [&] { RenderOptions ro; ro.scale = 0.5; QImage r = d->render(0, ro).convertToFormat(QImage::Format_Grayscale8); qint64 k = 0; for (int y = 0; y < r.height(); ++y) for (int x = 0; x < r.width(); ++x) k += r.pixelColor(x, y).value() < 60; return double(k) / (r.width() * r.height()); };
        const double before = share();
        for (int i = 0; i < 3; ++i) {
            const auto cur = edit::textRuns(*d, 0);
            QVERIFY(i < cur.size());
            edit::commitRun(*d, cur[i], cur[i].text + " edited", edit::RunStyle{});
        }
        QVERIFY2(share() < before + 0.01, "black areas appeared after Edit text on an OCR scan");
    }

    // ---- 321: the connection test never crashes and says what went wrong ----
    void connectionTestNeverCrashes_321() {
        secrets::setMemoryOnly(true);
        struct Case { QString name; int status; QByteArray body; QString error; bool ok; };
        const QByteArray good = envelope(QJsonObject{{"ok", true}});
        const QList<Case> cases = {
            {"valid", 200, good, {}, true},
            {"invalid token", 401, R"({"error":{"message":"Invalid API key"}})", {}, false},
            {"unreachable", 0, {}, "Connection refused", false},
            {"timeout", 0, {}, "Operation timed out", false},
            {"wrong url, html 404", 404, "<html><body>Not found</body></html>", {}, false},
            {"wrong url, html 200", 200, "<html><body>Welcome</body></html>", {}, false},
            {"no choices", 200, R"({"choices":[]})", {}, false},
            {"empty object", 200, "{}", {}, false},
            {"empty body 200", 200, {}, {}, false},
            {"empty body 502", 502, {}, {}, false},
            {"not json content", 200, envelope(QJsonObject{}).replace("{}", "x"), {}, false},
            {"null choices", 200, R"({"choices":null})", {}, false},
            {"error as string", 200, R"({"error":"quota"})", {}, false},
            {"error without text", 200, R"({"error":{}})", {}, false},
        };
        QStringList failures;
        for (const Case& cs : cases) {
            net::setOverride([cs](const net::Request&) { net::Response a; a.status = cs.status; a.body = cs.body; a.error = cs.error; return a; });
            AiSettingsController c(w);
            c.test("https://ai.example.test/v1", "m", "sk-test");
            QTRY_VERIFY2(!c.testing(), qPrintable(cs.name));
            QVERIFY2(!c.testResult().isEmpty(), qPrintable(cs.name));
            QVERIFY2(c.testOk() == cs.ok, qPrintable(cs.name + ": " + c.testResult()));
            QVERIFY2(!c.testResult().contains("sk-test"), "the token is never shown or logged");
            if (!cs.ok) failures << c.testResult();
        }
        QVERIFY2(QSet<QString>(failures.begin(), failures.end()).size() >= 8, qPrintable(failures.join(" | ")));   // distinct messages for distinct failures
        // empty key on a remote server and missing fields: a message, no request
        int calls = 0;
        net::setOverride([&](const net::Request&) { ++calls; return net::Response{}; });
        { AiSettingsController c(w); smartfill::AiConfig e; smartfill::saveConfig(e);
          c.test("https://ai.example.test/v1", "m", ""); QVERIFY(!c.testResult().isEmpty()); QVERIFY(!c.testOk());
          c.test("", "", "k"); QVERIFY(!c.testResult().isEmpty()); }
        QCOMPARE(calls, 0);
        // the controller goes away while the request is running (dialog closed): no crash
        net::setOverride([](const net::Request&) { QThread::msleep(150); net::Response a; a.status = 200; a.body = envelope(QJsonObject{{"ok", true}}); return a; });
        { auto* c = new AiSettingsController(w); c->test("https://ai.example.test/v1", "m", "sk-test"); QVERIFY(c->testing()); delete c; }
        QTest::qWait(400);
    }

    // ---- 336 ----
    void autofillRunsByItselfAndGoodResultHasNoNotice_336() {
        resetProfiles(); makeProfile(); configureAi();
        auto x = open(namedForm({"Full name", "Email", "City", "Surname"}), "t336a.pdf", Mode::FillSign);
        int prompts = 0;
        MainWindow::setDialogHook([&](const QString& n, const QVariantMap&, QVariantMap& res) { if (n == "fillsign/FillSmartPreflight") { ++prompts; res["accepted"] = true; return true; } return false; });
        w->action("profile.autofill")->trigger();
        QTRY_VERIFY(fstest::vis(*w, "autofill-table"));
        QTRY_VERIFY(x.c->autofill->rowCount() >= 3);                           // matched without a click on any Scan button
        QVERIFY(!fstest::find(*w, "autofill-scan"));
        QVERIFY(x.c->autofill->aiNotice().isEmpty());
        QVERIFY(!fstest::vis(*w, "autofill-ai-notice"));
        QCOMPARE(prompts, 0);
        QVERIFY(fstest::vis(*w, "autofill-profile-select"));
    }
    void poorResultOffersAiAndDeclineKeepsRows_336() {
        resetProfiles(); makeProfile(); configureAi();
        auto x = open(namedForm({"Full name", "Moniker"}), "t336b.pdf", Mode::FillSign);
        int calls = 0, prompts = 0; QString reason;
        net::setOverride([&](const net::Request&) {
            ++calls;
            QJsonArray maps{QJsonObject{{"ref", "1"}, {"key", "city"}, {"transform", "none"}, {"confidence", 0.9}}};
            net::Response a; a.status = 200; a.body = envelope(QJsonObject{{"mappings", maps}});
            return a;
        });
        bool accept = false;
        MainWindow::setDialogHook([&](const QString& n, const QVariantMap& props, QVariantMap& res) {
            if (n != "fillsign/FillSmartPreflight") return false;
            ++prompts; reason = props.value("reason").toString(); res["accepted"] = accept; res["remember"] = false; return true;
        });
        w->action("profile.autofill")->trigger();
        QTRY_VERIFY(!x.c->autofill->aiNotice().isEmpty());                      // fewer than 3 values: the notice, not a dialog
        QCOMPARE(prompts, 0);
        QTRY_VERIFY(fstest::vis(*w, "autofill-ai-notice"));
        const int rows = x.c->autofill->rowCount();
        QVERIFY(rows >= 1);
        auto* btn = fstest::vis(*w, "autofill-smart");
        QVERIFY(btn);
        QTest::qWait(500);                                                       // the panel slides in: wait for its final place
        QVERIFY(fstest::click(*w, "autofill-smart"));                           // the dialog opens only on the click
        QTest::qWait(50);
        QCOMPARE(prompts, 1);
        QVERIFY(!reason.isEmpty());
        QCOMPARE(calls, 0);                                                     // declined: nothing sent
        QCOMPARE(x.c->autofill->rowCount(), rows);                              // local rows stay
        accept = true;
        QVERIFY(fstest::click(*w, "autofill-smart"));
        QCOMPARE(prompts, 2);
        QCOMPARE(calls, 1);
        QCOMPARE(x.c->autofill->source(), QString("ai"));
        QVERIFY(x.c->autofill->aiNotice().isEmpty());
    }
    void scanOffersAiNotice_336() {
        resetProfiles(); makeProfile(); configureAi();
        auto x = open(scanPdf(), "t336c.pdf", Mode::FillSign);
        x.c->autofill->scan();
        QVERIFY2(x.c->autofill->aiNotice().contains("scan", Qt::CaseInsensitive), qPrintable(x.c->autofill->aiNotice()));
    }
    void noAiOffersSettingsLink_336() {
        resetProfiles(); makeProfile(); noAi();
        auto x = open(namedForm({"Full name"}), "t336d.pdf", Mode::FillSign);
        w->action("profile.autofill")->trigger();
        QTRY_VERIFY(fstest::vis(*w, "autofill-ai-notice"));
        QVERIFY(fstest::vis(*w, "autofill-ai"));                                // "AI settings…" inside the notice
        QVERIFY(!x.c->autofill->aiReady());
    }
    void noProfileOnlyOffersCreate_336() {
        resetProfiles();
        auto x = open(namedForm({"Full name"}), "t336e.pdf", Mode::FillSign);
        w->action("profile.autofill")->trigger();
        QTRY_VERIFY(fstest::vis(*w, "autofill-profile"));
        QVERIFY(!fstest::vis(*w, "autofill-apply"));
        QVERIFY(!fstest::vis(*w, "autofill-smart"));
    }
    void rememberedMappingIsNotQuestioned_336() {
        resetProfiles(); makeProfile(); configureAi();
        auto x = open(namedForm({"Full name"}), "t336f.pdf", Mode::FillSign);
        x.c->autofill->scan();
        QVERIFY(!x.c->autofill->aiNotice().isEmpty());                          // one value: poor
        x.c->autofill->apply();                                                 // remembers the mapping for this form
        x.c->autofill->scan();
        QCOMPARE(x.c->autofill->source(), QString("remembered"));
        QVERIFY(x.c->autofill->aiNotice().isEmpty());
    }
    void localAutofillIsQuick_336() {
        resetProfiles(); makeProfile();
        auto x = open(namedForm({"Full name", "Email", "City"}), "t336g.pdf", Mode::FillSign);
        QVector<double> ts;
        for (int i = 0; i < 5; ++i) { QElapsedTimer t; t.start(); x.c->autofill->scan(); ts << t.nsecsElapsed() / 1e6; }
        std::sort(ts.begin(), ts.end());
        QVERIFY2(ts.last() < 400, qPrintable(QString::number(ts.last())));
    }

    // Visual checks (FOLIO_SHOTS_DIR=/tmp/x build/test_release036 screenshots): Edit form with proposals and a selected field, and the
    // Auto-fill panel with the AI notice, at the four usual sizes, light and dark.
    void screenshots() {
        if (uishots::shotsDir().isEmpty()) QSKIP("set FOLIO_SHOTS_DIR to write the screenshots");
        const QList<QSize> sizes = {{800, 600}, {1024, 700}, {1360, 860}, {1920, 1080}};
        resetProfiles(); makeProfile(); configureAi();
        for (bool dark : {false, true}) {
            ThemeState::instance().setDark(dark);
            const QString th = dark ? "dark" : "light";
            for (QSize sz : sizes) {
                const QString tag = QString("%1x%2-%3").arg(sz.width()).arg(sz.height()).arg(th);
                auto x = open(fillfx::flatFormPdf(), "shots036-flat.pdf", Mode::EditForm);
                w->resize(sz.width(), sz.height());
                x.c->author->setFieldSize(2);
                x.c->author->detect();
                QTest::qWait(300);
                uishots::save(uishots::shoot(*w, sz, 500), QString("editform-detect-large-%1").arg(tag));
                x.c->author->setFieldSize(0);
                uishots::save(uishots::shoot(*w, sz, 300), QString("editform-detect-compact-%1").arg(tag));
                x.c->author->setFieldSize(1);
                x.c->author->createChecked();
                x.c->author->select(x.c->form->allFields().first().id);
                uishots::save(uishots::shoot(*w, sz, 400), QString("editform-selected-%1").arg(tag));
                auto y = open(namedForm({"Full name", "Moniker"}), "shots036-auto.pdf", Mode::FillSign);
                w->resize(sz.width(), sz.height());
                w->action("profile.autofill")->trigger();
                QTest::qWait(600);
                uishots::save(uishots::shoot(*w, sz, 500), QString("autofill-notice-%1").arg(tag));
                auto z = open(namedForm({"Full name", "Email", "City"}), "shots036-good.pdf", Mode::FillSign);
                w->resize(sz.width(), sz.height());
                w->action("profile.autofill")->trigger();
                QTest::qWait(600);
                uishots::save(uishots::shoot(*w, sz, 500), QString("autofill-good-%1").arg(tag));
            }
        }
        ThemeState::instance().setDark(false);
        w->resize(1300, 900);
    }
};
QTEST_MAIN(TestRelease036)
#include "test_release036.moc"

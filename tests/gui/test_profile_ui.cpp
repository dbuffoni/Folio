// Profiles editor and local Auto-fill panel through the real Qt Quick MainWindow (offscreen).
#include "core/edit_content.h"
#include "core/netfetch.h"
#include "core/opt_ocr.h"
#include "core/secrets.h"
#include "core/smartfill.h"
#include "features/fill_ctl.h"
#include "features/fill_guide.h"
#include "ui/settings.h"
#include "fill_fixtures.h"
#include "fillsign_ui.h"
#include "testpdf.h"
#include "ui/qmlregister.h"
#include <QBuffer>
#include <QJsonArray>
#include <QPainter>
#include <QJsonDocument>
#include <QProcess>
#include <QtTest>
using namespace folio;
using namespace folio::fillsign;

class TestProfileUi : public QObject {
    Q_OBJECT
    struct Ctx { MainWindow* w; DocumentPage* p; FillController* c; DocView* v; };
    std::unique_ptr<MainWindow> m_win;
    Ctx open(const QByteArray& pdf, const QString& name) {
        Ctx x; x.w = m_win.get();
        for (auto* pg : x.w->pages()) x.w->closeDocument(pg, false);
        x.w->resize(1500, 1300);
        x.p = x.w->openFile(testpdf::writeTemp(pdf, name));
        x.c = controller(x.p); x.v = x.p->view();
        x.w->setMode(Mode::FillSign);
        x.v->setFitMode(DocView::FitMode::Width);
        QTest::qWait(250);
        x.c->form->refreshNow();
        return x;
    }
    static QWindow* W(Ctx& x) { return x.w->window(); }
    static QPoint vp(DocView* v, int page, const QPointF& pt) { return v->mapToScene(v->toViewport(page, pt)).toPoint(); }
    struct Dialogs {
        MainWindow& w; QString probe; std::function<void()> fn; QTimer t; bool active = false; int count = 0;
        Dialogs(MainWindow& win, const QString& p, std::function<void()> f) : w(win), probe(p), fn(std::move(f)) {
            QObject::connect(&t, &QTimer::timeout, [this] {
                bool v = fstest::vis(w, probe) != nullptr;
                if (v && !active) { active = true; ++count; QTimer::singleShot(30, [this] { fn(); }); }
                else if (!v) active = false;
            });
            t.start(15);
        }
    };
    static void setText(MainWindow& w, const char* name, const QString& text, const char* sig = "textEdited") {
        auto* it = fstest::vis(w, name); QVERIFY2(it, name);
        it->forceActiveFocus();
        it->setProperty("text", text);
        QMetaObject::invokeMethod(it, sig);
    }
    static void resetProfiles() { for (auto& p : profiles().profiles()) profiles().remove(p.id); invalidateProfile(); }
    static QString makeProfile() {
        QString id = profiles().create("Me", {"identity", "address", "contacts"});
        profiles().setValue(id, "full_name", "Ada Lovelace");
        profiles().setValue(id, "first_name", "Ada");
        profiles().setValue(id, "last_name", "Lovelace");
        profiles().setValue(id, "email", "ada@example.org");
        profiles().setValue(id, "city", "London");
        invalidateProfile();
        return id;
    }
    static double p95(QVector<double> v) { std::sort(v.begin(), v.end()); return v.isEmpty() ? 0 : v[int(v.size() * 0.95)]; }
private slots:
    void initTestCase() { registerQmlTypes(); m_win = std::make_unique<MainWindow>(); m_win->resize(1500, 1300); m_win->show(); }
    void cleanupTestCase() { MainWindow::setDialogHook(nullptr); m_win.reset(); }
    void cleanup() { MainWindow::setDialogHook(nullptr); }

    void profileEditorCreatesEditsValidates_FR_FRM_20() {
        resetProfiles();
        auto x = open(testpdf::simple(1, 3), "prof1.pdf");
        QVERIFY(x.w->action("profile.edit"));
        int stage = 0;
        // "Add field" asks for a label with the shared InputDialog: answer through the hook
        MainWindow::setDialogHook([&](const QString& n, const QVariantMap&, QVariantMap& res) {
            if (n != "InputDialog") return false;
            res["accepted"] = true; res["text"] = "Pet name"; return true;
        });
        Dialogs d(*x.w, "profile-new", [&] {
            stage = 1;
            QVERIFY(fstest::vis(*x.w, "profile-list")->property("count").toInt() == 0);
            // the new-profile dialog opens on top
            Dialogs nd(*x.w, "profile-new-name", [&] {
                setText(*x.w, "profile-new-name", "Home");
                fstest::click(*x.w, "dialog-accept");
            });
            fstest::click(*x.w, "profile-new");
            QTRY_VERIFY(profiles().profiles().size() == 1);
            auto* list = fstest::vis(*x.w, "profile-list");
            QTRY_COMPARE(list->property("count").toInt(), 1);
            auto* fields = fstest::vis(*x.w, "profile-fields");
            QVERIFY(fields);
            QTRY_VERIFY(fields->property("count").toInt() >= 10);        // identity + address + contacts presets
            auto prof = profiles().profiles()[0];
            QVERIFY(prof.isDefault);                                      // first profile becomes the default
            // invalid email is rejected with a message; a valid one is stored
            int emailRow = -1; auto pf = profiles().get(prof.id);
            for (int r = 0; r < pf->fields.size(); ++r) if (pf->fields[r].label == "Email") emailRow = r;
            QVERIFY(emailRow >= 0);
            QMetaObject::invokeMethod(fields, "positionViewAtIndex", Q_ARG(int, emailRow), Q_ARG(int, 0));
            QTRY_VERIFY(fstest::vis(*x.w, QByteArray("profile-value-" + QByteArray::number(emailRow)).constData()));
            setText(*x.w, QByteArray("profile-value-" + QByteArray::number(emailRow)).constData(), "not an email");
            QTRY_VERIFY(fstest::vis(*x.w, "profile-message"));
            QCOMPARE(defaultProfile()->value("email"), QString());
            setText(*x.w, QByteArray("profile-value-" + QByteArray::number(emailRow)).constData(), "me@example.org");
            QTRY_VERIFY(!fstest::vis(*x.w, "profile-message"));
            QCOMPARE(defaultProfile()->value("email"), QString("me@example.org"));
            // add and reorder a field
            int rows = fields->property("count").toInt();
            fstest::click(*x.w, "profile-add-field");
            QTRY_COMPARE(fields->property("count").toInt(), rows + 1);
            fields->setProperty("currentIndex", rows);
            fstest::click(*x.w, "profile-field-up");
            QTRY_COMPARE(fields->property("currentIndex").toInt(), rows - 1);
            auto pf2 = profiles().get(prof.id);
            QCOMPARE(pf2->fields[rows - 1].label, QString("Pet name"));
            fstest::click(*x.w, "dialog-accept");
        });
        x.w->action("profile.edit")->trigger();
        QCOMPARE(stage, 1);
        QCOMPARE(profiles().profiles().size(), 1);
        QCOMPARE(profiles().profiles()[0].name, QString("Home"));
    }
    void autofillAcroFormOneUndoStep_FR_FRM_10() {
        resetProfiles(); makeProfile();
        auto x = open(fillfx::formPdf(), "prof2.pdf");
        x.w->action("profile.autofill")->trigger();
        QTRY_VERIFY(fstest::vis(*x.w, "autofill-table"));
        QCOMPARE(x.p->activeInspector(), QString("fill-autofill"));
        auto* table = fstest::vis(*x.w, "autofill-table");
        QTRY_VERIFY2(table->property("count").toInt() >= 1, "at least the name field matches");
        auto* status = fstest::vis(*x.w, "autofill-status");
        QVERIFY(status && !status->property("text").toString().isEmpty());
        QTRY_VERIFY(fstest::vis(*x.w, "autofill-value-0"));
        QVERIFY2(fstest::vis(*x.w, "autofill-value-0")->property("text").toString().startsWith("Ada"), "proposal from the profile");
        QVERIFY(fstest::vis(*x.w, "autofill-use-0")->property("checked").toBool());
        int steps = x.p->doc()->historyPosition();
        // edit the proposed value of the first row, then Apply selected
        setText(*x.w, "autofill-value-0", "Ada L");
        QTest::qWait(400);                                                        // the panel has slid in
        QVERIFY(fstest::click(*x.w, "autofill-apply"));
        QCOMPARE(x.p->doc()->historyPosition(), steps + 1);                      // Apply selected = one undo step
        x.c->form->refreshNow();
        QString v;
        for (auto& f : x.c->form->allFields()) if (f.name == "name") v = f.value;
        QCOMPARE(v, QString("Ada L"));
        x.p->doc()->undo(); x.c->form->refreshNow();
        for (auto& f : x.c->form->allFields()) if (f.name == "name") QCOMPARE(f.value, QString());
        // unticked rows are not applied
        QVERIFY(fstest::click(*x.w, "autofill-again"));
        QTest::qWait(100);
        QVERIFY(x.c->autofill->rowCount() >= 1);
        for (int r = 0; r < x.c->autofill->rowCount(); ++r) x.c->autofill->setUse(r, false);
        steps = x.p->doc()->historyPosition();
        x.c->autofill->apply();
        QCOMPARE(x.p->doc()->historyPosition(), steps);                         // nothing ticked: no new step
    }
    void autofillFlatFormCoverTexts_FR_FRM_10_06() {
        resetProfiles(); makeProfile();
        auto x = open(fillfx::flatFormPdf(), "prof3.pdf");
        x.w->action("profile.autofill")->trigger();
        QTRY_VERIFY(fstest::vis(*x.w, "autofill-table"));
        auto* table = fstest::vis(*x.w, "autofill-table");
        QTRY_VERIFY(table->property("count").toInt() >= 2);
        QStringList vals;
        for (int r = 0; r < table->property("count").toInt(); ++r) {
            QTRY_VERIFY(fstest::find(*x.w, QString("autofill-value-%1").arg(r)));
            vals << fstest::find(*x.w, QString("autofill-value-%1").arg(r))->property("text").toString();
        }
        QVERIFY2(vals.join(";").contains("Lovelace"), qPrintable(vals.join(";")));
        int steps = x.p->doc()->historyPosition();
        QTest::qWait(400);
        QVERIFY(fstest::click(*x.w, "autofill-apply"));
        QCOMPARE(x.p->doc()->historyPosition(), steps + 1);
        int made = 0, filled = 0;                                    // flat areas become REAL fields, filled, in that one undo step (card 342)
        for (const auto& f : fill::listFields(*x.p->doc())) { ++made; filled += !f.value.isEmpty(); }
        QVERIFY2(made >= 2 && filled >= 2, qPrintable(QString("%1 fields, %2 filled").arg(made).arg(filled)));
        QVERIFY(fill::coverTexts(*x.p->doc(), 0).isEmpty());
        QString out = QDir::tempPath() + "/prof3.pdf"; QString err;
        QVERIFY(x.p->doc()->save(out, {}, &err));
        QProcess q; q.start("pdftotext", {out, "-"}); q.waitForFinished();
        QVERIFY(q.readAllStandardOutput().contains("Lovelace"));
        QProcess qq; qq.start("qpdf", {"--check", out}); qq.waitForFinished();
        QCOMPARE(qq.exitCode(), 0);
    }
    void suggestionsFromDefaultProfileDoNoDbWorkWhileTyping_FR_FRM_10_01() {
        resetProfiles(); makeProfile();
        auto x = open(fillfx::formPdf(), "prof4.pdf");
        x.w->setMode(Mode::FillSign);
        fill::FormField nf; for (auto& f : x.c->form->allFields()) if (f.name == "name") nf = f;
        QTest::mouseClick(W(x), Qt::LeftButton, {}, vp(x.v, nf.page, nf.rect.center()));
        QVERIFY(x.c->form->hasEditor());
        QTRY_VERIFY(fstest::vis(*x.w, "fill-editor"));
        QVERIFY(!x.c->form->editorSuggestion().isEmpty());                   // suggestion from the default profile
        QVector<double> t;
        for (int i = 0; i < 9; ++i) { QElapsedTimer tm; tm.start(); QTest::keyClick(W(x), char('a' + i)); QCoreApplication::processEvents(); t << tm.nsecsElapsed() / 1e6; }
        QVERIFY2(p95(t) < 16.0, qPrintable(QString::number(p95(t))));
        x.c->form->closeEditor(false);
    }
    // ---- Smart Fill (FR-AIF) and Fill & Sign guidance (card 261) ----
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
        folio::settings::store().remove("ai/preflightOk");
    }
    void smartFillMapsFieldsAndRemembers_FR_AIF_03_08() {
        resetProfiles();
        const QString pid = profiles().create("Me", {});
        profiles().addField(pid, profile::FieldDef{"first_name", "First name", "text", {}, false}, "Ada");
        profiles().addField(pid, profile::FieldDef{"birth_date", "Date of birth", "date", {}, false}, "1990-05-17");
        profiles().addField(pid, profile::FieldDef{"iban", "IBAN", "text", {}, true}, "IT60X0542811101000000123456");
        invalidateProfile();
        configureAi();
        auto x = open(namedForm({"Moniker", "Born on", "Unrelated"}), "smart1.pdf");
        int calls = 0;
        QByteArray lastBody;
        net::setOverride([&](const net::Request& r) {
            ++calls; lastBody = r.body;
            const QJsonObject req = QJsonDocument::fromJson(r.body).object();
            const QJsonObject user = QJsonDocument::fromJson(req.value("messages").toArray().at(1).toObject().value("content").toString().toUtf8()).object();
            QJsonArray maps;
            for (const auto& f : user.value("fields").toArray()) {
                const QString label = f.toObject().value("label").toString(), ref = f.toObject().value("ref").toString();
                if (label == "Moniker") maps << QJsonObject{{"ref", ref}, {"profile_key", "first_name"}, {"transform", "upper"}, {"confidence", 0.95}};
                if (label == "Born on") maps << QJsonObject{{"ref", ref}, {"profile_key", "birth_date"}, {"transform", "date_dmy"}, {"confidence", 0.9}};
            }
            net::Response a; a.status = 200; a.body = envelope(QJsonObject{{"mappings", maps}});
            return a;
        });
        QStringList seen;
        MainWindow::setDialogHook([&](const QString& n, const QVariantMap& props, QVariantMap& res) {
            seen << n;
            if (n == "fillsign/FillSmartPreflight") {
                [&] { QCOMPARE(props.value("count").toInt(), 3); QVERIFY(props.value("labels").toStringList().contains("Moniker")); QVERIFY(!props.value("image").toBool()); }();
                res["accepted"] = true; res["remember"] = false; return true;
            }
            return false;
        });
        x.c->autofill->smartScan();
        QCOMPARE(calls, 1);
        QVERIFY(seen.contains("fillsign/FillSmartPreflight"));
        const QString body = QString::fromUtf8(lastBody);
        QVERIFY(body.contains("first_name") && body.contains("Moniker"));
        QVERIFY2(!body.contains("Ada") && !body.contains("1990") && !body.contains("IT60"), "values never leave the computer");
        QCOMPARE(x.c->autofill->source(), QString("ai"));
        QCOMPARE(x.c->autofill->rowCount(), 2);
        QCOMPARE(x.c->autofill->data(x.c->autofill->index(0), AutofillCtl::ValueRole).toString(), QString("ADA"));
        QCOMPARE(x.c->autofill->data(x.c->autofill->index(1), AutofillCtl::ValueRole).toString(), QString("17/05/1990"));
        int steps = x.p->doc()->historyPosition();
        x.c->autofill->apply();
        QCOMPARE(x.p->doc()->historyPosition(), steps + 1);
        x.c->form->refreshNow();
        QMap<QString, QString> vals; for (auto& f : x.c->form->allFields()) vals[f.name] = f.value;
        QCOMPARE(vals["Moniker"], QString("ADA")); QCOMPARE(vals["Born on"], QString("17/05/1990")); QVERIFY(vals["Unrelated"].isEmpty());
        // the mapping is remembered: the next scan makes no request and offers the same values
        smartfill::MappingStore ms(db());
        QString src;
        QVERIFY(!ms.load(x.c->autofill->fingerprintOfDoc(), pid, &src).isEmpty());
        QCOMPARE(src, QString("ai"));
        x.p->doc()->undo(); x.c->form->refreshNow();
        x.c->autofill->scan();
        QCOMPARE(calls, 1);
        QCOMPARE(x.c->autofill->source(), QString("remembered"));
        QCOMPARE(x.c->autofill->rowCount(), 2);
        QCOMPARE(x.c->autofill->data(x.c->autofill->index(0), AutofillCtl::ValueRole).toString(), QString("ADA"));
        // a renamed profile key forgets what used it; Re-analyse forgets by hand
        x.c->autofill->reanalyse();
        QCOMPARE(x.c->autofill->rowCount(), 0);                      // the local matcher cannot read "Moniker"
        QVERIFY(ms.load(x.c->autofill->fingerprintOfDoc(), pid).isEmpty());
        net::setOverride({});
        MainWindow::setDialogHook(nullptr);
        resetProfiles();
    }
    void smartFillAsksBeforeSendingAndNeedsSetup_FR_AIF_02_04() {
        resetProfiles(); makeProfile();
        secrets::setMemoryOnly(true);
        smartfill::saveConfig(smartfill::AiConfig{});               // nothing configured
        auto x = open(namedForm({"Moniker"}), "smart2.pdf");
        QVERIFY(!x.c->autofill->aiReady());
        int calls = 0;
        net::setOverride([&](const net::Request&) { ++calls; return net::Response{}; });
        QStringList seen;
        MainWindow::setDialogHook([&](const QString& n, const QVariantMap&, QVariantMap& res) { seen << n; res["accepted"] = false; return true; });
        x.c->autofill->smartScan();                                  // not configured: the AI settings open, the user cancels
        QVERIFY(seen.contains("app/AppAiDialog"));
        QCOMPARE(calls, 0);
        // configured, but the user declines the pre-flight: nothing is sent
        configureAi(); seen.clear();
        x.c->autofill->smartScan();
        QVERIFY(seen.contains("fillsign/FillSmartPreflight"));
        QCOMPARE(calls, 0);
        // an error from the service is explained and nothing is filled
        net::setOverride([&](const net::Request&) { ++calls; net::Response a; a.status = 401; a.error = "401"; return a; });
        MainWindow::setDialogHook([&](const QString& n, const QVariantMap& props, QVariantMap& res) {
            seen << n;
            if (n == "fillsign/FillSmartPreflight") { res["accepted"] = true; res["remember"] = false; return true; }
            if (n == "MessageDialog") { [&] { QVERIFY(props.value("details").toString().contains("key")); }(); res["accepted"] = true; res["button"] = int(QMessageBox::Ok); return true; }
            return false;
        });
        x.c->autofill->smartScan();
        QCOMPARE(calls, 1);
        QVERIFY(x.c->autofill->status().contains("failed"));
        QCOMPARE(x.c->autofill->rowCount(), 0);
        net::setOverride({});
        MainWindow::setDialogHook(nullptr);
        resetProfiles();
    }
    void guidanceByDocumentKind_FR_FRM_15() {
        resetProfiles(); makeProfile();
        // fillable
        auto x = open(namedForm({"Name", "City"}), "guide1.pdf");
        auto* g = x.p->findChild<GuideController*>("fill-guide");
        QVERIFY(g);
        g->refresh();
        QVERIFY(g->shown());
        QCOMPARE(g->kind(), QString("fillable"));
        QVERIFY2(g->text().contains("2 field"), qPrintable(g->text()));
        QVERIFY(!g->actionText().isEmpty());
        QVERIFY(fstest::vis(*x.w, "fill-guide"));
        g->run();                                                    // opens the review; nothing is filled until Apply
        QCOMPARE(x.p->activeInspector(), QString("fill-autofill"));
        QVERIFY(!g->shown() || g->kind() == "ai");                   // only the "Try with AI" offer can follow, and only when the local result is poor
        QVERIFY(x.c->autofill->rowCount() >= 1);
        for (auto& f : x.c->form->allFields()) QVERIFY(f.value.isEmpty());
        // flat
        auto y = open(testpdf::simple(1, 6), "guide2.pdf");
        auto* g2 = y.p->findChild<GuideController*>("fill-guide");
        g2->refresh();
        QCOMPARE(g2->kind(), QString("flat"));
        QVERIFY(g2->shown());
        g2->dismiss();
        QVERIFY(!g2->shown());
        g2->refresh();
        QVERIFY(!g2->shown());                                       // dismissed for this page
        // only in Fill & Sign
        y.w->setMode(Mode::View);
        g2->refresh();
        QVERIFY(!g2->shown());
        resetProfiles();
    }

    void scannedFormFindsFieldsFromOcr_FR_FRM_15() {
        if (!opt::ocrAvailable()) QSKIP("tesseract not available");
        resetProfiles(); makeProfile();
        QImage im(1650, 700, QImage::Format_RGB32); im.fill(Qt::white);
        { QPainter p(&im); p.setPen(Qt::black); QFont f("DejaVu Sans"); f.setPixelSize(100); p.setFont(f); p.drawText(40, 200, "Surname:"); p.drawText(40, 450, "City:"); }
        QByteArray png; { QBuffer b(&png); b.open(QIODevice::WriteOnly); im.save(&b, "PNG"); }
        std::unique_ptr<PdfDoc> d0(testpdf::open(testpdf::build({testpdf::PageSpec{}})));
        d0->edit("scan", [&] { edit::placeImage(*d0, 0, png, QRectF(0, 100, 595, 248)); });
        auto x = open(d0->toBytes(), "guide-scan.pdf");
        auto* g = x.p->findChild<GuideController*>("fill-guide");
        g->refresh();
        QCOMPARE(g->kind(), QString("scanned"));
        QVERIFY(g->shown() && !g->actionText().isEmpty());
        QVERIFY(x.p->doc()->textLines(0).isEmpty());
        QCOMPARE(g->actionText(), QString("Auto-fill"));            // ONE primary action: read the text, detect, match
        QCOMPARE(g->secondaryText(), QString("Skip reading"));
        QCOMPARE(g->secondary2Text(), QString("Detect fields"));
        g->run();
        QVERIFY2(!x.p->doc()->textLines(0).isEmpty(), "the recognised text layer is in the document");
        QCOMPARE(x.p->activeInspector(), QString("fill-autofill"));
        QStringList labels;
        for (const auto& a : x.c->cover->areas(0)) labels << a.label;
        QVERIFY2(labels.contains("Surname") && labels.contains("City"), qPrintable(labels.join(",")));
        g->secondary2();                                             // Detect fields only: editable proposals in the panel
        QVERIFY(!g->shown());
        QVERIFY(x.c->authoring());
        QCOMPARE(x.p->activeInspector(), QString("fill-props"));
        QVERIFY2(x.c->author->proposalList().size() >= 2, "proposed fields for the scan");
        x.c->author->createChecked();                                // the proposals become real fields
        x.c->form->refreshNow();
        QVERIFY(x.c->form->allFields().size() >= 2);
        resetProfiles();
    }
    void findFieldsWithAi_FR_AIF_14() {
        resetProfiles(); makeProfile();
        configureAi();
        QImage im(1275, 825, QImage::Format_RGB32); im.fill(Qt::white);
        QByteArray png; { QBuffer b(&png); b.open(QIODevice::WriteOnly); im.save(&b, "PNG"); }
        std::unique_ptr<PdfDoc> d0(testpdf::open(testpdf::build({testpdf::PageSpec{}})));
        d0->edit("scan", [&] { edit::placeImage(*d0, 0, png, QRectF(0, 0, 595, 385)); });
        auto x = open(d0->toBytes(), "locate.pdf");
        QByteArray lastBody; int calls = 0;
        net::setOverride([&](const net::Request& r) {
            ++calls; lastBody = r.body;
            QJsonArray fields{QJsonObject{{"label", "Surname"}, {"kind", "line"}, {"box", QJsonArray{300, 200, 900, 208}}},
                              QJsonObject{{"label", "City"}, {"kind", "line"}, {"box", QJsonArray{300, 400, 900, 408}}}};
            net::Response a; a.status = 200; a.body = envelope(QJsonObject{{"fields", fields}});
            return a;
        });
        bool locate = false;
        MainWindow::setDialogHook([&](const QString& n, const QVariantMap& props, QVariantMap& res) {
            if (n == "fillsign/FillSmartPreflight") { locate = props.value("locate").toBool(); res["accepted"] = true; res["remember"] = false; return true; }
            return false;
        });
        x.c->author->detect();
        QVERIFY(x.c->author->suggestAi());                             // nothing found locally on a blank picture: the AI is OFFERED, never started
        QTest::qWait(100);
        QCOMPARE(calls, 0);
        QVERIFY(x.c->ai->has(AiStep::DetectFields));
        x.c->author->findWithAi();                                      // the user presses "Detect fields with AI"
        QVERIFY(locate);
        QCOMPARE(calls, 1);
        QVERIFY2(!QString::fromUtf8(lastBody).contains("Ada"), "no profile value is sent");
        QStringList labels;
        for (const auto& v : x.c->author->proposalList()) labels << v.toMap().value("label").toString();
        QVERIFY2(labels.contains("Surname") && labels.contains("City"), qPrintable(labels.join(",")));
        net::setOverride({});
        MainWindow::setDialogHook(nullptr);
        resetProfiles();
    }
    void proposalLabelAndSizeAreChosenBeforeCreate_FR_FRM_15() {
        resetProfiles(); makeProfile(); configureAi();
        QImage im(1275, 825, QImage::Format_RGB32); im.fill(Qt::white);
        QByteArray png; { QBuffer b(&png); b.open(QIODevice::WriteOnly); im.save(&b, "PNG"); }
        std::unique_ptr<PdfDoc> d0(testpdf::open(testpdf::build({testpdf::PageSpec{}})));
        d0->edit("scan", [&] { edit::placeImage(*d0, 0, png, QRectF(0, 0, 595, 385)); });
        auto x = open(d0->toBytes(), "label-size.pdf");
        net::setOverride([&](const net::Request&) {
            QJsonArray fields{QJsonObject{{"label", "FIMmMa"}, {"kind", "line"}, {"box", QJsonArray{300, 200, 900, 208}}},
                              QJsonObject{{"label", "City"}, {"kind", "line"}, {"box", QJsonArray{300, 400, 900, 408}}}};
            net::Response a; a.status = 200; a.body = envelope(QJsonObject{{"fields", fields}});
            return a;
        });
        MainWindow::setDialogHook([&](const QString& n, const QVariantMap&, QVariantMap& res) {
            if (n == "fillsign/FillSmartPreflight") { res["accepted"] = true; res["remember"] = false; return true; }
            return false;
        });
        x.c->author->findWithAi();
        QCOMPARE(x.c->author->proposalList().size(), 2);
        x.c->author->setProposalLabel(0, "Cognome");                     // the user fixes the label
        x.c->author->setFieldSize(0);
        auto heightOf = [&](int size) {
            x.c->author->setFieldSize(size);
            return x.c->author->proposals()[1].rect.height();
        };
        QVERIFY(heightOf(0) > 0);
        x.c->author->setFieldSize(2);
        QCOMPARE(x.c->author->fieldSize(), 2);
        x.c->author->createChecked();
        x.c->form->refreshNow();
        QStringList names; for (auto& f : x.c->form->allFields()) names << f.name;
        QVERIFY2(names.contains("Cognome"), qPrintable(names.join(",")));
        x.c->author->setFieldSize(1);
        net::setOverride({});
        MainWindow::setDialogHook(nullptr);
        resetProfiles();
    }
    void detectAndFindWithAiOnAllPages_FR_AIF_14() {
        resetProfiles(); makeProfile(); configureAi();
        QImage im(1275, 825, QImage::Format_RGB32); im.fill(Qt::white);
        QByteArray png; { QBuffer b(&png); b.open(QIODevice::WriteOnly); im.save(&b, "PNG"); }
        std::unique_ptr<PdfDoc> d0(testpdf::open(testpdf::build({testpdf::PageSpec{}, testpdf::PageSpec{}})));
        d0->edit("scan", [&] { edit::placeImage(*d0, 0, png, QRectF(0, 0, 595, 385)); edit::placeImage(*d0, 1, png, QRectF(0, 0, 595, 385)); });
        auto x = open(d0->toBytes(), "allpages.pdf");
        QCOMPARE(x.c->author->pageCount(), 2);
        int calls = 0;
        net::setOverride([&](const net::Request&) {
            ++calls;
            QJsonArray fields{QJsonObject{{"label", QString("Name %1").arg(calls)}, {"kind", "line"}, {"box", QJsonArray{300, 200, 900, 208}}}};
            net::Response a; a.status = 200; a.body = envelope(QJsonObject{{"fields", fields}});
            return a;
        });
        QVariantMap seenProps;
        MainWindow::setDialogHook([&](const QString& n, const QVariantMap& props, QVariantMap& res) {
            if (n == "fillsign/FillSmartPreflight") { seenProps = props; res["accepted"] = true; res["remember"] = false; return true; }
            return false;
        });
        x.c->author->setAllPages(true);
        x.c->author->findWithAi();
        QCOMPARE(calls, 2);                                                  // one request per page
        QCOMPARE(seenProps.value("pages").toInt(), 2);
        QVERIFY(!seenProps.value("estimate").toString().isEmpty());
        QSet<int> pagesSeen; for (const auto& a : x.c->author->proposals()) pagesSeen << a.page;
        QCOMPARE(pagesSeen, QSet<int>({0, 1}));
        x.c->author->detect();                                               // local detection over every page too (blank pictures: the AI is only offered)
        QVERIFY(x.c->author->detected());
        QTest::qWait(100);
        QCOMPARE(calls, 2);
        x.c->author->setAllPages(false);
        net::setOverride({});
        MainWindow::setDialogHook(nullptr);
        resetProfiles();
    }
    void scanCanSkipReading_FR_FRM_15() {
        resetProfiles(); makeProfile();
        QImage im(1650, 700, QImage::Format_RGB32); im.fill(Qt::white);
        std::unique_ptr<PdfDoc> d0(testpdf::open(testpdf::build({testpdf::PageSpec{}})));
        QByteArray png; { QBuffer b(&png); b.open(QIODevice::WriteOnly); im.save(&b, "PNG"); }
        d0->edit("scan", [&] { edit::placeImage(*d0, 0, png, QRectF(0, 100, 595, 248)); });
        auto x = open(d0->toBytes(), "guide-skip.pdf");
        auto* g = x.p->findChild<GuideController*>("fill-guide");
        g->refresh();
        if (g->secondaryText() != "Skip reading") QSKIP("no OCR here: there is no reading to skip");
        g->skip();
        QCOMPARE(g->state(), QString("scan-text"));                  // the banner goes on without the reading
        QCOMPARE(g->actionText(), QString("Auto-fill"));
        QCOMPARE(g->secondaryText(), QString("Detect fields"));
    }
    void noProfileShowsHint_FR_FRM_10() {
        resetProfiles();
        auto x = open(fillfx::formPdf(), "prof5.pdf");
        x.w->action("profile.autofill")->trigger();
        QTRY_VERIFY(fstest::vis(*x.w, "autofill-profile"));                       // only "Create your profile…" is offered
        QVERIFY(fstest::vis(*x.w, "autofill-profile")->property("text").toString().contains("Create", Qt::CaseInsensitive));
        QVERIFY(!fstest::vis(*x.w, "autofill-apply"));
        QVERIFY(!fstest::vis(*x.w, "autofill-smart"));
    }
};
QTEST_MAIN(TestProfileUi)
#include "test_profile_ui.moc"

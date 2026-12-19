// Visual check of the 0.3.2 UI changes at the four reference sizes, light and dark:
// rotated view, history dialog, protected file (lock in tab, status bar and mode bar), signed file, OCR dialog with the
// language folder hint, command palette with recent commands and its empty state.
// `FOLIO_SHOTS_DIR=/tmp/shots build/test_release032_shots`.
#include "core/netfetch.h"
#include "core/pades.h"
#include "core/smartfill.h"
#include "core/secrets.h"
#include "features/fill_ctl.h"
#include "core/fill_form.h"
#include "features/sign_cert.h"
#include "testpdf.h"
#include "ui/qmlregister.h"
#include "ui/settings.h"
#include "features/fill_guide.h"
#include "features/smart_ai.h"
#include "ui/themestate.h"
#include "uishots.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QQuickItem>
#include <QtTest>
using namespace folio;

class TestRelease032Shots : public QObject {
    Q_OBJECT
    static QQuickItem* anyItem(MainWindow& w, const QString& name) {
        const auto items = w.window()->findChildren<QQuickItem*>(name);
        return items.isEmpty() ? nullptr : items.first();
    }
    void shootDialog(MainWindow& w, const QString& name, const std::function<void()>& show) {
        QTimer::singleShot(700, &w, [&w, name] {
            QImage img = w.window()->grabWindow();
            uishots::save(img, name);
            QVERIFY2(uishots::looksPainted(img), qPrintable(name));
            QTest::keyClick(w.window(), Qt::Key_Escape);
            QTest::qWait(100);
            for (const char* btn : {"dialog-reject", "dialog-accept"}) {
                QQuickItem* b = anyItem(w, btn);
                if (b && b->isVisible() && b->isEnabled()) { QTest::mouseClick(w.window(), Qt::LeftButton, {}, uitest::centerOf(b)); break; }
            }
        });
        show();
    }
private slots:
    void initTestCase() { registerQmlTypes(); }
    void certificateDialogs() {
        secrets::setMemoryOnly(true);
        const QString d = QDir::tempPath() + "/r032-cert";
        QDir().mkpath(d);
        if (QProcess::execute("openssl", {"req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", d + "/k.pem", "-out", d + "/c.pem", "-days", "365", "-subj", "/CN=Daniele Rossi"}) != 0 ||
            QProcess::execute("openssl", {"pkcs12", "-export", "-inkey", d + "/k.pem", "-in", d + "/c.pem", "-out", d + "/s.p12", "-passout", "pass:pw"}) != 0) QSKIP("openssl is not available");
        QFile pf(d + "/s.p12"); pf.open(QIODevice::ReadOnly);
        const QByteArray p12 = pf.readAll();
        sign::CertStore store(fillsign::db());
        for (const auto& c : store.certs()) store.remove(c.id);
        const QString id = store.import(p12, "pw", "Daniele Rossi (work)", nullptr);
        QVERIFY(!id.isEmpty());
        const QString plain = testpdf::writeTemp(testpdf::simple(3, 12), "r032-sign.pdf");
        const QString signedPdf = QDir::tempPath() + "/r032-signed.pdf";
        pades::SignOptions o; o.pkcs12 = p12; o.password = "pw"; o.rect = QRectF(300, 700, 220, 70); o.reason = "I approve this document"; o.location = "Rome";
        QVERIFY(pades::signFile(plain, signedPdf, o).ok);
        MainWindow w; w.show();
        const QSize sizes[] = {{800, 600}, {1024, 700}, {1360, 860}, {1920, 1080}};
        for (bool dark : {false, true}) {
            ThemeState::instance().setDark(dark);
            const QString sfx = dark ? "dark" : "light";
            for (const QSize& s : sizes) {
                const QString sz = QString("%1x%2-%3").arg(s.width()).arg(s.height()).arg(sfx);
                auto* p = w.openFile(plain);
                QVERIFY(p);
                w.resize(s.width(), s.height()); QTest::qWait(250);
                shootDialog(w, "sign-cert-" + sz, [&] {
                    w.execDialog("app/AppSignCertDialog", {{"certs", QVariantList{QVariantMap{{"id", id}, {"label", "Daniele Rossi (work) (until 2027)"}}}}, {"current", id}, {"pageCount", 3},
                                                           {"fields", QVariantList{"Approval"}}, {"pictures", QVariantList{QVariantMap{{"id", "x"}, {"name", "My signature"}}}}, {"defaults", QVariantMap{}}});
                });
                shootDialog(w, "certs-" + sz, [&] { auto* c = new fillsign::CertController(&w, &w); w.execDialog("app/AppCertsDialog", {}, c); QTimer::singleShot(1500, c, &QObject::deleteLater); });
                w.closeDocument(p, false);
                auto* q = w.openFile(signedPdf);
                QVERIFY(q);
                w.resize(s.width(), s.height()); QTest::qWait(250);
                shootDialog(w, "sig-check-" + sz, [&] {
                    auto* c = new fillsign::CheckController(&w, signedPdf, &w);
                    c->run(); c->wait(); QTest::qWait(60);
                    w.execDialog("app/AppCheckSigsDialog", {}, c);
                    QTimer::singleShot(1500, c, &QObject::deleteLater);
                });
                uishots::save(uishots::shoot(w, s, 500), "signed-doc-" + sz);
                w.closeDocument(q, false);
            }
        }
        ThemeState::instance().setDark(false);
        store.remove(id);
        secrets::setMemoryOnly(false);
    }
    // Profiles editor: buttons must not wrap, nothing overflows (Daniele's report, 2026-12-19)
    void profilesDialog() {
        using namespace fillsign;
        secrets::setMemoryOnly(true);
        for (auto& pr : profiles().profiles()) profiles().remove(pr.id);
        profiles().create("Daniele", {});
        invalidateProfile();
        MainWindow w; w.show();
        const QSize sizes[] = {{800, 600}, {1024, 700}, {1360, 860}};
        for (bool dark : {false, true}) {
            ThemeState::instance().setDark(dark);
            for (const QSize& s : sizes) {
                w.resize(s.width(), s.height()); QTest::qWait(300);
                shootDialog(w, QString("profiles-%1x%2-%3").arg(s.width()).arg(s.height()).arg(dark ? "dark" : "light"), [&] { w.action("profile.edit")->trigger(); });
            }
        }
        ThemeState::instance().setDark(false);
        for (auto& pr : profiles().profiles()) profiles().remove(pr.id);
        invalidateProfile();
        secrets::setMemoryOnly(false);
    }
    void smartFillScreens() {
        using namespace fillsign;
        secrets::setMemoryOnly(true);
        for (auto& pr : profiles().profiles()) profiles().remove(pr.id);
        const QString pid = profiles().create("Me", {});
        profiles().addField(pid, profile::FieldDef{"first_name", "First name", "text", {}, false}, "Ada");
        profiles().addField(pid, profile::FieldDef{"birth_date", "Date of birth", "date", {}, false}, "1990-05-17");
        invalidateProfile();
        smartfill::AiConfig cfg; cfg.baseUrl = "https://api.openai.com/v1"; cfg.model = "gpt-4o-mini"; cfg.apiKey = "sk-demo";
        smartfill::saveConfig(cfg);
        std::unique_ptr<PdfDoc> d(testpdf::open(testpdf::simple(1, 3)));
        QVector<fill::FieldSpec> specs;
        double y = 200;
        for (const QString& n : {"Moniker", "Born on", "Favourite colour"}) { fill::FieldSpec f; f.tool = fill::Tool::Text; f.name = n; f.page = 0; f.rect = QRectF(72, y, 220, 20); f.tooltip = n; specs << f; y += 40; }
        fill::createFields(*d, specs, "Add");
        const QString form = testpdf::writeTemp(d->toBytes(), "r032-smart.pdf");
        net::setOverride([](const net::Request& r) {
            const QJsonObject req = QJsonDocument::fromJson(r.body).object();
            const QJsonObject user = QJsonDocument::fromJson(req.value("messages").toArray().at(1).toObject().value("content").toString().toUtf8()).object();
            QJsonArray maps;
            for (const auto& f : user.value("fields").toArray()) {
                const QString l = f.toObject().value("label").toString(), ref = f.toObject().value("ref").toString();
                if (l == "Moniker") maps << QJsonObject{{"ref", ref}, {"profile_key", "first_name"}, {"transform", "none"}, {"confidence", 0.95}};
                if (l == "Born on") maps << QJsonObject{{"ref", ref}, {"profile_key", "birth_date"}, {"transform", "date_dmy"}, {"confidence", 0.7}};
            }
            net::Response a; a.status = 200;
            a.body = QJsonDocument(QJsonObject{{"choices", QJsonArray{QJsonObject{{"message", QJsonObject{{"content", QString::fromUtf8(QJsonDocument(QJsonObject{{"mappings", maps}}).toJson(QJsonDocument::Compact))}}}}}}}).toJson(QJsonDocument::Compact);
            return a;
        });
        MainWindow w; w.show();
        const QSize sizes[] = {{800, 600}, {1024, 700}, {1360, 860}, {1920, 1080}};
        for (bool dark : {false, true}) {
            ThemeState::instance().setDark(dark);
            const QString sfx = dark ? "dark" : "light";
            for (const QSize& s : sizes) {
                const QString sz = QString("%1x%2-%3").arg(s.width()).arg(s.height()).arg(sfx);
                auto* p = w.openFile(form);
                QVERIFY(p);
                w.setMode(Mode::FillSign);
                w.resize(s.width(), s.height()); QTest::qWait(500);
                if (auto* g = p->findChild<GuideController*>("fill-guide")) g->refresh();
                QTest::qWait(150);
                uishots::save(w.window()->grabWindow(), "fill-guide-" + sz);
                shootDialog(w, "ai-settings-" + sz, [&] { auto* c = new AiSettingsController(&w, &w); w.execDialog("app/AppAiDialog", {{"baseUrl", cfg.baseUrl}, {"model", cfg.model}, {"includeImage", false}}, c); QTimer::singleShot(1500, c, &QObject::deleteLater); });
                shootDialog(w, "smart-preflight-" + sz, [&] {
                    w.execDialog("fillsign/FillSmartPreflight", {{"host", "api.openai.com"}, {"model", "gpt-4o-mini"}, {"local", false}, {"labels", QStringList{"Moniker", "Born on", "Favourite colour"}},
                                                                 {"keys", QStringList{"first_name", "birth_date"}}, {"image", false}, {"count", 3}});
                });
                MainWindow::setDialogHook([](const QString& n, const QVariantMap&, QVariantMap& res) { if (n != "fillsign/FillSmartPreflight") return false; res["accepted"] = true; res["remember"] = false; return true; });
                folio::settings::store().remove("ai/preflightOk");
                controller(p)->autofill->smartScan();
                MainWindow::setDialogHook(nullptr);
                p->showInspector("fill-autofill");
                QTest::qWait(300);
                uishots::save(w.window()->grabWindow(), "smart-fill-panel-" + sz);
                w.closeDocument(p, false);
            }
        }
        ThemeState::instance().setDark(false);
        net::setOverride({});
        for (auto& pr : profiles().profiles()) profiles().remove(pr.id);
        invalidateProfile();
        secrets::setMemoryOnly(false);
    }
    void screens() { try { screensImpl(); } catch (const std::exception& e) { QFAIL(e.what()); } }
    void screensImpl() {
        MainWindow w; w.show();
        const QString plain = testpdf::writeTemp(testpdf::simple(3, 12), "r032-plain.pdf");
        const QString prot = QDir::tempPath() + "/r032-protected.pdf";
        QFile::remove(prot);
        const bool haveProt = QProcess::execute("qpdf", {"--encrypt", "", "owner", "256", "--print=none", "--extract=n", "--modify=none", "--annotate=n", "--", plain, prot}) <= 3;
        const QSize sizes[] = {{800, 600}, {1024, 700}, {1360, 860}, {1920, 1080}};
        for (bool dark : {false, true}) {
            ThemeState::instance().setDark(dark);
            const QString sfx = dark ? "dark" : "light";
            for (const QSize& s : sizes) {
                const QString sz = QString("%1x%2-%3").arg(s.width()).arg(s.height()).arg(sfx);
                auto name = [&](const char* n) { return QString("%1-%2").arg(n, sz); };
                auto* p = w.openFile(plain);
                QVERIFY(p);
                w.setMode(Mode::View);
                // rotated view
                p->view()->setViewRotation(90);
                uishots::save(uishots::shoot(w, s, 500), name("rotate-90"));
                p->view()->setViewRotation(0);
                // history dialog with three steps, the last one undone
                p->doc()->rotatePages({0}, 90); p->doc()->rotatePages({1}, 90); p->doc()->deletePages({2});
                p->doc()->undo();
                w.resize(s.width(), s.height()); QTest::qWait(250);
                shootDialog(w, name("history"), [&] { w.action("edit.history")->trigger(); });
                // palette: recent tag, then the empty state
                w.action("app.palette")->trigger(); QTest::qWait(400);
                uishots::save(w.window()->grabWindow(), name("palette-recent"));
                for (char c : {'q', 'z', 'q', 'z'}) QTest::keyClick(w.window(), c);
                QTest::qWait(250);
                uishots::save(w.window()->grabWindow(), name("palette-empty"));
                QTest::keyClick(w.window(), Qt::Key_Escape); QTest::qWait(150);
                shootDialog(w, name("ocr"), [&] {
                    w.execDialog("app/AppOcrDialog", {{"languages", QVariantList{QVariantMap{{"code", "eng"}, {"label", "English"}, {"checked", true}}, QVariantMap{{"code", "ita"}, {"label", "Italian"}, {"checked", false}}}},
                                                       {"dataFolder", "/home/user/.local/share/Folio/tessdata"}});
                });
                w.closeDocument(p, false);
                if (haveProt) {
                    auto* q = w.openFile(prot);
                    QVERIFY(q);
                    uishots::save(uishots::shoot(w, s, 500), name("protected"));
                    w.closeDocument(q, false);
                }
            }
        }
        ThemeState::instance().setDark(false);
    }
};
QTEST_MAIN(TestRelease032Shots)
#include "test_release032_shots.moc"

// GUI tests for the app area on the Qt Quick shell: palette, settings, recovery, help dialogs, compress, tables, OCR, security
// (FR-APP-06/09/10/17, FR-OPT-01/12, FR-OCR-01..06, FR-SEC-01..04/12). Dialogs are answered through MainWindow::setDialogHook.
#include "core/edit_content.h"
#include "core/edit_text.h"
#include "core/opt_ocr.h"
#include "core/sec_ops.h"
#include "edit_fixtures.h"
#include "fillsign_ui.h"
#include "features/app_help.h"
#include "features/app_prefs.h"
#include "features/app_recovery.h"
#include "features/app_settings.h"
#include "features/opt_feature.h"
#include "features/opt_ocr_ui.h"
#include "features/fill_guide.h"
#include "core/pades.h"
#include "core/secrets.h"
#include "features/fill_ctl.h"
#include "features/sec_feature.h"
#include "features/sign_cert.h"
#include "testpdf.h"
#include "ui/qmlregister.h"
#include "ui/mainwindow.h"
#include "ui/settings.h"
#include "ui/themestate.h"
#include "uishots.h"
#include <QBuffer>
#include <QClipboard>
#include <QProcess>
#include <QQmlContext>
#include <QQuickImageProvider>
#include <QQuickItem>
#include <QtTest>
using namespace folio;

class TestAppGui : public QObject {
    Q_OBJECT
    static QString tmp(const QByteArray& b, const QString& n) { return testpdf::writeTemp(b, n); }
    struct Seen { QString name; QVariantMap props; };
    QList<Seen> seen;
    void answer(std::function<QVariantMap(const QString&, const QVariantMap&)> fn) {
        seen.clear();
        MainWindow::setDialogHook([this, fn](const QString& n, const QVariantMap& p, QVariantMap& r) { seen.append({n, p}); r = fn(n, p); return true; });
    }
    static QVariantMap accept(QVariantMap extra = {}) { extra["accepted"] = true; return extra; }
    static QVariantMap cancel() { return {{"accepted", false}}; }
    QString outPath;
    void answerFiles(const QString& path) {
        outPath = path;
        MainWindow::setFileHook([this](const QString&, const QString&, const QString&) { return QStringList{outPath}; });
    }
private slots:
    void initTestCase() { registerQmlTypes(); }
    void init() {
        for (const char* k : {"view", "theme", "author", "units", "recovery", "tutorial", "palette"}) settings::store().remove(k);
        settings::store().sync();
    }
    void cleanup() { MainWindow::setDialogHook({}); MainWindow::setFileHook({}); }

    // ---------------------------------------------------------------- palette
    void commandPalette_FR_APP_09() {
        MainWindow w; w.resize(1000, 700); w.show();
        QVERIFY(QTest::qWaitForWindowExposed(w.window()));
        QVERIFY(w.action("app.palette"));
        QCOMPARE(w.action("app.palette")->shortcut(), QKeySequence(Qt::CTRL | Qt::Key_K));
        auto* model = qobject_cast<QAbstractItemModel*>(w.engine()->rootContext()->contextProperty("paletteModel").value<QObject*>());
        QVERIFY(model);
        auto ids = [&] { QStringList l; for (int i = 0; i < model->rowCount(); ++i) l << model->data(model->index(i, 0), ActionList::IdRole).toString(); return l; };
        QVERIFY(model->rowCount() > 10);
        model->setProperty("query", "stngs");                    // fuzzy: s-t-n-g-s matches "Settings"
        QVERIFY(ids().contains("edit.settings"));
        model->setProperty("query", "zzzzqq");
        QVERIFY(ids().isEmpty());
        model->setProperty("query", "keyboard shortcuts");
        QCOMPARE(ids().value(0), QString("help.shortcuts"));
        model->setProperty("query", "");
        // Ctrl+K opens the palette; typing and Enter run the highlighted command
        auto* pal = w.window()->findChild<QObject*>("command-palette");
        QVERIFY(pal);
        QElapsedTimer t; t.start();
        QTest::keyClick(w.window(), Qt::Key_K, Qt::ControlModifier);
        QTRY_VERIFY_WITH_TIMEOUT(pal->property("visible").toBool(), 1000);
        QVERIFY2(t.elapsed() < 400, "opening the palette must be instant");     // latency assertion
        answer([](const QString&, const QVariantMap&) { return cancel(); });
        for (QChar c : QStringLiteral("tutor")) QTest::keyClick(w.window(), c.toLatin1());
        QTest::keyClick(w.window(), Qt::Key_Return);
        QTRY_VERIFY_WITH_TIMEOUT(!seen.isEmpty(), 2000);
        QCOMPARE(seen[0].name, QString("app/AppTutorialDialog"));
        QVERIFY(!pal->property("visible").toBool());
    }

    // ---------------------------------------------------------------- settings
    void settingsApplyLive_FR_APP_10() {
        MainWindow w; w.resize(800, 600); w.show();
        SettingsController c(&w);
        QCOMPARE(c.theme(), QString("system"));
        QVERIFY(!prefs::author().isEmpty());                    // defaults to the OS user
        c.setTheme("dark");
        QCOMPARE(prefs::theme(), prefs::Theme::Dark);
        QVERIFY(ThemeState::instance().dark());                 // the QML Theme follows
        QVERIFY(qApp->palette().color(QPalette::Window).lightness() < 100);
        c.setTheme("light");
        QVERIFY(!ThemeState::instance().dark());
        c.setTheme("system");
        QCOMPARE(prefs::theme(), prefs::Theme::System);
        c.setUnits("in"); QCOMPARE(prefs::units(), QString("in"));
        c.setUnits("bogus"); QCOMPARE(prefs::units(), QString("in"));
        c.setZoom("page"); QCOMPARE(prefs::defaultZoom(), QString("page"));
        c.setAuthor("Ada Lovelace"); QCOMPARE(prefs::author(), QString("Ada Lovelace"));
        c.setAuthor("  "); QVERIFY(prefs::author() != "Ada Lovelace" && !prefs::author().isEmpty());
        c.setAuthor("Ada Lovelace");
        c.setRecovery(45); QCOMPARE(prefs::recoveryInterval(), 45);
        c.setRecovery(1); QCOMPARE(prefs::recoveryInterval(), 5);   // clamped
        c.setReading(2); QCOMPARE(prefs::readingMode(), 2);
        // a document opened now uses the default zoom (fit page)
        auto* p = w.openFile(tmp(testpdf::simple(3, 5), "defzoom.pdf"));
        QCOMPARE(p->view()->fitMode(), DocView::FitMode::Page);
        w.closeDocument(p, false);
        // reset asks first
        answer([](const QString&, const QVariantMap&) { return QVariantMap{{"accepted", false}, {"button", int(QMessageBox::Cancel)}}; });
        QVERIFY(!c.resetToDefaults());
        QCOMPARE(prefs::units(), QString("in"));
        answer([](const QString&, const QVariantMap&) { return QVariantMap{{"accepted", true}, {"button", int(QMessageBox::Ok)}}; });
        QVERIFY(c.resetToDefaults());
        QCOMPARE(prefs::units(), QString("mm"));
        QCOMPARE(prefs::recoveryInterval(), 30);
        QCOMPARE(c.theme(), QString("system"));
        QCOMPARE(prefs::readingMode(), 0);
    }
    // Closing the last document returns to Home (no tab is current) and the application keeps running; the tab bar has no Home tab.
    void closingLastTabShowsHome() {
        answer([](const QString&, const QVariantMap&) { return QVariantMap{{"accepted", false}}; });   // the first-run tutorial must not block
        MainWindow w; w.resize(1000, 700); w.show();
        QVERIFY(QTest::qWaitForWindowExposed(w.window()));
        auto* p = w.openFile(tmp(testpdf::simple(2, 5), "lasttab.pdf"));
        QVERIFY(p);
        QCOMPARE(w.currentIndex(), 1);
        QTest::qWait(300);
        QQuickItem* closeBtn = nullptr;                              // the tab's own close button, clicked like a person would
        std::function<void(QQuickItem*)> find = [&](QQuickItem* it) { if (it->objectName() == "tab-close" && it->isVisible()) closeBtn = it; for (QQuickItem* c : it->childItems()) find(c); };
        find(w.window()->contentItem());
        QVERIFY(closeBtn);
        QTest::mouseClick(w.window(), Qt::LeftButton, {}, closeBtn->mapToScene(QPointF(closeBtn->width() / 2, closeBtn->height() / 2)).toPoint());
        QTest::qWait(800);
        QVERIFY(w.window()->isVisible());
        QCOMPARE(w.currentIndex(), 0);
        QVERIFY(w.pages().isEmpty());
        QVERIFY(w.window()->findChild<QObject*>("open-pdf-button"));   // the only button left in the tab bar
        // and a document opens again afterwards
        QVERIFY(w.openFile(tmp(testpdf::simple(1, 5), "again.pdf")));
        QCOMPARE(w.currentIndex(), 1);
        for (auto* pg : QList<DocumentPage*>(w.pages())) w.closeDocument(pg, false);
    }
    void settingsCommand() {
        MainWindow w; w.show();
        QVERIFY(w.action("edit.settings"));
        QCOMPARE(w.action("edit.settings")->shortcut(), QKeySequence(Qt::CTRL | Qt::Key_Comma));
        answer([](const QString&, const QVariantMap&) { return accept(); });
        w.action("edit.settings")->trigger();
        QCOMPARE(seen.value(0).name, QString("app/AppSettingsDialog"));
    }

    // ---------------------------------------------------------------- recovery
    void recoverySnapshotAndRestore_FR_APP_06() {
        const QString dir = recoveryui::dir();
        QDir(dir).removeRecursively();
        MainWindow w; w.resize(900, 600); w.show();
        auto* p = w.openFile(tmp(testpdf::simple(3, 7), "rec.pdf"));
        auto* rc = p->data<RecoveryController>("app-recovery");
        QVERIFY(rc);
        rc->snapshotNow();
        recoveryui::waitIdle();
        QCOMPARE(recovery::list(dir).size(), 0);            // clean document: nothing written
        p->doc()->deletePages({0});
        QVERIFY(p->doc()->isDirty());
        rc->snapshotNow();
        QCOMPARE(rc->snapshotsWritten(), 1);
        recoveryui::waitIdle();
        auto l = recovery::list(dir);
        QCOMPARE(l.size(), 1);
        QVERIFY(!recovery::read(l[0]).isEmpty());
        QProcess q; q.start("qpdf", {"--check", l[0].file}); QVERIFY(q.waitForFinished(20000)); QCOMPARE(q.exitCode(), 0);
        // simulate a crash: keep the snapshot, then offer it again and restore it
        const QByteArray snap = recovery::read(l[0]); const auto entry = l[0];
        w.closeDocument(p, false);
        recoveryui::waitIdle();
        QCOMPARE(recovery::list(dir).size(), 0);            // a clean close removes it
        recovery::write(dir, entry.id, snap, entry.originalPath, entry.title);
        answer([](const QString&, const QVariantMap&) { return accept({{"action", "restore"}}); });
        recoveryui::offer(w);
        QCOMPARE(seen.value(0).name, QString("app/AppRecoveryDialog"));
        QCOMPARE(seen.value(0).props.value("entries").toList().size(), 1);
        QCOMPARE(w.pages().size(), 1);
        auto* r = w.pages().value(0);
        QCOMPARE(r->doc()->pageCount(), 2);
        QVERIFY(r->doc()->isDirty());
        recoveryui::waitIdle();
        QVERIFY(recovery::list(dir).size() >= 1);           // the restored state is protected again
        // clean close deletes the snapshot
        w.closeDocument(r, false);
        recoveryui::waitIdle();
        QCOMPARE(recovery::list(dir).size(), 0);
    }
    void recoveryDiscardAndLater() {
        const QString dir = recoveryui::dir();
        QDir(dir).removeRecursively();
        recovery::write(dir, "aaa", testpdf::simple(1, 1), "/x/a.pdf", "A");
        MainWindow w; w.show();
        answer([](const QString&, const QVariantMap&) { return cancel(); });          // "Ask me later"
        recoveryui::offer(w);
        QCOMPARE(recovery::list(dir).size(), 1);
        QCOMPARE(w.pages().size(), 0);
        answer([](const QString&, const QVariantMap&) { return accept({{"action", "discard"}}); });
        recoveryui::offer(w);
        QCOMPARE(recovery::list(dir).size(), 0);
        recoveryui::offer(w);                                                           // nothing left: no dialog
        QCOMPARE(seen.size(), 1);
    }

    // ---------------------------------------------------------------- help
    void tutorialAboutShortcuts_FR_APP_17() {
        QVERIFY(!tutorialDone());
        QCOMPARE(tutorialSlides().size(), 6);
        for (const QVariant& s : tutorialSlides()) QVERIFY(!s.toMap().value("title").toString().isEmpty() && !s.toMap().value("body").toString().contains("&&"));
        MainWindow w; w.resize(900, 600); w.show();
        for (const char* id : {"help.tutorial", "help.about", "help.shortcuts"}) QVERIFY(w.action(id));
        QCOMPARE(w.action("help.shortcuts")->shortcut(), QKeySequence(Qt::Key_F1));
        answer([](const QString&, const QVariantMap&) { return cancel(); });            // closing any way counts as done
        w.action("help.tutorial")->trigger();
        QCOMPARE(seen.value(0).name, QString("app/AppTutorialDialog"));
        QCOMPARE(seen.value(0).props.value("slides").toList().size(), 6);
        QVERIFY(tutorialDone());
        w.action("help.about")->trigger();
        QCOMPARE(seen.value(1).name, QString("app/AppAboutDialog"));
        const QString about = seen.value(1).props.value("text").toString();
        for (const char* s : {"GPL-3.0-or-later", "MuPDF", "AGPL", "Qt", "LGPL"}) QVERIFY2(about.contains(s), s);
        w.action("help.shortcuts")->trigger();
        QCOMPARE(seen.value(2).name, QString("app/AppShortcutsDialog"));
        const QVariantList rows = seen.value(2).props.value("rows").toList();
        QVERIFY(rows.size() > 5);
        bool hasF1 = false, hasPalette = false;
        for (const auto& r : rows) { hasF1 |= r.toMap().value("shortcut").toString() == "F1"; hasPalette |= r.toMap().value("shortcut").toString() == "Ctrl+K"; }
        QVERIFY(hasF1 && hasPalette);
    }

    // ---------------------------------------------------------------- recent files / thumbnails
    void thumbnailProvider() {
        MainWindow w; w.show();
        auto* prov = dynamic_cast<QQuickImageProvider*>(w.engine()->imageProvider("recentthumb"));
        QVERIFY(prov);
        const QString f = tmp(testpdf::simple(2, 5), "thumb.pdf");
        QSize sz;
        QImage img = prov->requestImage(f.mid(1), &sz, {});
        QVERIFY(!img.isNull() && img.height() > 50);
    }
    void sessionRestoresFitMode() {
        MainWindow w; w.show();
        const QString f = tmp(testpdf::simple(4, 5), "sess.pdf");
        auto* p = w.openFile(f);
        p->view()->setFitMode(DocView::FitMode::Actual);
        w.closeDocument(p, false);
        p = w.openFile(f);
        QTRY_COMPARE_WITH_TIMEOUT(p->view()->fitMode(), DocView::FitMode::Actual, 2000);
        w.closeDocument(p, false);
    }

    // ---------------------------------------------------------------- protected, signed and damaged files (0.3.2)
    // a hand-written PDF with a correct xref; `extraCatalog` goes into the catalog, `extraObjs` are objects 4..
    static QByteArray rawPdf(const QByteArray& extraCatalog, const QList<QByteArray>& extraObjs, const QByteArray& page3Extra) {
        QList<QByteArray> o;
        o << "<< /Type /Catalog /Pages 2 0 R " + extraCatalog + " >>" << "<< /Type /Pages /Kids [3 0 R] /Count 1 >>"
          << "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 300 300] " + page3Extra + " >>";
        o << extraObjs;
        QByteArray out = "%PDF-1.7\n"; QList<int> off;
        for (int i = 0; i < o.size(); ++i) { off << out.size(); out += QByteArray::number(i + 1) + " 0 obj\n" + o[i] + "\nendobj\n"; }
        const int xref = out.size();
        out += "xref\n0 " + QByteArray::number(o.size() + 1) + "\n0000000000 65535 f \n";
        for (int v : off) out += QByteArray::number(v).rightJustified(10, '0') + " 00000 n \n";
        out += "trailer\n<< /Size " + QByteArray::number(o.size() + 1) + " /Root 1 0 R >>\nstartxref\n" + QByteArray::number(xref) + "\n%%EOF\n";
        return out;
    }
    static QByteArray signedPdf() {
        return rawPdf("/AcroForm << /Fields [4 0 R] /SigFlags 3 >>",
                      {"<< /Type /Annot /Subtype /Widget /FT /Sig /T (Sig1) /Rect [10 10 120 50] /P 3 0 R /F 4 /V 5 0 R >>",
                       "<< /Type /Sig /Filter /Adobe.PPKLite /SubFilter /adbe.pkcs7.detached /ByteRange [0 10 20 10] /Contents <0000000000> /M (D:20260101000000Z) >>"},
                      "/Annots [4 0 R]");
    }
    // ---------------------------------------------------------------- certificate signatures (FR-SIG-01..05)
    QString makeP12(const QString& cn, const QString& pw, QByteArray* certDer = nullptr) {
        const QString d = QDir::tempPath() + "/folio-sigtest-" + cn.simplified().replace(' ', '_');
        QDir().mkpath(d);
        if (QProcess::execute("openssl", {"req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", d + "/k.pem", "-out", d + "/c.pem", "-days", "30", "-subj", "/CN=" + cn}) != 0) return {};
        if (QProcess::execute("openssl", {"pkcs12", "-export", "-inkey", d + "/k.pem", "-in", d + "/c.pem", "-out", d + "/s.p12", "-passout", "pass:" + pw}) != 0) return {};
        if (certDer) { QProcess p; p.start("openssl", {"x509", "-in", d + "/c.pem", "-outform", "DER"}); p.waitForFinished(); *certDer = p.readAllStandardOutput(); }
        return d + "/s.p12";
    }
    void certificateSigning_FR_SIG_01() {
        secrets::setMemoryOnly(true);
        QByteArray der;
        const QString p12 = makeP12("GUI Signer", "pw", &der);
        if (p12.isEmpty()) QSKIP("openssl is not available");
        QFile pf(p12); pf.open(QIODevice::ReadOnly);
        sign::CertStore store(fillsign::db());
        for (const auto& c : store.certs()) store.remove(c.id);
        QString err;
        const QString certId = store.import(pf.readAll(), "pw", "My certificate", &err);
        QVERIFY2(!certId.isEmpty(), qPrintable(err));
        QVERIFY(store.import(QFile(p12).exists() ? [&] { QFile f(p12); f.open(QIODevice::ReadOnly); return f.readAll(); }() : QByteArray(), "pw", "dup", &err).isEmpty());   // same certificate twice
        QVERIFY(store.import("junk", "pw", "x", &err).isEmpty());

        MainWindow w; w.resize(1000, 800); w.show();
        QVERIFY(w.action("sign.cert") && w.action("sign.check") && w.action("sign.certs"));
        QVERIFY(!w.action("sign.cert")->isEnabled());                                  // needs a document
        QVERIFY(w.action("sign.certs")->isEnabled());                                 // certificates are managed without one
        const QString src = tmp(testpdf::simple(2, 4), "cert-src.pdf");
        auto* p = w.openFile(src);
        QVERIFY(p);
        const QString out = QDir::tempPath() + "/folio-cert-signed.pdf";
        QFile::remove(out);
        answerFiles(out);
        answer([&](const QString& n, const QVariantMap& props) {
            if (n == "app/AppSignCertDialog") {
                [&] { QCOMPARE(props.value("certs").toList().size(), 1); QCOMPARE(props.value("pageCount").toInt(), 2); }();
                return accept({{"cert", certId}, {"position", 1}, {"page", 1}, {"field", ""}, {"reason", "GUI test"}, {"location", "Rome"}, {"contact", ""},
                               {"picture", ""}, {"output", 0}, {"timestamp", false}, {"tsaUrl", ""}, {"revocation", false}, {"embed", false}, {"addCert", false}});
            }
            return accept();
        });
        w.action("sign.cert")->trigger();
        QVERIFY(QFileInfo::exists(out));
        QVERIFY(w.current() && w.current()->doc()->path() == out);                    // the signed copy is open
        QVERIFY(w.current()->signedDoc());
        auto sigs = pades::checkFile(out, {});
        QCOMPARE(sigs.size(), 1);
        QCOMPARE(sigs[0].status, pades::Status::ValidUntrusted);
        QCOMPARE(sigs[0].reason, QString("GUI test"));
        QCOMPARE(sigs[0].location, QString("Rome"));
        QVERIFY(QProcess::execute("qpdf", {"--check", out}) <= 3);
        // the check dialog: untrusted until the user trusts the signer
        fillsign::CheckController cc(&w, out);
        cc.run(); cc.wait(); QTest::qWait(50);
        QCOMPARE(cc.sigs().size(), 1);
        QCOMPARE(cc.sigs()[0].toMap().value("status").toString(), QString("untrusted"));
        QVERIFY(cc.sigs()[0].toMap().value("canTrust").toBool());
        w.action("sign.check")->trigger();
        QVERIFY(seen.last().name == "app/AppCheckSigsDialog");
        answer([&](const QString&, const QVariantMap&) { return QVariantMap{{"button", int(QMessageBox::Ok)}, {"accepted", true}}; });   // confirm "Trust"
        cc.trust(0); cc.wait(); QTest::qWait(50);
        QCOMPARE(cc.sigs()[0].toMap().value("status").toString(), QString("valid"));
        QVERIFY(store.isTrusted(sigs[0].cert.fingerprint));
        cc.untrust(0); cc.wait(); QTest::qWait(50);
        QCOMPARE(cc.sigs()[0].toMap().value("status").toString(), QString("untrusted"));

        // replace mode: the original is kept as a backup and the same file is signed in place
        w.closeDocument(w.current(), false);
        auto* p2 = w.openFile(src);
        QVERIFY(p2);
        answer([&](const QString& n, const QVariantMap&) {
            if (n == "app/AppSignCertDialog")
                return accept({{"cert", certId}, {"position", 0}, {"page", 0}, {"field", ""}, {"reason", ""}, {"location", ""}, {"contact", ""}, {"picture", ""}, {"output", 1},
                               {"timestamp", false}, {"tsaUrl", ""}, {"revocation", false}, {"embed", false}, {"addCert", false}});
            return accept();
        });
        w.action("sign.cert")->trigger();
        QCOMPARE(pades::checkFile(src, {}).size(), 1);
        QVERIFY(QFileInfo::exists(QFileInfo(src).absolutePath() + "/cert-src-before-signing.pdf"));
        QVERIFY(pades::checkFile(QFileInfo(src).absolutePath() + "/cert-src-before-signing.pdf", {}).isEmpty());   // the backup is unsigned
        // the document is open again and signed
        QVERIFY(w.current() && w.current()->signedDoc());
        // a signed document signed a second time gets a second, independent signature
        w.action("sign.cert")->trigger();
        QCOMPARE(pades::checkFile(src, {}).size(), 2);
        for (auto* pg : w.pages()) w.closeDocument(pg, false);
        store.remove(certId);
        secrets::setMemoryOnly(false);
    }
    // Regression (found on a real desktop): with no certificate yet, "Add certificate…" did nothing because the dialog
    // refused to close while Sign was disabled. It must open the file chooser.
    void addCertificateWorksWithoutAnyCertificate_FR_SIG_01() {
        secrets::setMemoryOnly(true);
        {   // empty store
            sign::CertStore st(fillsign::db());
            for (const auto& c : st.certs()) st.remove(c.id);
        }
        MainWindow w; w.resize(900, 700); w.show();
        QVERIFY(QTest::qWaitForWindowExposed(w.window()));
        QVERIFY(w.openFile(tmp(testpdf::simple(1, 3), "addcert.pdf")));
        int fileAsks = 0; QString askedTitle;
        MainWindow::setFileHook([&](const QString&, const QString& title, const QString&) { ++fileAsks; askedTitle = title; return QStringList{}; });   // user cancels the chooser
        int round = 0;
        QTimer t;
        connect(&t, &QTimer::timeout, [&] {
            if (!fstest::vis(w, "sign-cert-add")) return;
            if (round++ == 0) fstest::click(w, "sign-cert-add");
            else fstest::click(w, "dialog-reject");
        });
        t.start(100);
        w.action("sign.cert")->trigger();
        t.stop();
        QCOMPARE(fileAsks, 1);
        QVERIFY2(askedTitle.contains("certificate", Qt::CaseInsensitive), qPrintable(askedTitle));
        secrets::setMemoryOnly(false);
    }
    void certificateSigningRefusals_FR_SIG_01() {
        secrets::setMemoryOnly(true);
        MainWindow w; w.resize(900, 700); w.show();
        const QString plain = tmp(testpdf::simple(1, 3), "enc-src.pdf");
        const QString enc = QDir::tempPath() + "/folio-sign-enc.pdf";
        QFile::remove(enc);
        if (QProcess::execute("qpdf", {"--encrypt", "", "owner", "256", "--print=none", "--", plain, enc}) > 3) QSKIP("qpdf is not available");
        auto* p = w.openFile(enc);
        QVERIFY(p);
        answer([&](const QString&, const QVariantMap&) { return QVariantMap{{"button", int(QMessageBox::Ok)}, {"accepted", true}}; });
        w.action("sign.cert")->trigger();
        QVERIFY(seen.last().name == "MessageDialog");
        QVERIFY2(seen.last().props.value("text").toString().contains("Protected"), qPrintable(seen.last().props.value("text").toString()));
        QVERIFY(!seen.last().props.value("text").toString().isEmpty());
        for (auto* pg : w.pages()) w.closeDocument(pg, false);
        secrets::setMemoryOnly(false);
    }

    void signedDocumentAsksBeforeSaving_FR_APP_11() {
        MainWindow w; w.resize(900, 700); w.show();
        const QString f = tmp(signedPdf(), "signed.pdf");
        auto* p = w.openFile(f);
        QVERIFY(p);
        QVERIFY(p->signedDoc());
        QVERIFY(!p->locked());
        p->doc()->rotatePages({0}, 90);
        QVERIFY(p->dirty());
        QStringList seen;
        answer([&](const QString& n, const QVariantMap& props) { seen << n; Q_UNUSED(props); return QVariantMap{{"button", int(QMessageBox::Cancel)}, {"accepted", false}}; });
        QVERIFY(!w.saveDocument(p, false));                      // Cancel: nothing written, still dirty
        QVERIFY(seen.contains("MessageDialog"));
        QVERIFY(p->dirty());
        answer([&](const QString&, const QVariantMap&) { return QVariantMap{{"button", int(QMessageBox::Discard)}, {"accepted", true}}; });   // Rewrite
        QVERIFY(w.saveDocument(p, false));
        QVERIFY(!p->dirty());
        w.closeDocument(p, false);
    }
    void protectedFileGatesCommandsAndModes_FR_SEC_07() {
        const QString plain = tmp(testpdf::simple(2, 3), "perm-src.pdf");
        const QString prot = QDir::tempPath() + "/folio-perm.pdf";
        QFile::remove(prot);
        if (QProcess::execute("qpdf", {"--encrypt", "", "owner", "256", "--print=none", "--extract=n", "--modify=none", "--annotate=n", "--", plain, prot}) > 3) QSKIP("qpdf is not available");
        MainWindow w; w.resize(900, 700); w.show();
        w.setMode(Mode::Edit);
        QCOMPARE(w.mode(), Mode::Edit);
        auto* p = w.openFile(prot);
        QVERIFY(p);
        QVERIFY(p->locked());
        QVERIFY(!p->editAllowed());
        QVERIFY2(p->lockText().contains("printing") && p->lockText().contains("copying"), qPrintable(p->lockText()));
        QCOMPARE(w.mode(), Mode::View);                         // opened view-only even though Edit was the last mode
        QVERIFY(w.action("file.print") && !w.action("file.print")->isEnabled());
        QVERIFY(!w.action("file.print")->property("tooltip").toString().isEmpty());
        QVERIFY(!w.action("edit.copy")->isEnabled());
        w.setMode(Mode::Annotate);
        QCOMPARE(w.mode(), Mode::View);                         // refused, with a toast
        QVERIFY(p->doc()->pageCount() == 2);                    // viewing is never blocked
        w.closeDocument(p, false);
        auto* q = w.openFile(plain);
        QVERIFY(q && !q->locked() && q->editAllowed());
        QVERIFY(w.action("file.print")->isEnabled());
        w.setMode(Mode::Annotate);
        QCOMPARE(w.mode(), Mode::Annotate);
        w.setMode(Mode::View);
        w.closeDocument(q, false);
        QFile::remove(prot);
    }
    void damagedFileOpensRepaired_FR_APP_13() {
        QByteArray b = rawPdf("", {}, "");
        const int x = b.indexOf("xref\n");
        b = b.left(x);                                          // no xref table, trailer or startxref: MuPDF has to rebuild it
        b += "trailer\n<< /Size 4 /Root 1 0 R >>\n";
        MainWindow w; w.resize(900, 700); w.show();
        auto* p = w.openFile(tmp(b, "damaged.pdf"));
        QVERIFY(p);
        QVERIFY(p->repaired());
        QCOMPARE(p->doc()->pageCount(), 1);
        auto* ok = w.openFile(tmp(testpdf::simple(1, 3), "fine.pdf"));
        QVERIFY(ok && !ok->repaired());
        for (auto* pg : QList<DocumentPage*>(w.pages())) w.closeDocument(pg, false);
    }

    // card 257: no toolbar button without a text label (spoken name) and a tooltip, in any mode, even when the bar shows icons only
    void everyToolbarButtonHasNameAndTooltip_card257() {
        MainWindow w; w.resize(1100, 800); w.show();
        auto* p = w.openFile(tmp(testpdf::simple(1, 2), "tb.pdf"));
        QVERIFY(p);
        QStringList bad;
        int checked = 0;
        std::function<void(ActionList*, const QString&)> audit = [&](ActionList* l, const QString& where) {
            for (int i = 0; i < l->rowCount(); ++i) {
                const QModelIndex ix = l->index(i, 0);
                const QString kind = l->data(ix, ActionList::KindRole).toString();
                if (kind != "action" && kind != "menu") continue;
                const QString text = l->data(ix, ActionList::TextRole).toString(), tip = l->data(ix, ActionList::TipRole).toString(), label = l->data(ix, ActionList::LabelRole).toString();
                ++checked;
                if (text.trimmed().isEmpty() && label.trimmed().isEmpty()) bad << where + " #" + QString::number(i) + ": no text";
                if (tip.trimmed().isEmpty() && l->data(ix, ActionList::IconRole).toString() != "" && label.trimmed().isEmpty()) bad << where + " #" + QString::number(i) + ": icon without tooltip";
            }
        };
        for (Mode m : {Mode::View, Mode::Organise, Mode::Annotate, Mode::FillSign, Mode::Edit, Mode::EditForm}) {
            w.setMode(m);
            if (ActionList* tb = w.toolbar(m)) audit(tb, QString("mode %1").arg(int(m)));
        }
        QVERIFY(checked > 30);
        QVERIFY2(bad.isEmpty(), qPrintable(bad.join("\n")));
        w.closeDocument(p, false);
    }
    // ---------------------------------------------------------------- viewer parity (0.3.2)
    void reloadWhenFileChangesOnDisk_FR_APP_08() {
        MainWindow w; w.resize(900, 700); w.show();
        const QString f = tmp(testpdf::simple(2, 5), "watch.pdf");
        auto* p = w.openFile(f);
        QVERIFY(p);
        QCOMPARE(p->doc()->pageCount(), 2);
        int asked = 0;
        answer([&](const QString& n, const QVariantMap&) { if (n == "MessageDialog") ++asked; return QVariantMap{{"button", int(QMessageBox::Ok)}, {"accepted", true}}; });
        QTest::qWait(1100);                                      // the file stamp must differ from the one recorded at open
        { QFile out(f); QVERIFY(out.open(QIODevice::WriteOnly)); out.write(testpdf::simple(4, 5)); }
        QTRY_COMPARE_WITH_TIMEOUT(asked, 1, 6000);
        QTRY_COMPARE_WITH_TIMEOUT(w.current() ? w.current()->doc()->pageCount() : 0, 4, 6000);
        // our own save does not ask again
        w.current()->doc()->deletePages({0});
        QVERIFY(w.saveDocument(w.current(), false));
        QTest::qWait(1500);
        QCOMPARE(asked, 1);
        w.closeDocument(w.current(), false);
    }
    void historyListJumpsToAnyState_FR_APP_05() {
        MainWindow w; w.resize(900, 700); w.show();
        auto* p = w.openFile(tmp(testpdf::simple(5, 5), "hist.pdf"));
        QVERIFY(p);
        p->doc()->deletePages({0});
        p->doc()->deletePages({0});
        p->doc()->deletePages({0});
        QCOMPARE(p->doc()->pageCount(), 2);
        QCOMPARE(p->doc()->history().size(), 3);
        QVariantMap seenProps;
        answer([&](const QString& n, const QVariantMap& props) { if (n == "app/AppHistoryDialog") seenProps = props; return QVariantMap{{"accepted", true}, {"target", 1}}; });
        w.action("edit.history")->trigger();
        QCOMPARE(seenProps.value("position").toInt(), 3);
        QCOMPARE(seenProps.value("steps").toStringList().size(), 3);
        QCOMPARE(p->doc()->pageCount(), 4);                      // back to the state after the first step
        QCOMPARE(p->doc()->historyPosition(), 1);
        answer([&](const QString&, const QVariantMap&) { return QVariantMap{{"accepted", true}, {"target", 3}}; });
        w.action("edit.history")->trigger();
        QCOMPARE(p->doc()->pageCount(), 2);                      // redone to the end
        w.closeDocument(p, false);
    }
    void tabsMoveWithTheKeyboard_card191() {
        MainWindow w; w.resize(900, 700); w.show();
        auto* a = w.openFile(tmp(testpdf::simple(1, 1), "ta.pdf"));
        auto* b = w.openFile(tmp(testpdf::simple(1, 2), "tb.pdf"));
        auto* c = w.openFile(tmp(testpdf::simple(1, 3), "tc.pdf"));
        QCOMPARE(w.pages(), (QList<DocumentPage*>{a, b, c}));
        w.setCurrentIndex(3);                                    // c
        w.action("tab.moveleft")->trigger();
        QCOMPARE(w.pages(), (QList<DocumentPage*>{a, c, b}));
        QCOMPARE(w.current(), c);
        w.action("tab.moveleft")->trigger(); w.action("tab.moveleft")->trigger();   // the second is a no-op at the left end
        QCOMPARE(w.pages(), (QList<DocumentPage*>{c, a, b}));
        w.action("tab.moveright")->trigger();
        QCOMPARE(w.pages(), (QList<DocumentPage*>{a, c, b}));
        for (auto* p : QList<DocumentPage*>(w.pages())) w.closeDocument(p, false);
    }

    // ---------------------------------------------------------------- optimise
    void compressDialogAndRun_FR_OPT_01() {
        MainWindow w; w.resize(1000, 700); w.show();
        auto* d0 = testpdf::open(testpdf::simple(1, 2));
        d0->edit("img", [&] { edit::placeImage(*d0, 0, editfx::jpeg(900, 900), QRectF(50, 100, 400, 400)); });
        const QString p = editfx::tmpPath("big.pdf"); QVERIFY(editfx::saveTo(d0, p)); delete d0;
        auto* pg = w.openFile(p, true); QVERIFY(pg);
        // the controller estimates asynchronously
        QString e;
        const QByteArray bytes = pg->doc()->toBytes({}, &e);
        {
            opt::CompressController c(bytes, false, true);
            QCOMPARE(c.preset(), 1);
            QTRY_VERIFY_WITH_TIMEOUT(!c.estimating(), 20000);
            QVERIFY2(c.estimate().contains("%") || c.estimate().contains("no reduction"), qPrintable(c.estimate()));
            c.setPreset(2); QCOMPARE(c.colour(), 96);
            c.setColour(120); QCOMPARE(c.preset(), 3);          // editing a value switches to Custom
            QTRY_VERIFY_WITH_TIMEOUT(!c.estimating(), 20000);
        }
        // Cancel in the dialog: nothing written
        answer([](const QString&, const QVariantMap&) { return cancel(); });
        w.action("opt.compress")->trigger();
        QCOMPARE(seen.value(0).name, QString("app/AppCompressDialog"));
        // Save a copy
        const QString out = editfx::tmpPath("big-small.pdf"); QFile::remove(out);
        answerFiles(out);
        answer([](const QString&, const QVariantMap&) { return accept({{"mode", "copy"}}); });
        w.action("opt.compress")->trigger();
        QVERIFY(QFileInfo(out).size() > 0);
        QVERIFY(QFileInfo(out).size() < QFileInfo(p).size());
        QVERIFY(editfx::qpdfOk(out));
        QVERIFY(editfx::text(out).contains("Page 1"));
        w.closeDocument(pg, false);
    }
    void tableDialog_FR_OPT_12() {
        MainWindow w; w.resize(1000, 700); w.show();
        auto* pg = w.addDocument(testpdf::open(testpdf::build({testpdf::PageSpec{}})));
        const QStringList h = {"Item", "Qty", "Price"};
        const QList<QStringList> rows = {{"Apple", "3", "1,20"}, {"Pear", "12", "0.80"}, {"Fig", "7", "2.05"}};
        double xs[3] = {80, 220, 330};
        for (int c = 0; c < 3; ++c) edit::addTextContent(*pg->doc(), 0, QPointF(xs[c], 150), h[c], {}, 12, Qt::black);
        for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) edit::addTextContent(*pg->doc(), 0, QPointF(xs[c], 150 + (r + 1) * 24), rows[r][c], {}, 12, Qt::black);
        opt::Rows got;
        answer([&](const QString&, const QVariantMap&) { return accept(); });
        opt::showTables(w, 0, QRectF());
        QCOMPARE(seen.value(0).name, QString("app/AppTablesDialog"));
        // the grid controller edits
        auto r = opt::extractTable(*pg->doc(), 0, QRectF());
        QVERIFY(r);
        opt::TableController c(&w, r->rows, r->ruled);
        QCOMPARE(c.rowCount(), 4); QCOMPARE(c.columnCount(), 3);
        QCOMPARE(c.data(c.index(1, 0), Qt::DisplayRole).toString(), QString("Apple"));
        c.setCell(1, 0, "Plum");
        QCOMPARE(c.data(c.index(1, 0), Qt::DisplayRole).toString(), QString("Plum"));
        c.setCurrent(0, 1); c.deleteRow();
        QCOMPARE(c.rowCount(), 3);
        c.setCurrent(0, 2); c.deleteColumn();
        QCOMPARE(c.columnCount(), 2);
        c.setCurrent(0, 0); c.mergeColumns();
        QCOMPARE(c.columnCount(), 1);
        c.splitColumn();
        c.copyTsv();
        QVERIFY(QApplication::clipboard()->text().contains("Plum"));
        const QString csv = editfx::tmpPath("table.csv"); QFile::remove(csv);
        answerFiles(csv);
        c.saveCsv();
        QVERIFY(QFileInfo(csv).size() > 0);
        w.closeDocument(pg, false);
    }
    void ocrScannedPage_FR_OCR() {
        if (!opt::ocrAvailable()) QSKIP("tesseract not available");
        QImage im(1650, 600, QImage::Format_RGB32); im.fill(Qt::white);
        { QPainter p(&im); p.setPen(Qt::black); QFont f("DejaVu Sans"); f.setPixelSize(110); p.setFont(f); p.drawText(40, 200, "Invoice number 4711"); p.drawText(40, 400, "Thank you very much"); }
        QByteArray png; { QBuffer b(&png); b.open(QIODevice::WriteOnly); im.save(&b, "PNG"); }
        std::unique_ptr<PdfDoc> d0(testpdf::open(testpdf::build({testpdf::PageSpec{}})));
        d0->edit("scan", [&] { edit::placeImage(*d0, 0, png, QRectF(0, 100, 595, 216)); });
        const QString path = editfx::tmpPath("scan.pdf"); QString e; QVERIFY(d0->save(path, {}, &e));
        MainWindow w; w.resize(1000, 700); w.show();
        auto* pg = w.openFile(path, true);
        QVERIFY(pg && edit::looksScanned(*pg->doc(), 0));
        auto* banner = pg->findChild<fillsign::GuideController*>("fill-guide");      // the one banner (card 343): other modes offer "Read text (OCR)"
        QVERIFY(banner);
        QTRY_VERIFY_WITH_TIMEOUT(banner->shown(), 3000);
        QCOMPARE(banner->kind(), QString("scan"));
        QCOMPARE(banner->actionText(), QString("Read text (OCR)"));
        banner->dismiss(); QVERIFY(!banner->shown());
        const QImage orig = pg->doc()->render(0, RenderOptions{1.0});
        const int steps = pg->doc()->historyPosition();
        QVERIFY(opt::runOcr(w, pg, {0}, {"eng"}, 300));
        QCOMPARE(pg->doc()->historyPosition(), steps + 1);
        QString out = editfx::tmpPath("scan-ocr.pdf"); QVERIFY(editfx::saveTo(pg->doc(), out));
        const QString txt = editfx::text(out);
        QVERIFY2(txt.contains("Invoice") && txt.contains("4711") && txt.contains("Thank you"), qPrintable(txt));
        auto diffPx = [](const QImage& a, const QImage& b) { if (a.size() != b.size()) return qint64(-1); qint64 d = 0; for (int y = 0; y < a.height(); ++y) for (int x = 0; x < a.width(); ++x) d += a.pixel(x, y) != b.pixel(x, y); return d; };
        QCOMPARE(diffPx(pg->doc()->render(0, RenderOptions{1.0}), orig), qint64(0));      // the text layer is invisible
        pg->doc()->undo();
        QCOMPARE(diffPx(pg->doc()->render(0, RenderOptions{1.0}), orig), qint64(0));
        // via the dialog
        answer([](const QString&, const QVariantMap&) { return accept({{"langs", QStringList{"eng"}}, {"scope", 0}, {"dpi", 300}}); });
        w.action("ocr.run")->trigger();
        QCOMPARE(seen.value(0).name, QString("app/AppOcrDialog"));
        QVERIFY(!seen.value(0).props.value("languages").toList().isEmpty());
        QCOMPARE(pg->doc()->historyPosition(), steps + 1);
        w.closeDocument(pg, false);
    }

    // ---------------------------------------------------------------- security
    void metadataAndHidden_FR_SEC_04() {
        MainWindow w; w.resize(1000, 700); w.show();
        auto* pg = w.addDocument(testpdf::open(testpdf::simple(1, 2)));
        answer([](const QString&, const QVariantMap&) { return accept({{"docTitle", "My Title"}, {"author", "Jane"}, {"subject", ""}, {"keywords", ""}, {"creator", ""}, {"producer", ""}}); });
        w.action("sec.metadata")->trigger();
        QCOMPARE(seen.value(0).name, QString("app/AppMetadataDialog"));
        QCOMPARE(sec::readMetadata(*pg->doc()).title, QString("My Title"));
        QCOMPARE(sec::readMetadata(*pg->doc()).author, QString("Jane"));
        QVERIFY(sec::scanHidden(*pg->doc()).info);
        answer([](const QString& n, const QVariantMap& p) { return accept({{"flags", sec::AllHidden}, {"any", p.value("any")}}); });
        w.action("sec.hidden")->trigger();
        QVERIFY(seen.value(0).props.value("any").toBool());
        QVERIFY(!seen.value(0).props.value("items").toList().isEmpty());
        QVERIFY(!sec::scanHidden(*pg->doc()).info);
        // remove all metadata asks first
        pg->doc()->undo();
        answer([](const QString&, const QVariantMap&) { return QVariantMap{{"accepted", true}, {"button", int(QMessageBox::Ok)}}; });
        w.action("sec.removemetadata")->trigger();
        QVERIFY(!sec::scanHidden(*pg->doc()).info);
        w.closeDocument(pg, false);
    }
    void passwordCopies_FR_SEC_01() {
        MainWindow w; w.resize(1000, 700); w.show();
        auto* pg = w.openFile(tmp(testpdf::simple(2, 3), "pw-src.pdf"));
        const QString out = editfx::tmpPath("pw-protected.pdf"); QFile::remove(out);
        answerFiles(out);
        answer([](const QString&, const QVariantMap&) { return accept({{"user", "s3cret"}, {"owner", "own"}}); });
        w.action("sec.password")->trigger();
        QCOMPARE(seen.value(0).name, QString("app/AppPasswordDialog"));
        QProcess q; q.start("qpdf", {"--check", "--password=s3cret", out}); QVERIFY(q.waitForFinished(20000)); QCOMPARE(q.exitCode(), 0);
        QProcess q2; q2.start("qpdf", {"--check", out}); QVERIFY(q2.waitForFinished(20000)); QVERIFY(q2.exitCode() != 0);
        // an empty password writes nothing
        QFile::remove(out);
        answer([](const QString&, const QVariantMap&) { return accept({{"user", ""}}); });
        w.action("sec.password")->trigger();
        QVERIFY(!QFileInfo::exists(out));
        // unprotected copy of the encrypted file
        w.closeDocument(pg, false);
        const QString plain = editfx::tmpPath("pw-plain.pdf"); QFile::remove(plain);
        answerFiles(plain);
        answer([](const QString&, const QVariantMap&) { return QVariantMap{{"accepted", true}, {"button", int(QMessageBox::Ok)}}; });
        pg = w.openFile(tmp(testpdf::simple(1, 1), "pw-plain-src.pdf"));
        w.action("sec.removepassword")->trigger();
        QVERIFY(editfx::qpdfOk(plain));
        w.closeDocument(pg, false);
    }
    void redactionApply_FR_SEC_03() {
        MainWindow w; w.resize(1000, 700); w.show();
        auto* pg = w.addDocument(testpdf::open(testpdf::simple(1, 4)));
        // nothing marked: an information message, no dialog of ours
        answer([](const QString&, const QVariantMap&) { return QVariantMap{{"accepted", true}, {"button", int(QMessageBox::Ok)}}; });
        w.action("sec.applyredactions")->trigger();
        QCOMPARE(seen.value(0).name, QString("MessageDialog"));
        sec::addRedactMark(*pg->doc(), 0, QRectF(0, 0, 600, 100));
        answer([](const QString&, const QVariantMap&) { return accept({{"method", 0}, {"dpi", 100}, {"scrub", true}}); });
        w.action("sec.applyredactions")->trigger();
        QCOMPARE(seen.value(0).name, QString("app/AppRedactDialog"));
        QCOMPARE(seen.value(0).props.value("marks").toInt(), 1);
        QVERIFY(sec::redactMarks(*pg->doc(), 0).isEmpty());
        const QString out = editfx::tmpPath("redacted.pdf"); QVERIFY(editfx::saveTo(pg->doc(), out));
        QVERIFY(editfx::qpdfOk(out));
        QVERIFY2(!editfx::text(out).contains("Page 1 of 1"), "covered text is really removed");
        w.closeDocument(pg, false);
    }
};
QTEST_MAIN(TestAppGui)
#include "test_app_gui.moc"

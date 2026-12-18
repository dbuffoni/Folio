// Profiles editor and local Auto-fill panel through the real Qt Quick MainWindow (offscreen).
#include "features/fill_ctl.h"
#include "fill_fixtures.h"
#include "fillsign_ui.h"
#include "testpdf.h"
#include "ui/qmlregister.h"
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
        QVERIFY(fstest::click(*x.w, "autofill-apply"));
        QCOMPARE(x.p->doc()->historyPosition(), steps + 1);                      // Apply selected = one undo step
        x.c->form->refreshNow();
        QString v;
        for (auto& f : x.c->form->allFields()) if (f.name == "name") v = f.value;
        QCOMPARE(v, QString("Ada L"));
        x.p->doc()->undo(); x.c->form->refreshNow();
        for (auto& f : x.c->form->allFields()) if (f.name == "name") QCOMPARE(f.value, QString());
        // unticked rows are not applied
        QVERIFY(fstest::click(*x.w, "autofill-scan"));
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
        QVERIFY(fstest::click(*x.w, "autofill-apply"));
        QCOMPARE(x.p->doc()->historyPosition(), steps + 1);
        auto items = fill::coverTexts(*x.p->doc(), 0);
        QVERIFY(items.size() >= 2);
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
    void noProfileShowsHint_FR_FRM_10() {
        resetProfiles();
        auto x = open(fillfx::formPdf(), "prof5.pdf");
        x.w->action("profile.autofill")->trigger();
        QTRY_VERIFY(fstest::vis(*x.w, "autofill-status"));
        QVERIFY(fstest::vis(*x.w, "autofill-status")->property("text").toString().contains("profile", Qt::CaseInsensitive));
        QVERIFY(!fstest::vis(*x.w, "autofill-apply")->property("enabled").toBool());
    }
};
QTEST_MAIN(TestProfileUi)
#include "test_profile_ui.moc"

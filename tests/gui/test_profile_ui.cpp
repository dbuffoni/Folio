// Profiles editor and local Auto-fill panel through the real MainWindow (offscreen).
#include "features/fill_ctl.h"
#include "fill_fixtures.h"
#include "testpdf.h"
#include <QAbstractButton>
#include <QCompleter>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QProcess>
#include <QPushButton>
#include <QTableWidget>
#include <QtTest>
using namespace folio;
using namespace folio::fillsign;

class TestProfileUi : public QObject {
    Q_OBJECT
    struct Ctx { std::unique_ptr<MainWindow> w; DocumentPage* p; FillController* c; DocView* v; };
    Ctx open(const QByteArray& pdf, const QString& name) {
        Ctx x; x.w = std::make_unique<MainWindow>(); x.w->resize(1300, 900); x.w->show();
        x.p = x.w->openFile(testpdf::writeTemp(pdf, name));
        x.c = controller(x.p); x.v = x.p->view();
        x.w->setMode(Mode::FillSign);
        x.v->setFitMode(DocView::FitMode::Width);
        QTest::qWait(150);
        x.c->form->refreshNow();
        return x;
    }
    struct Dialogs {
        QTimer t; std::function<void(QWidget*)> h;
        explicit Dialogs(std::function<void(QWidget*)> fn) : h(std::move(fn)) {
            QObject::connect(&t, &QTimer::timeout, [this] { if (QWidget* m = QApplication::activeModalWidget()) { QPointer<QWidget> pm(m); QMetaObject::invokeMethod(&t, [this, pm] { if (pm) h(pm); }, Qt::QueuedConnection); } });
            t.start(15);
        }
    };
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
    void initTestCase() { qputenv("FOLIO_DATA_DIR", QDir::tempPath().toUtf8() + "/folio-profile-test"); QDir(QDir::tempPath() + "/folio-profile-test").removeRecursively(); }

    void profileEditorCreatesEditsValidates_FR_FRM_20() {
        resetProfiles();
        auto x = open(testpdf::simple(1, 3), "prof1.pdf");
        QVERIFY(x.w->action("profile.edit"));
        int stage = 0;
        Dialogs d([&](QWidget* m) {
            if (auto* in = qobject_cast<QInputDialog*>(m)) { in->setTextValue("Pet name"); in->accept(); }
            else if (m->objectName() == "profile-new-dialog") {
                m->findChild<QLineEdit*>("profile-new-name")->setText("Home");
                static_cast<QDialog*>(m)->accept();
            } else if (m->objectName() == "profiles-dialog" && stage == 0) {
                stage = 1;
                QVERIFY(m->findChild<QListWidget*>("profile-list")->count() == 0);
                m->findChild<QPushButton*>("profile-new")->click();
                auto* list = m->findChild<QListWidget*>("profile-list");
                QCOMPARE(list->count(), 1);
                QVERIFY(list->item(0)->text().contains("default"));         // first profile becomes the default
                auto* table = m->findChild<QTableWidget*>("profile-fields");
                QVERIFY(table->rowCount() >= 10);                          // identity + address + contacts presets
                int emailRow = -1;
                for (int r = 0; r < table->rowCount(); ++r) if (table->item(r, 0)->text() == "Email") emailRow = r;
                QVERIFY(emailRow >= 0);
                table->item(emailRow, 1)->setText("not an email");         // rejected, message shown
                QVERIFY(!m->findChild<QLabel*>("profile-message")->text().isEmpty());
                QCOMPARE(defaultProfile()->value("email"), QString());
                table->item(emailRow, 1)->setText("me@example.org");
                QVERIFY(m->findChild<QLabel*>("profile-message")->text().isEmpty());
                QCOMPARE(defaultProfile()->value("email"), QString("me@example.org"));
                // add and reorder a field
                int rows = table->rowCount();
                m->findChild<QPushButton*>("profile-add-field")->click();
                QCOMPARE(table->rowCount(), rows + 1);
                table->setCurrentCell(rows, 1);
                m->findChild<QPushButton*>("profile-field-up")->click();
                QCOMPARE(table->item(rows - 1, 0)->text(), QString("Pet name"));
                static_cast<QDialog*>(m)->accept();
            }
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
        auto* panel = x.p->findChild<QWidget*>("autofill-panel");
        QVERIFY(panel);
        QCOMPARE(x.p->activeInspector(), QString("fill-autofill"));
        auto* table = panel->findChild<QTableWidget*>("autofill-table");
        QVERIFY(table);
        QVERIFY2(table->rowCount() >= 1, "at least the name field matches");
        QString row0 = table->item(0, 1)->text() + "|" + table->item(0, 2)->text() + "|" + table->item(0, 3)->text();
        QVERIFY2(table->item(0, 2)->text().startsWith("Ada"), qPrintable(row0));
        QVERIFY(table->item(0, 3)->text().contains("%"));                       // confidence shown
        QCOMPARE(table->item(0, 0)->checkState(), Qt::Checked);
        auto* status = panel->findChild<QLabel*>("autofill-status");
        QVERIFY(status && !status->text().isEmpty());
        int steps = x.p->doc()->historyPosition();
        // untick one row, edit another proposed value
        table->item(0, 2)->setText("Ada L");
        panel->findChild<QPushButton*>("autofill-apply")->click();
        QCOMPARE(x.p->doc()->historyPosition(), steps + 1);                      // Apply selected = one undo step
        x.c->form->refreshNow();
        QString v;
        for (auto& f : x.c->form->allFields()) if (f.name == "name") v = f.value;
        QCOMPARE(v, QString("Ada L"));
        x.p->doc()->undo(); x.c->form->refreshNow();
        for (auto& f : x.c->form->allFields()) if (f.name == "name") QCOMPARE(f.value, QString());
        // unticked rows are not applied
        panel->findChild<QPushButton*>("autofill-scan")->click();
        for (int r = 0; r < table->rowCount(); ++r) table->item(r, 0)->setCheckState(Qt::Unchecked);
        steps = x.p->doc()->historyPosition();
        panel->findChild<QPushButton*>("autofill-apply")->click();
        QCOMPARE(x.p->doc()->historyPosition(), steps);                         // nothing ticked: no new step
    }
    void autofillFlatFormCoverTexts_FR_FRM_10_06() {
        resetProfiles(); makeProfile();
        auto x = open(fillfx::flatFormPdf(), "prof3.pdf");
        x.w->action("profile.autofill")->trigger();
        auto* panel = x.p->findChild<QWidget*>("autofill-panel");
        auto* table = panel->findChild<QTableWidget*>("autofill-table");
        QVERIFY(table->rowCount() >= 2);
        QStringList fields; for (int r = 0; r < table->rowCount(); ++r) fields << table->item(r, 1)->text() + "=" + table->item(r, 2)->text();
        QVERIFY2(fields.join(";").contains("Lovelace"), qPrintable(fields.join(";")));
        int steps = x.p->doc()->historyPosition();
        panel->findChild<QPushButton*>("autofill-apply")->click();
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
        QString id; for (auto& f : x.c->form->allFields()) if (f.name == "notes") id = QString::number(f.id);
        fill::FormField nf; for (auto& f : x.c->form->allFields()) if (f.name == "name") nf = f;
        QTest::mouseClick(x.v->viewport(), Qt::LeftButton, {}, x.v->toViewport(nf.page, nf.rect.center()).toPoint());
        QLineEdit* ed = nullptr;
        for (auto* e : x.v->viewport()->findChildren<QLineEdit*>()) if (e->isVisible()) ed = e;
        QVERIFY(ed);
        QVERIFY(ed->completer());                                             // suggestion from the default profile
        QVector<double> t;
        for (int i = 0; i < 9; ++i) { QElapsedTimer tm; tm.start(); QTest::keyClick(ed, char('a' + i)); QCoreApplication::processEvents(); t << tm.nsecsElapsed() / 1e6; }
        QVERIFY2(p95(t) < 16.0, qPrintable(QString::number(p95(t))));
        x.c->form->closeEditor(false);
    }
    void noProfileShowsHint_FR_FRM_10() {
        resetProfiles();
        auto x = open(fillfx::formPdf(), "prof5.pdf");
        x.w->action("profile.autofill")->trigger();
        auto* panel = x.p->findChild<QWidget*>("autofill-panel");
        QVERIFY(panel->findChild<QLabel*>("autofill-status")->text().contains("profile", Qt::CaseInsensitive));
        QVERIFY(!panel->findChild<QPushButton*>("autofill-apply")->isEnabled());
    }
};
QTEST_MAIN(TestProfileUi)
#include "test_profile_ui.moc"

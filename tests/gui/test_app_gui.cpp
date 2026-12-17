// GUI tests for the app extras: palette, settings, properties, print, recovery, help (FR-APP-06/09/10/17, FR-VIEW-09/11).
#include "features/app_help.h"
#include "features/app_palette.h"
#include "features/app_prefs.h"
#include "features/app_recovery.h"
#include "features/app_settings.h"
#include "features/view_print.h"
#include "features/view_props.h"
#include "testpdf.h"
#include "ui/mainwindow.h"
#include "ui/settings.h"
#include "view_fixtures.h"
#include <QComboBox>
#include <QLineEdit>
#include <QPrinter>
#include <QProcess>
#include <QPushButton>
#include <QSpinBox>
#include <QStyle>
#include <QTreeWidget>
#include <QtTest>
using namespace folio;

class TestAppGui : public QObject {
    Q_OBJECT
    static QString tmp(const QByteArray& b, const QString& n) { return testpdf::writeTemp(b, n); }
private slots:
    void init() {
        for (const char* k : {"view", "theme", "author", "units", "recovery", "tutorial", "palette"}) settings::store().remove(k);
        settings::store().sync();
    }

    void commandPalette_FR_APP_09() {
        MainWindow w; w.resize(1000, 700); w.show();
        auto* p = w.openFile(tmp(viewfx::linked(), "pal.pdf"));
        QVERIFY(p);
        QVERIFY(w.action("view.palette"));
        QCOMPARE(w.action("view.palette")->shortcut(), QKeySequence(Qt::CTRL | Qt::Key_K));
        auto* palp = new CommandPalette(&w);     // deletes itself on close
        QPointer<CommandPalette> keep(palp);
        CommandPalette& pal = *palp;
        pal.show();
        QVERIFY(pal.visibleIds().size() > 10);
        pal.setQuery("prnt");                                   // fuzzy: p-r-n-t matches "Print"
        QVERIFY(pal.visibleIds().contains("file.print"));
        pal.setQuery("zzzzqq");
        QVERIFY(pal.visibleIds().isEmpty());
        pal.setQuery("find");
        QVERIFY(!pal.visibleIds().isEmpty());
        QVERIFY(pal.visibleIds().first().contains("find"));
        pal.setQuery("keyboard shortcuts");
        QCOMPARE(pal.visibleIds().first(), QString("help.shortcuts"));
        // the highlighted command runs when Enter is pressed
        pal.setQuery("sepia");
        QCOMPARE(pal.currentId(), QString("view.reading.sepia"));
        QTest::keyClick(pal.input(), Qt::Key_Return);
        QTRY_COMPARE(p->view()->readingTone(), 1);
        w.closeDocument(p, false);
    }

    void settingsApplyLive_FR_APP_10() {
        MainWindow w; w.resize(800, 600); w.show();
        SettingsDialog d(&w);
        QCOMPARE(d.theme->currentData().toString(), QString("system"));
        QVERIFY(!prefs::author().isEmpty());                    // defaults to the OS user
        d.theme->setCurrentIndex(d.theme->findData("dark")); emit d.theme->activated(d.theme->currentIndex());
        QCOMPARE(prefs::theme(), prefs::Theme::Dark);
        QVERIFY(!qApp->styleSheet().isEmpty());                // Folio look: Fusion metrics + palette-derived style sheet
        QVERIFY(qApp->palette().color(QPalette::Window).lightness() < 100);
        d.theme->setCurrentIndex(d.theme->findData("light")); emit d.theme->activated(d.theme->currentIndex());
        QVERIFY(qApp->palette().color(QPalette::Window).lightness() > 180);
        d.theme->setCurrentIndex(d.theme->findData("system")); emit d.theme->activated(d.theme->currentIndex());
        QCOMPARE(prefs::theme(), prefs::Theme::System);
        d.units->setCurrentIndex(d.units->findData("in")); emit d.units->activated(d.units->currentIndex());
        QCOMPARE(prefs::units(), QString("in"));
        d.zoom->setCurrentIndex(d.zoom->findData("page")); emit d.zoom->activated(d.zoom->currentIndex());
        QCOMPARE(prefs::defaultZoom(), QString("page"));
        d.author->setText("Ada Lovelace"); emit d.author->editingFinished();
        QCOMPARE(prefs::author(), QString("Ada Lovelace"));
        d.recovery->setValue(45);
        QCOMPARE(prefs::recoveryInterval(), 45);
        // a document opened now uses the default zoom (fit page)
        auto* p = w.openFile(tmp(testpdf::simple(3, 5), "defzoom.pdf"));
        QCOMPARE(p->view()->fitMode(), DocView::FitMode::Page);
        w.closeDocument(p, false);
        // reset
        prefs::resetToDefaults(); d.reload();
        QCOMPARE(prefs::units(), QString("mm"));
        QCOMPARE(prefs::recoveryInterval(), 30);
        QCOMPARE(d.theme->currentData().toString(), QString("system"));
    }

    void propertiesDialog_FR_VIEW_11() {
        MainWindow w; w.resize(1000, 700); w.show();
        auto* p = w.openFile(tmp(viewfx::linked(), "props.pdf"));
        QVERIFY(p);
        PropertiesDialog d(p);
        QTRY_VERIFY_WITH_TIMEOUT(d.ready(), 8000);
        QCOMPARE(d.value("pages"), QString::number(p->doc()->pageCount()));
        QVERIFY(!d.value("size").isEmpty());
        QVERIFY(!d.value("version").isEmpty());
        QVERIFY(!d.value("filesize").isEmpty());
        QVERIFY(d.fontTree()->topLevelItemCount() >= 1);
        QVERIFY(w.action("file.properties"));
        w.closeDocument(p, false);
    }

    void printToPdf_FR_VIEW_09() {
        const QString src = tmp(testpdf::simple(4, 3), "print-src.pdf");
        PdfDoc* d = PdfDoc::open(src, QString(), nullptr);
        QVERIFY(d);
        const QString out = QDir::temp().filePath("folio-print-out.pdf");
        QFile::remove(out);
        auto* printer = new QPrinter(QPrinter::HighResolution);
        printer->setOutputFormat(QPrinter::PdfFormat);
        printer->setOutputFileName(out);
        printer->setFromTo(2, 3);
        printer->setPrintRange(QPrinter::PageRange);
        const QList<int> pages = print::pagesFor(*printer, 4);
        QCOMPARE(pages, (QList<int>{1, 2}));
        print::Request req; req.pages = pages; req.maxDpi = 150;
        auto* job = new print::Job(d, printer, req);
        bool ok = false, done = false; int lastDone = 0;
        QObject::connect(job, &print::Job::progress, [&](int n, int) { lastDone = n; });
        QObject::connect(job, &print::Job::finished, [&](bool o, const QString&) { ok = o; done = true; });
        QElapsedTimer t; t.start();
        job->start();
        QVERIFY2(t.elapsed() < 100, "starting a print job must not block the GUI thread");
        QTRY_VERIFY_WITH_TIMEOUT(done, 30000);
        QVERIFY(ok);
        QCOMPARE(lastDone, 2);
        delete job;
        QVERIFY(QFileInfo(out).size() > 500);
        QProcess q; q.start("qpdf", {"--check", out}); QVERIFY(q.waitForFinished(20000));
        QCOMPARE(q.exitCode(), 0);
        QProcess pt; pt.start("pdfinfo", {out}); QVERIFY(pt.waitForFinished(20000));
        QVERIFY2(pt.readAllStandardOutput().contains("Pages:           2"), "two pages printed");
        // cancel before start prints nothing and reports failure
        auto* pr2 = new QPrinter(QPrinter::HighResolution);
        pr2->setOutputFormat(QPrinter::PdfFormat); pr2->setOutputFileName(QDir::temp().filePath("folio-print-cancel.pdf"));
        std::atomic<bool> cancel{true};
        print::Request r2; r2.pages = {0, 1};
        QVERIFY(!print::printPages(*d, *pr2, r2, cancel));
        delete pr2; delete d;
        QVERIFY(w_actionRegistered());
    }

    void recoverySnapshotAndRestore_FR_APP_06() {
        const QString dir = recoveryui::dir();
        QDir(dir).removeRecursively();
        QString id;
        {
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
            id = l[0].id;
            QVERIFY(!recovery::read(l[0]).isEmpty());
            QProcess q; q.start("qpdf", {"--check", l[0].file}); QVERIFY(q.waitForFinished(20000)); QCOMPARE(q.exitCode(), 0);
            // simulate a crash: keep the snapshot, then restore it in a new window
            MainWindow w2; w2.resize(900, 600); w2.show();
            auto* r = recoveryui::restore(w2, l[0]);
            QVERIFY(r);
            QCOMPARE(r->doc()->pageCount(), 2);
            QVERIFY(r->doc()->isDirty());
            recoveryui::waitIdle();
            QVERIFY(recovery::list(dir).size() >= 1);           // the restored state is protected again
            // clean close deletes the snapshot
            w2.closeDocument(r, false);
            w.closeDocument(p, false);
            recoveryui::waitIdle();
            QCOMPARE(recovery::list(dir).size(), 0);
        }
    }

    void tutorialAndAbout_FR_APP_17() {
        QVERIFY(!tutorialDone());
        {
            TutorialDialog t;
            QCOMPARE(t.slide(), 0);
            QVERIFY(!t.back->isEnabled());
            for (int i = 1; i < TutorialDialog::kSlides; ++i) { t.next->click(); QCOMPARE(t.slide(), i); QVERIFY(!t.title().isEmpty()); }
            QVERIFY(!t.skip->isVisibleTo(&t));
            t.back->click();
            QCOMPARE(t.slide(), TutorialDialog::kSlides - 2);
            t.show();
            t.skip->click();
            QVERIFY(!t.isVisible());
        }
        QVERIFY(tutorialDone());
        const QString about = aboutText();
        for (const char* s : {"GPL-3.0-or-later", "MuPDF", "AGPL", "Qt", "LGPL"}) QVERIFY2(about.contains(s), s);
        MainWindow w; w.resize(900, 600); w.show();
        for (const char* id : {"help.tutorial", "help.about", "help.shortcuts"}) QVERIFY(w.action(id));
        ShortcutsDialog sd(&w);
        QVERIFY(sd.rowCount() > 5);
    }
private:
    bool w_actionRegistered() { MainWindow w; return w.action("file.print") && w.action("file.print")->shortcut() == QKeySequence(QKeySequence::Print); }
};
QTEST_MAIN(TestAppGui)
#include "test_app_gui.moc"

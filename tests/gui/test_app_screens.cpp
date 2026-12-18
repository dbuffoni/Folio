// Visual check of the app-area screens: every dialog (help, settings, recovery, optimise, tables, OCR, security), the command
// palette and the Home thumbnails at the four reference sizes, light and dark. `FOLIO_SHOTS_DIR=/tmp/shots-app build/test_app_screens`.
#include "core/edit_content.h"
#include "core/edit_text.h"
#include "edit_fixtures.h"
#include "features/app_help.h"
#include "features/app_recovery.h"
#include "features/app_settings.h"
#include "features/opt_feature.h"
#include "testpdf.h"
#include "ui/qmlregister.h"
#include "ui/themestate.h"
#include "uishots.h"
#include <QQuickItem>
#include <QtTest>
using namespace folio;

class TestAppScreens : public QObject {
    Q_OBJECT
    static QQuickItem* findItem(MainWindow& w, const QString& name) {
        return w.window()->contentItem()->findChild<QQuickItem*>(name);
    }
    static QQuickItem* anyItem(MainWindow& w, const QString& name) {
        if (auto* it = findItem(w, name)) return it;
        // popups live in the overlay, which is a child of the window's content item
        const auto items = w.window()->findChildren<QQuickItem*>(name);
        return items.isEmpty() ? nullptr : items.first();
    }
    /// Run `show` (which blocks in a dialog's event loop), grab the window after it settled, then close the dialog.
    void shootDialog(MainWindow& w, const QString& name, const std::function<void()>& show) {
        QTimer::singleShot(700, &w, [&w, name] {
            QImage img = w.window()->grabWindow();
            uishots::save(img, name);
            QVERIFY2(uishots::looksPainted(img), qPrintable(name));
            QTest::keyClick(w.window(), Qt::Key_Escape);                       // dialogs close on Escape
            QTest::qWait(100);
            for (const char* btn : {"tutorial-skip", "dialog-reject", "dialog-accept"}) {      // anything still open: press a button
                QQuickItem* b = anyItem(w, btn);
                if (b && b->isVisible() && b->isEnabled()) { QTest::mouseClick(w.window(), Qt::LeftButton, {}, uitest::centerOf(b)); break; }
            }
        });
        show();
    }
private slots:
    void initTestCase() { registerQmlTypes(); }
    void allScreens() {
        MainWindow w;
        w.show();
        auto* d0 = testpdf::open(testpdf::simple(3, 12));
        d0->edit("img", [&] { edit::placeImage(*d0, 0, editfx::jpeg(900, 900), QRectF(50, 300, 300, 300)); });
        const QString pdf = editfx::tmpPath("app-screens.pdf"); QVERIFY(editfx::saveTo(d0, pdf)); delete d0;
        // a table page for the extraction dialog
        auto* tdoc = testpdf::open(testpdf::build({testpdf::PageSpec{}}));
        const QStringList h = {"Item", "Qty", "Price"};
        const QList<QStringList> rows = {{"Apple", "3", "1,20"}, {"Pear", "12", "0.80"}, {"Fig", "7", "2.05"}, {"Plum", "9", "1.10"}};
        double xs[3] = {80, 220, 330};
        for (int c = 0; c < 3; ++c) edit::addTextContent(*tdoc, 0, QPointF(xs[c], 150), h[c], {}, 12, Qt::black);
        for (int r = 0; r < 4; ++r) for (int c = 0; c < 3; ++c) edit::addTextContent(*tdoc, 0, QPointF(xs[c], 150 + (r + 1) * 24), rows[r][c], {}, 12, Qt::black);
        const QString tablePdf = editfx::tmpPath("app-table.pdf"); QVERIFY(editfx::saveTo(tdoc, tablePdf)); delete tdoc;
        w.openFile(pdf);
        QByteArray bytes = w.current()->doc()->toBytes();
        const QSize sizes[] = {{800, 600}, {1024, 700}, {1360, 860}, {1920, 1080}};
        for (bool dark : {false, true}) {
            ThemeState::instance().setDark(dark);
            const QString sfx = dark ? "dark" : "light";
            for (const QSize& s : sizes) {
                w.resize(s.width(), s.height());
                QTest::qWait(250);
                const QString sz = QString("%1x%2-%3").arg(s.width()).arg(s.height()).arg(sfx);
                auto name = [&](const char* n) { return QString("%1-%2").arg(n, sz); };
                // home with thumbnails
                w.setCurrentIndex(0);
                QTest::qWait(600);
                uishots::save(uishots::shoot(w, s, 600), name("home"));
                w.setCurrentIndex(1);
                QTest::qWait(300);
                // command palette
                w.action("app.palette")->trigger();
                QTest::qWait(500);
                for (char c : {'s', 'e', 't'}) QTest::keyClick(w.window(), c);
                QTest::qWait(300);
                uishots::save(w.window()->grabWindow(), name("palette"));
                QTest::keyClick(w.window(), Qt::Key_Escape);
                QTest::qWait(200);
                shootDialog(w, name("about"), [&] { w.action("help.about")->trigger(); });
                shootDialog(w, name("shortcuts"), [&] { w.action("help.shortcuts")->trigger(); });
                shootDialog(w, name("tutorial"), [&] { w.action("help.tutorial")->trigger(); });
                shootDialog(w, name("settings"), [&] { w.action("edit.settings")->trigger(); });
                {
                    const QString dir = recoveryui::dir();
                    recovery::write(dir, "scr1", testpdf::simple(2, 2), "/home/user/Documents/Quarterly report.pdf", "Quarterly report");
                    recovery::write(dir, "scr2", testpdf::simple(2, 2), "", "Untitled");
                    shootDialog(w, name("recovery"), [&] { QTimer::singleShot(0, [&] {}); recoveryui::offer(w); });
                    for (const auto& e : recovery::list(dir)) recovery::remove(dir, e.id);
                }
                shootDialog(w, name("compress"), [&] { QTimer::singleShot(600, [] {}); w.action("opt.compress")->trigger(); });
                shootDialog(w, name("metadata"), [&] { w.action("sec.metadata")->trigger(); });
                shootDialog(w, name("hidden"), [&] { w.action("sec.hidden")->trigger(); });
                shootDialog(w, name("password"), [&] { w.action("sec.password")->trigger(); });
                shootDialog(w, name("ocr"), [&] {
                    w.execDialog("app/AppOcrDialog", {{"languages", QVariantList{QVariantMap{{"code", "eng"}, {"label", "English"}, {"checked", true}}, QVariantMap{{"code", "ita"}, {"label", "Italian"}, {"checked", false}}}}});
                });
                {
                    auto* tp = w.openFile(tablePdf);
                    shootDialog(w, name("tables"), [&] { w.action("opt.tables")->trigger(); });
                    shootDialog(w, name("redact"), [&] { w.execDialog("app/AppRedactDialog", {{"summary", tr("%n area(s) marked. Applying removes the covered content permanently (undo is available until you save).", nullptr, 3)}}); });
                    w.closeDocument(tp, false);
                    w.setCurrentIndex(1);
                }
                // progress
                {
                    ProgressTask* t = w.beginProgress(tr("Reducing file size…"), "report-compressed.pdf", true);
                    t->setValue(0.4);
                    QTest::qWait(500);
                    uishots::save(w.window()->grabWindow(), name("progress"));
                    w.endProgress(t);
                }
            }
        }
        ThemeState::instance().setDark(false);
        w.closeDocument(w.current(), false);
    }
};
QTEST_MAIN(TestAppScreens)
#include "test_app_screens.moc"

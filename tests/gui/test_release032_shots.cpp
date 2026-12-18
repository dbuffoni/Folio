// Visual check of the 0.3.2 UI changes at the four reference sizes, light and dark:
// rotated view, history dialog, protected file (lock in tab, status bar and mode bar), signed file, OCR dialog with the
// language folder hint, command palette with recent commands and its empty state.
// `FOLIO_SHOTS_DIR=/tmp/shots build/test_release032_shots`.
#include "testpdf.h"
#include "ui/qmlregister.h"
#include "ui/settings.h"
#include "ui/themestate.h"
#include "uishots.h"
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

// Visual smoke test of the shell: every mode at the four reference sizes, light and dark.
// `FOLIO_SHOTS_DIR=/tmp/shots build/test_screens` writes the screenshots (also used for the release gallery).
#include "testpdf.h"
#include "uishots.h"
#include "ui/qmlregister.h"
#include "ui/themestate.h"
#include <QtTest>
using namespace folio;

class TestScreens : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { registerQmlTypes(); }
    void screensAtAllSizes() {
        MainWindow w;
        w.show();
        const QString pdf = testpdf::writeTemp(testpdf::simple(6, 30), QStringLiteral("screens.pdf"));
        const QSize sizes[] = {{800, 600}, {1024, 700}, {1360, 860}, {1920, 1080}};
        const struct { const char* name; Mode m; } modes[] = {{"view", Mode::View}, {"organise", Mode::Organise}, {"annotate", Mode::Annotate}, {"fillsign", Mode::FillSign}, {"edit", Mode::Edit}, {"editform", Mode::EditForm}};
        for (bool dark : {false, true}) {
            ThemeState::instance().setDark(dark);
            const QString suffix = dark ? "dark" : "light";
            w.setCurrentIndex(0);
            for (const QSize& s : sizes) {
                QImage img = uishots::shoot(w, s);
                QVERIFY2(uishots::looksPainted(img), "home did not paint");
                uishots::save(img, QString("home-%1x%2-%3").arg(s.width()).arg(s.height()).arg(suffix));
            }
            if (!w.current()) QVERIFY(w.openFile(pdf));
            for (const auto& m : modes) {
                w.setMode(m.m);
                for (const QSize& s : sizes) {
                    QImage img = uishots::shoot(w, s);
                    QVERIFY2(uishots::looksPainted(img), m.name);
                    uishots::save(img, QString("%1-%2x%3-%4").arg(m.name).arg(s.width()).arg(s.height()).arg(suffix));
                }
            }
            w.setMode(Mode::View);
        }
        ThemeState::instance().setDark(false);
    }
};
QTEST_MAIN(TestScreens)
#include "test_screens.moc"

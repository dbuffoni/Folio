// Real-world documents from tests/docs must open and paint in the real shell (FR-VIEW).
// `FOLIO_SHOTS_DIR=/tmp/shots build/test_realdocs_render` keeps the screenshots.
#include "ui/qmlregister.h"
#include "uishots.h"
#include <QtTest>
using namespace folio;

class TestRealDocsRender : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { registerQmlTypes(); }
    void testForm() {
        const QString path = QFileInfo(QStringLiteral(__FILE__)).dir().absoluteFilePath("../docs/test_form.pdf");
        if (!QFile::exists(path)) QSKIP("tests/docs/test_form.pdf is missing");
        MainWindow w; w.show();
        auto* p = w.openFile(path);
        QVERIFY(p);
        const QSize s(1360, 860);
        auto snap = [&](const QString& n) {
            p->view()->setFitMode(n == "edit-detect" ? DocView::FitMode::Page : DocView::FitMode::Width);
            const QImage img = uishots::shoot(w, s, 600);
            uishots::save(img, "test_form-" + n);
            QVERIFY(uishots::looksPainted(img));
        };
        snap("view");
        w.setMode(Mode::FillSign); QTest::qWait(500); snap("fillsign");
        w.setMode(Mode::Edit); QTest::qWait(300);
        w.action("author.detect")->trigger(); QTest::qWait(800); snap("edit-detect");
    }
};
QTEST_MAIN(TestRealDocsRender)
#include "test_realdocs_render.moc"

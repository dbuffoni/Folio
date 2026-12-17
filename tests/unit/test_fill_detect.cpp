#include "core/fill_detect.h"
#include "fill_fixtures.h"
#include "testpdf.h"
#include <QtTest>
using namespace folio;
using namespace folio::fill;

class TestFillDetect : public QObject {
    Q_OBJECT
    static const Area* find(const QVector<Area>& v, const QString& label, AreaKind k) { for (auto& a : v) if (a.label == label && a.kind == k) return &a; return nullptr; }
private slots:
    void detectsFlatFormAreas_FR_FRM_07() {
        std::unique_ptr<PdfDoc> d(testpdf::open(fillfx::flatFormPdf()));
        QVERIFY(d);
        auto paths = pagePaths(*d, 0);
        QVERIFY2(paths.size() >= 8, qPrintable(QString::number(paths.size())));
        auto areas = detectPage(*d, 0);
        for (auto& a : areas) qInfo() << a.id << int(a.kind) << a.label << a.rect << a.cells << a.leader;
        const Area* sur = find(areas, "Surname", AreaKind::Text);
        QVERIFY(sur); QVERIFY(sur->leader);
        QVERIFY(sur->rect.width() > 100);
        const Area* fn = find(areas, "First name", AreaKind::Text);
        QVERIFY(fn); QVERIFY(fn->lineY > 0);
        QVERIFY(qAbs(fn->rect.width() - 250) < 2);
        const Area* dob = find(areas, "Date of birth", AreaKind::Comb);
        QVERIFY(dob); QCOMPARE(dob->cells, 5);
        QVERIFY(find(areas, "Address", AreaKind::Text));
        const Area* chk = find(areas, "Married", AreaKind::Checkbox);
        QVERIFY(chk);
        QVERIFY(chk->rect.width() < 14);
        QCOMPARE(areas.size(), 5);          // nothing for the paragraph of text
        // geometry in page space: the surname leader sits near the top (y small), above First name
        QVERIFY(sur->rect.top() < fn->rect.top());
    }
    void pageWithoutShapesYieldsNothing_FR_FRM_07() {
        std::unique_ptr<PdfDoc> d(testpdf::open(testpdf::simple(1, 10)));
        QVERIFY(detectPage(*d, 0).isEmpty());
    }
};
QTEST_GUILESS_MAIN(TestFillDetect)
#include "test_fill_detect.moc"

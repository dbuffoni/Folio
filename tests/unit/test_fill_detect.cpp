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
    void tidyAreasStandOnTheirLines_FR_FRM_15() {
        // lines 12 and 17 pt apart with ragged heights: each box ends 1 pt under its line, none climbs into the one above
        auto mk = [](double left, double w, double lineY, double h) { Area a; a.rect = QRectF(left, lineY - h, w, h + 1); a.lineY = lineY; return a; };
        QVector<Area> v{mk(150, 280, 100, 16), mk(150, 280, 112, 16), mk(80, 280, 129, 12), mk(200, 40, 129, 16)};
        tidyAreas(v);
        for (const Area& a : v) { QVERIFY(qFuzzyCompare(a.rect.bottom(), a.lineY + 1)); QVERIFY(a.rect.height() >= 9 && a.rect.height() <= 12.6); }
        std::sort(v.begin(), v.end(), [](const Area& x, const Area& y) { return x.rect.top() < y.rect.top(); });
        QVERIFY(v[0].rect.bottom() <= v[1].rect.top() + 0.01 || v[0].rect.right() < v[1].rect.left());
        QVERIFY2(v[1].rect.top() >= 100 + 1 + 0.4, "the second box starts below the first line");
    }
};
QTEST_GUILESS_MAIN(TestFillDetect)
#include "test_fill_detect.moc"

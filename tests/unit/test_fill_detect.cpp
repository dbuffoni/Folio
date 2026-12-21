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
    void scanFieldsShareHeightAndFontAndDoNotOverlap_FR_FRM_15() {
        // the lines of test_form_pic.pdf, page 1: rows 13 pt apart; the fields made from them must look alike
        auto text = [](double x, double y, double w) { Area a; a.kind = AreaKind::Text; a.lineY = y; a.rect = QRectF(x, y - 17 + (int(y) % 3), w, 14 + (int(y) % 4)); return a; };   // uneven heights, as the detector found them
        QVector<Area> v{text(159, 182, 271), text(150, 195, 282), text(81, 221, 282), text(260, 234, 282), text(203, 245, 48), text(112, 324, 127)};
        auto line = [](const QString& t, QRectF box) { TextLine l; l.box = box; double x = box.left(); for (QChar c : t) { l.chars.push_back({c, QRectF(x, box.top(), box.width() / t.size(), box.height())}); x += box.width() / t.size(); } return l; };
        QVector<TextLine> lines{line("indirizzo di residenza (comune, via e cap)", QRectF(81, 198, 230, 12))};
        uniformFieldHeight(v, lines);
        for (const Area& a : v) {
            QCOMPARE(a.rect.height(), v[0].rect.height());
            QCOMPARE(a.fontSize, v[0].fontSize);
            QCOMPARE(a.rect.bottom(), a.lineY);                        // standing on its line
        }
        QVERIFY(v[0].rect.height() >= 11 && v[0].rect.height() <= 16);
        QVERIFY(v[0].fontSize >= 9 && v[0].fontSize <= 12);
        for (int i = 0; i < v.size(); ++i) for (int j = i + 1; j < v.size(); ++j)
            QVERIFY2(!v[i].rect.adjusted(0, 0.01, 0, -0.01).intersects(v[j].rect.adjusted(0, 0.01, 0, -0.01)), qPrintable(QString("%1 overlaps %2").arg(i).arg(j)));
        QVERIFY(v[2].rect.top() >= 210);                               // does not climb into the label row above the address line
    }
    void pageWithoutShapesYieldsNothing_FR_FRM_07() {
        std::unique_ptr<PdfDoc> d(testpdf::open(testpdf::simple(1, 10)));
        QVERIFY(detectPage(*d, 0).isEmpty());
    }
    void fragmentedDetectionIsRecognised_FR_FRM_15() {
        auto mk = [](double w, const QString& label) { Area a; a.rect = QRectF(0, 0, w, 12); a.label = label; return a; };
        QVERIFY(looksFragmented({}));                                          // nothing found
        QVERIFY(looksFragmented({mk(200, "a"), mk(200, "b")}));                // fewer than 3
        QVector<Area> good; for (int i = 0; i < 8; ++i) good << mk(200, "label");
        QVERIFY(!looksFragmented(good));
        QVector<Area> pieces = good; for (int i = 0; i < 4; ++i) pieces[i].rect.setWidth(20);   // short pieces, though the median is long
        QVERIFY(looksFragmented(pieces));
        QVector<Area> blind = good; for (int i = 0; i < 4; ++i) blind[i].label.clear();           // half without a label
        QVERIFY(looksFragmented(blind));
        QVector<Area> crowd; for (int i = 0; i < 28; ++i) crowd << mk(200, "x");
        QVERIFY(looksFragmented(crowd));
    }
    void garbledLabelsAreRepairedFromThePage_FR_FRM_15() {
        const QStringList vocab{"Firma", "Data", "Numero", "telefono", "FIMmMa"};
        QCOMPARE(fixGarbledLabel("FIMmMa", vocab), QString("Firma"));
        QCOMPARE(fixGarbledLabel("Data", vocab), QString("Data"));                 // already fine
        QCOMPARE(fixGarbledLabel("Numero di tel3fono", vocab), QString("Numero di telefono"));
        QCOMPARE(fixGarbledLabel("XyZqW", vocab), QString("XyZqW"));               // nothing close: left alone
        QCOMPARE(fixGarbledLabel("iPhone", vocab), QString("iPhone"));            // no near word on the page: left alone
    }
    void flatAreasShareOneTypeSize_FR_FRM_07() {
        QVector<Area> v; Area a; a.rect = QRectF(10, 10, 100, 14); v << a; a.rect = QRectF(10, 40, 100, 11); v << a;
        uniformFontSize(v);
        QVERIFY(v[0].fontSize > 0 && qFuzzyCompare(v[0].fontSize, v[1].fontSize));
    }
};
QTEST_GUILESS_MAIN(TestFillDetect)
#include "test_fill_detect.moc"

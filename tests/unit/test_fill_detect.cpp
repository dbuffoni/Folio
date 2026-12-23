#include "core/fill_detect.h"
#include "fill_fixtures.h"
#include "testpdf.h"
#include <QtTest>
#include <QBuffer>
#include <QGuiApplication>
#include <QPainter>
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
    void modelBoxSnapsOnlyToWholeLocalLines_FR_FRM_15() {
        auto mk = [](double x, double y, double w, const QString& label) { Area a; a.rect = QRectF(x, y - 16, w, 17); a.lineY = y; a.label = label; a.id = "m"; return a; };
        Area model = mk(140, 200, 380, "Surname");
        QVector<Area> whole{mk(142, 201.5, 376, "")};
        whole[0].confidence = 0.9;
        Area m1 = model;
        QVERIFY(snapToWholeCandidate(m1, whole));
        QCOMPARE(m1.rect, whole[0].rect);                                      // geometry from the local line
        QCOMPARE(m1.label, QString("Surname"));                                // label from the model
        QCOMPARE(m1.id, QString("m"));
        QVector<Area> pieces{mk(142, 201, 90, ""), mk(240, 201, 85, ""), mk(340, 201, 100, "")};   // a crooked line found in pieces
        Area m2 = model;
        QVERIFY(!snapToWholeCandidate(m2, pieces));
        QCOMPARE(m2.rect, model.rect);                                         // the model's box stays as drawn
        QVector<Area> other{mk(142, 230, 376, "")};                            // whole, but on another row
        Area m3 = model;
        QVERIFY(!snapToWholeCandidate(m3, other));
        Area chk = model; chk.kind = AreaKind::Checkbox;
        QVERIFY(!snapToWholeCandidate(chk, whole));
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
    // ---- scans built in the test (no binary fixtures): a blank form picture, then crooked / noisy / photographed copies of it
    static QImage blankFormPicture() {
        const double sc = 3;
        QImage im(int(595 * sc), int(842 * sc), QImage::Format_RGB32); im.fill(Qt::white);
        QPainter p(&im); p.setRenderHint(QPainter::Antialiasing); p.scale(sc, sc);
        QFont f("DejaVu Sans"); f.setPixelSize(11); p.setFont(f); p.setPen(QPen(Qt::black, 1.1));
        for (int i = 0; i < 6; ++i) { const double y = 140 + i * 38; p.drawText(QPointF(60, y - 3), QStringLiteral("Label %1").arg(i + 1)); p.drawLine(QPointF(140, y), QPointF(520, y)); }
        for (int i = 0; i < 3; ++i) { const double y = 400 + i * 30; p.drawRect(QRectF(62, y, 9, 9)); p.drawText(QPointF(78, y + 8.5), QStringLiteral("Option %1 OK").arg(i + 1)); }
        p.drawText(QPointF(60, 560), QStringLiteral("Dodo OOO DDD 000 and more ordinary text so that letters are around"));
        return im;
    }
    static QImage degrade(const QImage& src, double deg, int jpegQuality, bool gradient) {
        QImage im = src;
        if (gradient) { QPainter p(&im); QLinearGradient g(0, 0, im.width(), im.height()); g.setColorAt(0, QColor(0, 0, 0, 0)); g.setColorAt(1, QColor(0, 0, 0, 70)); p.fillRect(im.rect(), g); }
        if (deg != 0) { QTransform t; t.translate(im.width() / 2.0, im.height() / 2.0); t.rotate(deg); t.translate(-im.width() / 2.0, -im.height() / 2.0); im = im.transformed(t, Qt::SmoothTransformation); im = im.copy(0, 0, src.width(), src.height()); }
        QByteArray ba; QBuffer b(&ba); b.open(QIODevice::WriteOnly); im.save(&b, "JPG", jpegQuality);
        QImage out; out.loadFromData(ba, "JPG"); return out;
    }
    static int count(const QVector<Area>& v, AreaKind k) { int n = 0; for (const Area& a : v) if (a.kind == k) ++n; return n; }
    void scanKeepsItsFieldsWhenCrooked_FR_FRM_15() {
        const QImage clean = blankFormPicture();
        const QVector<Area> a0 = detectFromRaster(0, clean, 3, {});
        QCOMPARE(count(a0, AreaKind::Text), 6);
        const QVector<Area> a1 = detectFromRaster(0, degrade(clean, 1.0, 40, false), 3, {});          // slightly crooked, heavy JPEG
        QCOMPARE(count(a1, AreaKind::Text), 6);
        const QVector<Area> a2 = detectFromRaster(0, degrade(clean, 2.5, 60, true), 3, {});           // photographed: tilt, shadow
        QVERIFY2(count(a2, AreaKind::Text) >= 5 && count(a2, AreaKind::Text) <= 7, qPrintable(QString::number(count(a2, AreaKind::Text))));
    }
    void scanCheckBoxesAreFound_FR_FRM_15() {
        const QImage clean = blankFormPicture();
        int k = 0;
        for (const QImage& im : {clean, degrade(clean, 1.0, 40, false), degrade(clean, 2.5, 60, true)}) {
            const QVector<Area> a = detectFromRaster(0, im, 3, {});
            const bool exact = k++ == 0;                                       // the tilted copies are rotated about the page centre, so only the clean one keeps its place
            QCOMPARE(count(a, AreaKind::Checkbox), 3);                         // the letters O and D, the digits 0 are not boxes
            for (const Area& c : a) if (c.kind == AreaKind::Checkbox) { QVERIFY(c.rect.width() > 7 && c.rect.width() < 12); if (exact) QVERIFY(std::abs(c.rect.left() - 62) < 2); }
        }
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
// a GUI application (not guiless): the scan fixtures draw text with QPainter
int main(int argc, char** argv) { qputenv("QT_QPA_PLATFORM", "offscreen"); QGuiApplication app(argc, argv); TestFillDetect t; return QTest::qExec(&t, argc, argv); }
#include "test_fill_detect.moc"

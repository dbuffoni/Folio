// Signature / initials / stamp artwork (FR-STM-*): geometry, SVG round trip, raster helpers.
#include "core/sign_art.h"
#include <QtTest>
#include <cmath>
using namespace folio::sign;

class TestSignArt : public QObject {
    Q_OBJECT
    static QVector<QVector<QPointF>> zigzag() {
        return {{{0, 0}, {10, 30}, {20, 0}, {30, 30}}, {{5, 40}, {25, 40}}};
    }
    static int opaque(const QImage& im) {
        int n = 0;
        for (int y = 0; y < im.height(); ++y) for (int x = 0; x < im.width(); ++x) if (qAlpha(im.pixel(x, y)) > 8) ++n;
        return n;
    }
private slots:
    void strokesScaleToHeight_FR_STM_02() {
        Art a = fromStrokes(zigzag(), Qt::black, 1.6, 40);
        QVERIFY(!a.isEmpty() && !a.isRaster());
        QCOMPARE(a.shapes.size(), 2);
        QVERIFY(qAbs(a.size.height() - 40) < 1.0);
        for (const auto& s : a.shapes) {                      // every shape stays inside the art box
            QRectF b = s.path.boundingRect();
            QVERIFY2(b.left() >= -0.01 && b.top() >= -0.01 && b.right() <= a.size.width() + 0.01 && b.bottom() <= a.size.height() + 0.01, "shape outside box");
        }
    }
    void strokesDegenerate_FR_STM_02() {
        QVERIFY(fromStrokes({}, Qt::black).isEmpty());
        QVERIFY(fromStrokes({{}}, Qt::black).isEmpty());                          // an empty stroke is ignored
        Art dot = fromStrokes({{{5, 5}}}, Qt::red, 2.0, 20);                         // a tap becomes a filled dot
        QCOMPARE(dot.shapes.size(), 1);
        QVERIFY(dot.shapes[0].fill);
        Art dup = fromStrokes({{{5, 5}, {5, 5}, {5.1, 5.1}}}, Qt::black, 2.0, 20);  // near-duplicates collapse to a dot
        QVERIFY(dup.shapes[0].fill);
        Art flat = fromStrokes({{{0, 0}, {50, 0}}}, Qt::black, 1.6, 30);              // zero-height ink must not blow up the scale
        QVERIFY(flat.size.isValid() && flat.size.width() > 0 && flat.size.height() <= 30.0);
        QVERIFY(flat.size.width() <= (50 + 1.6) * 4.0 + 4 + 0.01);                                    // scale is capped, not ~800 pt wide
    }
    void svgRoundTrip_FR_STM_03() {
        Art a = fromStrokes(zigzag(), QColor("#336699"), 2.2, 50);
        Art m = mark("check", QColor("#112233"), 20);
        for (const Art& src : {a, m, mark("dot", Qt::red, 10), textStamp("PAID", QColor("#aa0000"), true, true, 30)}) {
            const QString svg = toSvg(src);
            QVERIFY(svg.contains("<svg") && svg.contains("<path"));
            QVERIFY(!svg.contains(" A") && !svg.contains(" Q"));                     // only M/L/C/Z
            Art back = fromSvg(svg);
            QCOMPARE(back.shapes.size(), src.shapes.size());
            QVERIFY(qAbs(back.size.width() - src.size.width()) < 0.01);
            for (int i = 0; i < src.shapes.size(); ++i) {
                QCOMPARE(back.shapes[i].fill, src.shapes[i].fill);
                QCOMPARE(back.shapes[i].color.name(), src.shapes[i].color.name());
                QCOMPARE(back.shapes[i].path.elementCount(), src.shapes[i].path.elementCount());
                if (!src.shapes[i].fill) QVERIFY(qAbs(back.shapes[i].width - src.shapes[i].width) < 1e-3);
                const QRectF bb = back.shapes[i].path.boundingRect(), sb = src.shapes[i].path.boundingRect();
                QVERIFY(qAbs(bb.width() - sb.width()) < 0.05 && qAbs(bb.height() - sb.height()) < 0.05 && qAbs(bb.x() - sb.x()) < 0.05 && qAbs(bb.y() - sb.y()) < 0.05);
            }
        }
    }
    void svgRejectsGarbage_FR_STM_03() {
        QVERIFY(fromSvg("").isEmpty());
        QVERIFY(fromSvg("not xml at all").isEmpty());
        QVERIFY(fromSvg("<svg width='10' height='10'></svg>").isEmpty());
        Art r = fromImage(QImage(10, 10, QImage::Format_ARGB32), 20);
        QVERIFY(toSvg(r).isEmpty());                                                 // raster art has no vector form
    }
    void rasterizeAndScale_FR_STM_02() {
        Art m = mark("cross", Qt::black, 20);
        QImage one = rasterize(m, 1), four = rasterize(m, 4);
        QCOMPARE(one.size(), QSize(20, 20));
        QCOMPARE(four.size(), QSize(80, 80));
        QVERIFY(opaque(one) > 10);
        QCOMPARE(qAlpha(one.pixel(0, 19)), 0);                                       // transparent background outside the strokes
        Art big = scaled(m, 2.5);
        QCOMPARE(big.size, QSizeF(50, 50));
        QVERIFY(qAbs(big.shapes[0].width - m.shapes[0].width * 2.5) < 1e-9);
        QVERIFY(qAbs(big.shapes[0].path.boundingRect().width() - m.shapes[0].path.boundingRect().width() * 2.5) < 1e-6);
        Art tiny = Art(); tiny.size = QSizeF(0, 0);
        QVERIFY(rasterize(tiny, 2).width() >= 1);                                    // never a null image
    }
    void marksAndStamps_FR_STM_07() {
        for (const char* n : {"check", "cross", "dot", "unknown"}) QVERIFY2(!mark(n).isEmpty(), n);
        QVERIFY(mark("check").shapes[0].fill == false);
        QVERIFY(mark("dot").shapes[0].fill);
        QVERIFY(textStamp("", Qt::red, true, true).isEmpty());
        QVERIFY(textStamp("   ", Qt::red, true, true).isEmpty());
        Art bordered = textStamp("URGENT", Qt::red, true, true, 30), plain = textStamp("URGENT", Qt::red, true, false, 30);
        QCOMPARE(bordered.shapes.size(), 2);
        QCOMPARE(plain.shapes.size(), 1);
        QCOMPARE(bordered.size.height(), 30.0);
        QVERIFY(bordered.shapes[1].path.boundingRect().right() <= bordered.size.width() + 0.01);   // the frame stays inside the art box
        QVERIFY(!bordered.shapes[1].fill && bordered.shapes[1].width >= 1.2);
        Art two = textStamp("A\nB", Qt::red, true, false, 40);                       // multi-line stays within the height
        QCOMPARE(two.size.height(), 40.0);
        QVERIFY(two.shapes[0].path.boundingRect().bottom() <= 40.01);
    }
    void typedSignature_FR_STM_02() {
        QCOMPARE(handwritingFonts().size(), 8);
        QVERIFY(fromText("   ", "Allura", Qt::black).isEmpty());
        Art a = fromText("Ada Lovelace", "Caveat", Qt::blue, 40);
        QVERIFY(!a.isEmpty());
        QCOMPARE(a.size.height(), 40.0);
        QVERIFY(a.size.width() > 40);
        QVERIFY(opaque(rasterize(a, 2)) > 50);
        Art unknown = fromText("Ada", "No Such Font", Qt::black, 40);                // falls back to the first bundled font
        QVERIFY(!unknown.isEmpty());
    }
    void imageBackgroundAndCrop_FR_STM_04() {
        QImage im(60, 40, QImage::Format_RGB32); im.fill(Qt::white);
        for (int y = 15; y < 25; ++y) for (int x = 20; x < 40; ++x) im.setPixel(x, y, qRgb(10, 10, 10));
        QImage cut = removeBackground(im, 200);
        QCOMPARE(qAlpha(cut.pixel(0, 0)), 0);                                         // light paper goes transparent
        QCOMPARE(qAlpha(cut.pixel(30, 20)), 255);                                     // dark ink is kept
        QCOMPARE(removeBackground(im, -1).pixel(0, 0), QImage(im.convertToFormat(QImage::Format_ARGB32)).pixel(0, 0));   // off: untouched
        QImage c = cropToContent(cut, 2);
        QCOMPARE(c.size(), QSize(24, 14));
        QImage empty(10, 10, QImage::Format_ARGB32); empty.fill(Qt::transparent);
        QCOMPARE(cropToContent(empty, 2).size(), QSize(10, 10));                      // nothing to crop: unchanged
        QImage edge(10, 10, QImage::Format_ARGB32); edge.fill(Qt::transparent); edge.setPixel(0, 0, qRgba(0, 0, 0, 255));
        QCOMPARE(cropToContent(edge, 5).size(), QSize(6, 6));                         // margin clamps at the image border
        Art r = fromImage(c, 40);
        QVERIFY(r.isRaster());
        QVERIFY(qAbs(r.size.width() - 40.0 * 24 / 14) < 1e-6);
        QVERIFY(fromImage(QImage(), 40).isEmpty());
    }
};
QTEST_MAIN(TestSignArt)
#include "test_sign_art.moc"

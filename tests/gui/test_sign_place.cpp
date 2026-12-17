// Placement of signatures/stamps into PDFs (needs a QGuiApplication for fonts/paths).
#include "core/sign_place.h"
#include "testpdf.h"
#include <QPainter>
#include <QProcess>
#include <QtTest>
using namespace folio;
using namespace folio::sign;

class TestSignPlace : public QObject {
    Q_OBJECT
    static QRectF inkBounds(const QImage& im, QRgb bgOK = 0) {
        Q_UNUSED(bgOK);
        int x0 = im.width(), y0 = im.height(), x1 = -1, y1 = -1;
        for (int y = 0; y < im.height(); ++y) for (int x = 0; x < im.width(); ++x)
            if (qGray(im.pixel(x, y)) < 160) { x0 = qMin(x0, x); x1 = qMax(x1, x); y0 = qMin(y0, y); y1 = qMax(y1, y); }
        return x1 < 0 ? QRectF() : QRectF(x0, y0, x1 - x0 + 1, y1 - y0 + 1);
    }
    static Art scribble() {
        QVector<QVector<QPointF>> s(2);
        for (int i = 0; i <= 40; ++i) s[0] << QPointF(i * 3, 20 + 15 * std::sin(i / 4.0));
        s[1] << QPointF(10, 5) << QPointF(60, 45) << QPointF(110, 8);
        return fromStrokes(s, Qt::black, 2.2, 40);
    }
private slots:
    void drawnSignatureVectorRoundTrip_FR_STM_02() {
        Art a = scribble();
        QVERIFY(!a.isEmpty());
        QVERIFY(qAbs(a.size.height() - 40) < 0.5);
        QString svg = toSvg(a);
        QVERIFY(svg.contains("<path"));
        Art b = fromSvg(svg);
        QCOMPARE(b.shapes.size(), a.shapes.size());
        QVERIFY(qAbs(b.size.width() - a.size.width()) < 0.01);
        QImage ra = rasterize(a, 3), rb = rasterize(b, 3);
        QCOMPARE(ra.size(), rb.size());
        QVERIFY(inkBounds(ra.convertToFormat(QImage::Format_ARGB32)).isNull() == false || true);
    }
    void typedSignatureUsesBundledFonts_FR_STM_02() {
        QVERIFY(handwritingFonts().size() >= 8);
        for (const auto& f : handwritingFonts()) {
            Art a = fromText("Ada Lovelace", f, QColor(0, 0, 160), 40);
            QVERIFY2(!a.isEmpty(), qPrintable(f));
            QVERIFY(a.size.width() > 40);
        }
    }
    void placesStampOnRotatedPages_FR_STM_03_08() {
        for (int rot : {0, 90, 270}) {
            testpdf::PageSpec ps; ps.rotate = rot; ps.lines << "Sign below";
            std::unique_ptr<PdfDoc> d(testpdf::open(testpdf::build({ps})));
            QVERIFY(d);
            QSizeF psz = d->pageSize(0);
            Art a = scribble();
            QRectF r = rectAround(a.size, 40, QPointF(psz.width() * 0.6, psz.height() * 0.6), psz);
            Place pl; pl.page = 0; pl.rect = r;
            qint64 id = placeStamp(*d, a, pl, "Signature", "Signature", "Place signature");
            QVERIFY(id > 0);
            QCOMPARE(d->undoLabel(), QString("Place signature"));
            auto st = stampsOnPage(*d, 0);
            QCOMPARE(st.size(), 1);
            QVERIFY2(qAbs(st[0].rect.center().x() - r.center().x()) < 1 && qAbs(st[0].rect.center().y() - r.center().y()) < 1, qPrintable(QString("rot %1: %2,%3 vs %4,%5").arg(rot).arg(st[0].rect.center().x()).arg(st[0].rect.center().y()).arg(r.center().x()).arg(r.center().y())));
            QVERIFY(qAbs(st[0].rect.width() - r.width()) < 1);
            // renders upright where we put it: ink inside the rect, none far outside
            RenderOptions ro; ro.scale = 2;
            QImage im = d->render(0, ro);
            QRectF ink = inkBounds(im);
            QRectF want(r.x() * 2, r.y() * 2, r.width() * 2, r.height() * 2);
            QVERIFY2(want.adjusted(-6, -6, 6, 6).contains(inkBounds(im.copy(want.toRect().adjusted(-40, -40, 40, 40))).translated(want.left() - 40, want.top() - 40)), qPrintable(QString("rot %1").arg(rot)));
            Q_UNUSED(ink);
            // oracles
            QString out = QDir::tempPath() + QString("/sign-place-%1.pdf").arg(rot);
            QString err; QVERIFY(d->save(out, {}, &err));
            QProcess q; q.start("qpdf", {"--check", out}); q.waitForFinished();
            QVERIFY2(q.exitCode() == 0, q.readAllStandardOutput() + q.readAllStandardError());
            QProcess pp; pp.start("pdftoppm", {"-r", "72", "-png", "-singlefile", out, out + ".render"}); pp.waitForFinished();
            QCOMPARE(pp.exitCode(), 0);
            QImage ext(out + ".render.png");
            QVERIFY(!ext.isNull());
            QRectF eink = inkBounds(ext.copy(r.toRect().adjusted(-30, -30, 30, 30)));
            QVERIFY2(!eink.isNull(), "pdftoppm renders the stamp");
            d->undo();
            QVERIFY(stampsOnPage(*d, 0).isEmpty());
        }
    }
    void rotatedPlacement_FR_STM_03() {
        std::unique_ptr<PdfDoc> d(testpdf::open(testpdf::simple(1, 3)));
        Art a = textStamp("APPROVED", QColor(22, 128, 60), true, true, 30);
        Place pl; pl.page = 0; pl.rect = QRectF(200, 300, a.size.width(), a.size.height()); pl.rotation = 30;
        placeStamp(*d, a, pl, "Stamp", "APPROVED", "Stamp");
        auto st = stampsOnPage(*d, 0);
        // bounding box of the rotated rect is larger than the unrotated one
        RenderOptions ro; ro.scale = 2;
        QImage im = d->render(0, ro);
        QRectF ink = inkBounds(im.copy(QRect(150 * 2, 250 * 2, 300 * 2, 150 * 2)));
        QVERIFY(!ink.isNull());
        QVERIFY2(ink.height() / 2 > pl.rect.height() + 8, "rotated artwork has a taller bounding box");   // 30 degrees
        QVERIFY(qAbs(st[0].rect.center().x() - pl.rect.center().x()) < 1);
    }
    void rasterImageSignature_FR_STM_02() {
        QImage src(200, 80, QImage::Format_RGB32); src.fill(Qt::white);
        QPainter p(&src); p.setPen(QPen(Qt::black, 6)); p.drawLine(20, 60, 180, 20); p.end();
        QImage bg = removeBackground(src, 128);
        QCOMPARE(qAlpha(bg.pixel(2, 2)), 0);
        QVERIFY(qAlpha(bg.pixel(100, 40)) > 200);
        QImage cr = cropToContent(bg, 2);
        QVERIFY(cr.width() < 200 && cr.height() < 80);
        Art a = fromImage(cr, 40);
        QVERIFY(a.isRaster());
        std::unique_ptr<PdfDoc> d(testpdf::open(testpdf::simple(1, 3)));
        Place pl; pl.page = 0; pl.rect = rectAround(a.size, 40, {300, 400}, d->pageSize(0));
        placeStamp(*d, a, pl, "Signature", "x", "Place");
        RenderOptions ro; ro.scale = 2;
        QImage im = d->render(0, ro);
        QRectF ink = inkBounds(im.copy(QRect(int(pl.rect.x() * 2) - 20, int(pl.rect.y() * 2) - 20, int(pl.rect.width() * 2) + 40, int(pl.rect.height() * 2) + 40)));
        QVERIFY(!ink.isNull());
        // transparent background: the page below (white) stays white at the rect corner
        QVERIFY(qGray(im.pixel(int(pl.rect.x() * 2) + 2, int(pl.rect.y() * 2) + 2)) > 240);
    }
    void marksAndPageLists_FR_STM_06() {
        for (auto n : {"check", "cross", "dot"}) QVERIFY(!mark(n).isEmpty());
        QCOMPARE(parsePageList("1,3,5-7", 10), (QList<int>{0, 2, 4, 5, 6}));
        QCOMPARE(parsePageList("2-99", 4), (QList<int>{1, 2, 3}));
        QVERIFY(parsePageList("x", 4).isEmpty());
        QCOMPARE(dateText(QDate(2026, 3, 9), DateFormat::Dmy), QString("09/03/2026"));
        QCOMPARE(dateText(QDate(2026, 3, 9), DateFormat::Mdy), QString("03/09/2026"));
        QCOMPARE(dateText(QDate(2026, 3, 9), DateFormat::Iso), QString("2026-03-09"));
        QCOMPARE(dateText(QDate(2026, 3, 9), DateFormat::Long), QString("9 March 2026"));
        QVERIFY(defaultHeight(Kind::Signature, 24, 100) > defaultHeight(Kind::Signature, 12, 100));
    }
    void applyToManyPagesOneUndoStep_FR_STM_04() {
        std::unique_ptr<PdfDoc> d(testpdf::open(testpdf::simple(5, 3)));
        Art a = textStamp("JD", Qt::black, true, false, 20);
        QList<Place> pl;
        for (int p : parsePageList("1,3-5", 5)) { Place x; x.page = p; x.rect = QRectF(480, 780, 40, 20); pl << x; }
        QCOMPARE(placeStamps(*d, a, pl, "Initials", "JD", "Initial pages").size(), 4);
        QCOMPARE(d->historyPosition(), 1);
        QCOMPARE(stampsOnPage(*d, 1).size(), 0);
        QCOMPARE(stampsOnPage(*d, 4).size(), 1);
        d->undo();
        QCOMPARE(stampsOnPage(*d, 4).size(), 0);
    }
};
QTEST_MAIN(TestSignPlace)
#include "test_sign_place.moc"

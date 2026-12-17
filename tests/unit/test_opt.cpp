#include "core/edit_text.h"
#include "core/opt_compress.h"
#include "core/opt_tables.h"
#include "edit_fixtures.h"
#include <QtTest>
using namespace folio;

class TestOpt : public QObject {
    Q_OBJECT
    QByteArray imagePdf(bool jpegImg = true) {
        testpdf::PageSpec p; p.lines << "Heading text must stay sharp";
        std::unique_ptr<PdfDoc> d(testpdf::open(testpdf::build({p})));
        d->edit("img", [&] {
            QByteArray data = jpegImg ? editfx::jpeg(1600, 1200, 98) : editfx::png(1000, 800, Qt::red, true);
            edit::placeImage(*d, 0, data, QRectF(72, 200, 200, 150));
        }, {0});
        QString e; SaveOptions so; so.compress = false; so.garbage = false;
        return d->toBytes(so, &e);
    }
    static QImage renderFirst(const QByteArray& pdf) {
        std::unique_ptr<PdfDoc> d(PdfDoc::openData(pdf, {}, nullptr));
        RenderOptions o; o.scale = 2; return d->render(0, o);
    }
private slots:
    void presetsReduceAndKeepText() { // FR-OPT-01 / 07 / 09
        QByteArray pdf = imagePdf();
        qint64 prev = pdf.size();
        for (auto pr : {opt::Preset::Light, opt::Preset::Balanced, opt::Preset::Strong}) {
            auto r = opt::compressPdf(pdf, {}, opt::presetOptions(pr));
            QVERIFY2(r.ok, qPrintable(r.error));
            QVERIFY(r.after < r.before);
            QVERIFY(r.imagesRewritten >= 1);
            QVERIFY(r.after <= prev + 1);
            prev = r.after;
            QString f = editfx::tmpPath("c.pdf");
            QFile fl(f); fl.open(QIODevice::WriteOnly); fl.write(r.data); fl.close();
            QVERIFY(editfx::qpdfOk(f));
            QVERIFY2(editfx::text(f).contains("Heading text must stay sharp"), "text stays text");
            QVERIFY(editfx::run("pdfimages", {"-list", f}).contains("image"));
        }
        // dpi really lowered: 200pt wide at 96 dpi = ~267 px
        auto r = opt::compressPdf(pdf, {}, opt::presetOptions(opt::Preset::Strong));
        QString f = editfx::tmpPath("s.pdf"); QFile fl(f); fl.open(QIODevice::WriteOnly); fl.write(r.data); fl.close();
        QString list = editfx::run("pdfimages", {"-list", f});
        QRegularExpression re("\\s(\\d+)\\s+(\\d+)\\s+rgb");
        auto m = re.match(list);
        QVERIFY2(m.hasMatch(), qPrintable(list));
        QVERIFY(m.captured(1).toInt() <= 290 && m.captured(1).toInt() >= 250);
    }
    void flateImageDownsampled() {
        QByteArray pdf = imagePdf(false);
        auto r = opt::compressPdf(pdf, {}, opt::presetOptions(opt::Preset::Balanced));
        QVERIFY2(r.ok, qPrintable(r.error));
        QVERIFY(r.imagesRewritten == 1);
        QVERIFY(r.after < r.before / 2);
    }
    void neverUpsampleAndNotSmaller() { // FR-OPT-09
        QByteArray pdf = imagePdf(false);
        opt::CompressOptions o; o.colourDpi = o.greyDpi = 600; o.jpegQuality = 90;
        auto r = opt::compressPdf(pdf, {}, o);
        QCOMPARE(r.imagesRewritten, 0);   // 1000 px over 200 pt = 360 dpi < 600
        auto again = opt::compressPdf(r.ok ? r.data : pdf, {}, o);
        QVERIFY(!again.ok || again.after < again.before);
    }
    void cancel() { // FR-OPT-01
        std::atomic<bool> stop{true};
        auto r = opt::compressPdf(imagePdf(), {}, opt::presetOptions(opt::Preset::Strong), {}, &stop);
        QVERIFY(r.cancelled && !r.ok);
    }
    void estimate() { // FR-OPT-01
        QByteArray pdf = imagePdf();
        qint64 light = opt::estimateSize(pdf, {}, opt::presetOptions(opt::Preset::Light));
        qint64 strong = opt::estimateSize(pdf, {}, opt::presetOptions(opt::Preset::Strong));
        QVERIFY(strong < light);
        QVERIFY(strong < pdf.size());
        auto real = opt::compressPdf(pdf, {}, opt::presetOptions(opt::Preset::Strong));
        QVERIFY2(qAbs(double(strong) - double(real.after)) < 0.5 * real.after + 5000, qPrintable(QString("est %1 real %2").arg(strong).arg(real.after)));
    }
    void visuallySimilar() {
        QByteArray pdf = imagePdf();
        auto r = opt::compressPdf(pdf, {}, opt::presetOptions(opt::Preset::Light));
        QImage a = renderFirst(pdf), b = renderFirst(r.data);
        QCOMPARE(a.size(), b.size());
        // text region (top left) identical
        QRect t(70 * 2, 60 * 2, 250, 40);
        int diff = 0; for (int y = t.top(); y < t.bottom(); ++y) for (int x = t.left(); x < t.right(); ++x) diff += qAbs(qGray(a.pixel(x, y)) - qGray(b.pixel(x, y)));
        QVERIFY(diff < 10);
    }

    // ---------------- tables
    std::unique_ptr<PdfDoc> tableDoc(bool ruled) {
        std::unique_ptr<PdfDoc> d(testpdf::open(testpdf::build({testpdf::PageSpec{}})));
        const QStringList h = {"Item", "Qty", "Price"};
        const QList<QStringList> rows = {{"Apple", "3", "1,20"}, {"Pear", "12", "0.80"}, {"Fig", "7", "2.05"}};
        double xs[3] = {80, 220, 330}; double y0 = 150, lh = 24;
        d->edit("t", [&] {
            QByteArray ops;
            if (ruled) {
                ops = edit::matrixOps(edit::upFrame(*d, 0)) + "\n0.5 w ";
                QPointF a = edit::toUp(*d, 0, QPointF(70, y0 - 16)), b = edit::toUp(*d, 0, QPointF(430, y0 - 16 + 4 * lh));
                for (int r = 0; r <= 4; ++r) { double y = a.y() - r * lh; ops += edit::fmt(a.x()) + ' ' + edit::fmt(y) + " m " + edit::fmt(b.x()) + ' ' + edit::fmt(y) + " l S\n"; }
                double cx[4] = {70, 210, 320, 430};
                for (int c = 0; c < 4; ++c) ops += edit::fmt(cx[c]) + ' ' + edit::fmt(a.y()) + " m " + edit::fmt(cx[c]) + ' ' + edit::fmt(b.y()) + " l S\n";
                edit::appendContent(*d, 0, ops);
            }
        }, {0});
        for (int c = 0; c < 3; ++c) edit::addTextContent(*d, 0, QPointF(xs[c], y0), h[c], {}, 12, Qt::black);
        for (int r = 0; r < rows.size(); ++r) for (int c = 0; c < 3; ++c) edit::addTextContent(*d, 0, QPointF(xs[c], y0 + (r + 1) * lh), rows[r][c], {}, 12, Qt::black);
        return d;
    }
private slots:
    void tablesAligned() { // FR-OPT-12
        auto d = tableDoc(false);
        auto t = opt::extractTable(*d, 0, {});
        QVERIFY(t);
        QVERIFY(!t->ruled);
        QCOMPARE(t->rows.size(), 4);
        QCOMPARE(t->rows[0], QStringList({"Item", "Qty", "Price"}));
        QCOMPARE(t->rows[1], QStringList({"Apple", "3", "1,20"}));   // numbers exactly as printed
        QCOMPARE(t->rows[3][2], QString("2.05"));
    }
    void tablesRuled() { // FR-OPT-12
        auto d = tableDoc(true);
        auto t = opt::extractTable(*d, 0, QRectF(60, 120, 400, 140));
        QVERIFY(t);
        QVERIFY(t->ruled);
        QCOMPARE(t->rows.size(), 4);
        QCOMPARE(t->rows[2], QStringList({"Pear", "12", "0.80"}));
    }
    void csvAndGrid() { // FR-OPT-12
        opt::Rows r = {{"a", "b c"}, {"x,y", "he said \"hi\""}};
        QCOMPARE(opt::toCsv(r), QString("a,b c\r\n\"x,y\",\"he said \"\"hi\"\"\"\r\n"));
        QCOMPARE(opt::toCsv(r, ';', true).left(1), QString(QChar(0xFEFF)));
        QCOMPARE(opt::toTsv({{"a\tb", "c\nd"}}), QString("a b\tc d"));
        QCOMPARE(opt::mergeColumns(r, 0)[0], QStringList({"a b c"}));
        QCOMPARE(opt::splitColumn(r, 1)[0], QStringList({"a", "b", "c"}));
        QCOMPARE(opt::deleteColumn(r, 0)[0], QStringList({"b c"}));
        QCOMPARE(opt::deleteRow(r, 0).size(), 1);
    }
};
QTEST_GUILESS_MAIN(TestOpt)
#include "test_opt.moc"

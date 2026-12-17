#include "core/edit_content.h"
#include "edit_fixtures.h"
#include <QtTest>
using namespace folio;
using namespace folio::edit;

class TestEditImages : public QObject {
    Q_OBJECT
    std::unique_ptr<PdfDoc> make(int rotate = 0) {
        testpdf::PageSpec p; p.lines << "Image page"; p.rotate = rotate;
        std::unique_ptr<PdfDoc> d(testpdf::open(testpdf::build({p})));
        d->edit("img", [&] { placeImage(*d, 0, editfx::png(40, 20, Qt::red), QRectF(100, 200, 120, 60)); }, {0});
        return d;
    }
private slots:
    void insertAndList() { // FR-EDT-07
        for (int rot : {0, 90, 180, 270}) {
            auto d = make(rot);
            auto imgs = pageImages(*d, 0);
            QCOMPARE(imgs.size(), 1);
            QVERIFY2(qAbs(imgs[0].box.x() - 100) < 0.5 && qAbs(imgs[0].box.y() - 200) < 0.5 && qAbs(imgs[0].box.width() - 120) < 0.5 && qAbs(imgs[0].box.height() - 60) < 0.5,
                     qPrintable(QString("rot %1 box %2,%3 %4x%5").arg(rot).arg(imgs[0].box.x()).arg(imgs[0].box.y()).arg(imgs[0].box.width()).arg(imgs[0].box.height())));
            QCOMPARE(imgs[0].pxW, 40);
        }
    }
    void moveResizeRotateDelete() { // FR-EDT-07
        for (int rot : {0, 90}) {
            auto d = make(rot);
            d->edit("move", [&] { transformImage(*d, 0, 0, QTransform::fromTranslate(30, 40)); }, {0});
            auto b = pageImages(*d, 0)[0].box;
            QVERIFY(qAbs(b.x() - 130) < 0.5 && qAbs(b.y() - 240) < 0.5 && qAbs(b.width() - 120) < 0.5);
            // resize about top-left: x2
            d->edit("size", [&] { QTransform t; t.translate(b.x(), b.y()); t.scale(2, 2); t.translate(-b.x(), -b.y()); transformImage(*d, 0, 0, t); }, {0});
            b = pageImages(*d, 0)[0].box;
            QVERIFY(qAbs(b.width() - 240) < 0.5 && qAbs(b.height() - 120) < 0.5 && qAbs(b.x() - 130) < 0.5);
            // rotate 90 about centre
            QPointF c = b.center();
            d->edit("rot", [&] { QTransform t; t.translate(c.x(), c.y()); t.rotate(90); t.translate(-c.x(), -c.y()); transformImage(*d, 0, 0, t); }, {0});
            auto im = pageImages(*d, 0)[0];
            QVERIFY(qAbs(im.box.width() - 120) < 0.5 && qAbs(im.box.height() - 240) < 0.5);
            QVERIFY(qAbs(qAbs(im.rotation) - 90) < 0.5 || qAbs(im.rotation - 90) < 0.5);
            QString f = editfx::tmpPath("i.pdf");
            QVERIFY(editfx::saveTo(d.get(), f));
            QVERIFY(editfx::qpdfOk(f));
            d->edit("del", [&] { deleteImage(*d, 0, 0); }, {0});
            QCOMPARE(pageImages(*d, 0).size(), 0);
            QVERIFY(editfx::saveTo(d.get(), f));
            QVERIFY(editfx::qpdfOk(f));
            QVERIFY(editfx::text(f).contains("Image page"));
        }
    }
    void replaceAndExtract() { // FR-EDT-07
        auto d = make();
        QString png = editfx::tmpPath("new.png");
        QFile f(png); f.open(QIODevice::WriteOnly); f.write(editfx::png(20, 20, Qt::blue)); f.close();
        d->edit("rep", [&] { replaceImage(*d, 0, 0, png); }, {0});
        auto im = pageImages(*d, 0);
        QCOMPARE(im.size(), 1);
        QCOMPARE(im[0].pxW, 20);
        QVERIFY(qAbs(im[0].box.height() - 60) < 0.5);   // fits the old box, aspect kept
        QVERIFY(qAbs(im[0].box.width() - 60) < 0.5);
        QString out = editfx::tmpPath("ex");
        QString err;
        QVERIFY2(extractImage(*d, 0, 0, out, &err), qPrintable(err));
        QImage ex(out + ".png");
        QCOMPARE(ex.size(), QSize(20, 20));
        QCOMPARE(QColor(ex.pixel(5, 5)).blue(), 255);
    }
    void inlineAndOpacity() {
        auto d = make();
        d->edit("op", [&] { placeImage(*d, 0, editfx::png(10, 10, Qt::green), QRectF(300, 300, 50, 50), 0.5, 30); }, {0});
        QCOMPARE(pageImages(*d, 0).size(), 2);
        QString f = editfx::tmpPath("o.pdf");
        QVERIFY(editfx::saveTo(d.get(), f));
        QVERIFY(editfx::qpdfOk(f));
    }
    void tokenizer() {
        auto ops = parseContent("q 1 0 0 1 5 5 cm /Im0 Do Q BT (a) Tj [(x) -20 (y)] TJ ET BI /W 2 /H 2 /BPC 8 /CS /G ID abcd EI Q");
        QStringList names; for (auto& o : ops) names << o.name;
        QCOMPARE(names, QStringList({"q", "cm", "Do", "Q", "BT", "Tj", "TJ", "ET", "BI", "Q"}));
        QCOMPARE(ops[6].args.size(), 1);
        QCOMPARE(ops[8].inlineData, QByteArray("abcd"));
    }
};
QTEST_GUILESS_MAIN(TestEditImages)
#include "test_edit_images.moc"

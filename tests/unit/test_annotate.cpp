#include "annotate_fixtures.h"
#include <QJsonDocument>
#include <QtTest>
using namespace folio;
using namespace folio::annot;

class TestAnnotate : public QObject {
    Q_OBJECT
    static bool near(const QColor& a, const QColor& b, int tol = 40) {
        return qAbs(a.red() - b.red()) < tol && qAbs(a.green() - b.green()) < tol && qAbs(a.blue() - b.blue()) < tol;
    }
    static Spec rectSpec(Type t, QRectF r, QColor c, QColor fill = {}) {
        Spec s; s.type = t; s.rect = r; s.color = c; s.fill = fill; s.width = 2; s.author = "Tester"; return s;
    }
private slots:
    void markupRoundTrip_FR_ANN_01() {
        std::unique_ptr<PdfDoc> d(testpdf::open(annfix::doc()));
        auto lines = d->textLines(0);
        QVERIFY(!lines.isEmpty());
        for (Type t : {Type::Highlight, Type::Underline, Type::StrikeOut, Type::Squiggly}) {
            Spec s; s.type = t; s.quads = quadsFromRects({lines[0].box}); s.color = QColor(255, 213, 74); s.opacity = 0.5; s.author = "Tester";
            auto r = add(*d, 0, {s}, "Add markup");
            QCOMPARE(r.size(), 1);
        }
        auto l = list(*d, 0);
        QCOMPARE(l.size(), 4);
        QCOMPARE(l[0].type, Type::Highlight);
        QVERIFY(qAbs(l[0].opacity - 0.5) < 0.01);
        QCOMPARE(l[0].quads.size(), 1);
        QVERIFY(l[0].quads[0].boundingRect().intersects(lines[0].box));
        QCOMPARE(l[0].author, QString("Tester"));
        // save, reopen, oracles
        QString path = annfix::save(*d, "markup.pdf");
        QVERIFY(annfix::qpdfOk(path));
        std::unique_ptr<PdfDoc> d2(testpdf::open(QFile(path).exists() ? [&] { QFile f(path); f.open(QIODevice::ReadOnly); return f.readAll(); }() : QByteArray()));
        QCOMPARE(list(*d2, 0).size(), 4);
        QImage img = annfix::renderPage(path, 0);
        QVERIFY(!img.isNull());
        QPointF c = lines[0].box.center();
        QVERIFY2(near(img.pixelColor(int(c.x()), int(lines[0].box.top() + 1)), QColor(255, 213, 74), 70) || img.pixelColor(int(c.x()), int(c.y())) != Qt::white, "highlight not painted");
        bool ok = false;
        QString out = annfix::run("mutool", {"info", path}, &ok);
        QVERIFY(ok);
    }
    void shapesOnRotatedPage_FR_ANN_04() {
        for (int rot : {0, 90, 180, 270}) {
            std::unique_ptr<PdfDoc> d(testpdf::open(annfix::doc(rot)));
            QSizeF ps = d->pageSize(1);
            QRectF r(ps.width() * 0.25, ps.height() * 0.25, 120, 60);          // page space
            auto added = add(*d, 1, {rectSpec(Type::Square, r, Qt::red, QColor(0, 0, 255))}, "Add rectangle");
            QCOMPARE(added.size(), 1);
            auto l = list(*d, 1);
            QCOMPARE(l.size(), 1);
            QVERIFY2(qAbs(l[0].rect.left() - r.left()) < 1 && qAbs(l[0].rect.top() - r.top()) < 1 && qAbs(l[0].rect.width() - r.width()) < 1, qPrintable(QString("rot %1 rect %2,%3 %4x%5").arg(rot).arg(l[0].rect.left()).arg(l[0].rect.top()).arg(l[0].rect.width()).arg(l[0].rect.height())));
            QString path = annfix::save(*d, QString("rot%1.pdf").arg(rot));
            QVERIFY(annfix::qpdfOk(path));
            QImage img = annfix::renderPage(path, 1);
            QVERIFY(!img.isNull());
            QVERIFY(qAbs(img.width() - ps.width()) <= 1.01);
            QPointF c = r.center();
            QVERIFY2(near(img.pixelColor(int(c.x()), int(c.y())), QColor(0, 0, 255)), qPrintable(QString("rot %1 centre not blue").arg(rot)));
            QPointF out(r.left() - 10, r.top() - 10);
            QVERIFY(near(img.pixelColor(int(out.x()), int(out.y())), Qt::white));
        }
    }
    void allShapes_FR_ANN_04() {
        std::unique_ptr<PdfDoc> d(testpdf::open(annfix::doc(90)));
        Spec ln; ln.type = Type::Line; ln.points = {{50, 300}, {200, 320}}; ln.rect = QRectF(50, 300, 150, 20); ln.color = Qt::red; ln.width = 3; ln.lineEnd = 5; ln.dash = Dash::Dashed;
        Spec pl; pl.type = Type::PolyLine; pl.points = {{60, 400}, {120, 450}, {200, 410}}; pl.rect = QPolygonF(pl.points).boundingRect(); pl.color = Qt::darkGreen; pl.width = 2;
        Spec el = rectSpec(Type::Circle, QRectF(250, 300, 80, 50), Qt::black, QColor(255, 255, 0)); el.dash = Dash::Dotted;
        Spec ink; ink.type = Type::Ink; ink.strokes = {{{50, 500}, {80, 520}, {120, 490}}, {{50, 530}, {150, 540}}}; ink.rect = QRectF(50, 490, 100, 50); ink.color = Qt::magenta; ink.width = 4;
        auto r = add(*d, 1, {ln, pl, el, ink}, "Add shapes");
        QCOMPARE(r.size(), 4);
        auto l = list(*d, 1);
        QCOMPARE(l.size(), 4);
        QCOMPARE(l[0].points.size(), 2);
        QVERIFY(qAbs(l[0].points[0].x() - 50) < 0.5 && qAbs(l[0].points[0].y() - 300) < 0.5);
        QCOMPARE(l[0].lineEnd, 5);
        QCOMPARE(l[1].points.size(), 3);
        QCOMPARE(l[2].fill.name(), QString("#ffff00"));
        QCOMPARE(l[2].dash, Dash::Dotted);
        QCOMPARE(l[3].strokes.size(), 2);
        QCOMPARE(l[3].strokes[0].size(), 3);
        QString path = annfix::save(*d, "shapes.pdf");
        QVERIFY(annfix::qpdfOk(path));
        QImage img = annfix::renderPage(path, 1);
        QVERIFY(near(img.pixelColor(290, 325), QColor(255, 255, 0)));      // ellipse centre
    }
    void freeTextFonts_FR_ANN_03() {
        for (QString fam : {QString("Helvetica"), QString("Times"), QString("Courier"), QString("Liberation Sans"), QString("Liberation Serif")}) {
            std::unique_ptr<PdfDoc> d(testpdf::open(annfix::doc(0)));
            Spec s; s.type = Type::FreeText; s.rect = QRectF(100, 300, 220, 80); s.contents = "Free text sample\nsecond paragraph wraps around when long enough";
            s.font = fam; s.fontSize = 14; s.color = QColor(200, 0, 0); s.fill = QColor(255, 255, 200); s.border = true; s.width = 1; s.align = 1; s.bold = true;
            auto r = add(*d, 1, {s}, "Add text box");
            QCOMPARE(r.size(), 1);
            auto l = list(*d, 1);
            QCOMPARE(l.size(), 1);
            QCOMPARE(l[0].type, Type::FreeText);
            QCOMPARE(l[0].font, fam);
            QVERIFY(l[0].bold);
            QCOMPARE(l[0].align, 1);
            QVERIFY(l[0].border);
            QCOMPARE(l[0].contents, s.contents);
            QVERIFY(qAbs(l[0].rect.width() - 220) < 1);
            QString path = annfix::save(*d, "ft.pdf");
            QVERIFY2(annfix::qpdfOk(path), qPrintable(fam));
            bool ok = false;
            QString txt = annfix::run("mutool", {"draw", "-F", "txt", "-o", "-", path, "2"}, &ok);
            QVERIFY(ok);
            QVERIFY2(txt.contains("Free text sample"), qPrintable(fam + ": " + txt));
            QImage img = annfix::renderPage(path, 1, 72);
            QVERIFY(near(img.pixelColor(105, 372), QColor(255, 255, 200), 30));     // background inside the box
            // font embedded for Liberation
            QString q = path + ".qdf";
            annfix::run("qpdf", {"--qdf", "--object-streams=disable", path, q}, &ok);
            QFile qf(q); qf.open(QIODevice::ReadOnly);
            QByteArray raw = qf.readAll();
            QCOMPARE(raw.contains("FontFile2"), fam.startsWith("Liberation"));
            QCOMPARE(raw.contains("LiberationSerif") || raw.contains("LiberationSans"), fam.startsWith("Liberation"));
        }
    }
    void updateMoveResizeDelete_FR_ANN_06() {
        std::unique_ptr<PdfDoc> d(testpdf::open(annfix::doc()));
        auto a = add(*d, 0, {rectSpec(Type::Square, QRectF(100, 400, 50, 50), Qt::red), rectSpec(Type::Circle, QRectF(200, 400, 50, 50), Qt::blue)}, "Add");
        int undo0 = d->historyPosition();
        Spec m = a[0].translated(30, 20);
        auto u = update(*d, {m}, "Move");
        QCOMPARE(d->historyPosition(), undo0 + 1);
        auto l = list(*d, 0);
        QVERIFY(qAbs(l[0].rect.left() - 130) < 1 && qAbs(l[0].rect.top() - 420) < 1);
        Spec rs = l[0]; rs.rect = QRectF(130, 420, 100, 70);
        update(*d, {rs}, "Resize");
        QVERIFY(qAbs(list(*d, 0)[0].rect.width() - 100) < 1);
        // z-order
        reorder(*d, {refOf(list(*d, 0)[0])}, ZOrder::ToFront, "Front");
        QCOMPARE(list(*d, 0)[1].type, Type::Square);
        reorder(*d, {refOf(list(*d, 0)[1])}, ZOrder::ToBack, "Back");
        QCOMPARE(list(*d, 0)[0].type, Type::Square);
        reorder(*d, {refOf(list(*d, 0)[0])}, ZOrder::Forward, "Fwd");
        QCOMPARE(list(*d, 0)[1].type, Type::Square);
        reorder(*d, {refOf(list(*d, 0)[1])}, ZOrder::Backward, "Bwd");
        QCOMPARE(list(*d, 0)[0].type, Type::Square);
        remove(*d, {refOf(list(*d, 0)[0])}, "Delete");
        QCOMPARE(list(*d, 0).size(), 1);
        d->undo();
        QCOMPARE(list(*d, 0).size(), 2);
    }
    void noteAndLink_FR_ANN_02_10() {
        std::unique_ptr<PdfDoc> d(testpdf::open(annfix::doc()));
        Spec n; n.type = Type::Text; n.rect = QRectF(300, 100, 20, 20); n.contents = "Remember this"; n.author = "Ann"; n.color = QColor(255, 213, 74);
        Spec u; u.type = Type::Link; u.rect = QRectF(72, 90, 100, 14); u.uri = "https://example.org/";
        Spec g; g.type = Type::Link; g.rect = QRectF(72, 120, 100, 14); g.destPage = 1;
        add(*d, 0, {n, u, g}, "Add");
        auto l = list(*d, 0);
        QCOMPARE(l.size(), 3);
        QCOMPARE(l[0].contents, QString("Remember this"));
        QCOMPARE(l[0].author, QString("Ann"));
        QVERIFY(l[0].modified.isValid());
        QCOMPARE(l[1].type, Type::Link);
        QCOMPARE(l[1].uri, QString("https://example.org/"));
        QCOMPARE(l[2].destPage, 1);
        QVERIFY(qAbs(l[1].rect.top() - 90) < 1);
        QString path = annfix::save(*d, "note.pdf");
        QVERIFY(annfix::qpdfOk(path));
    }
    void flatten_FR_ANN_09() {
        std::unique_ptr<PdfDoc> d(testpdf::open(annfix::doc(90)));
        add(*d, 1, {rectSpec(Type::Square, QRectF(100, 100, 80, 40), Qt::red, QColor(0, 255, 0))}, "Add");
        Spec ft; ft.type = Type::FreeText; ft.rect = QRectF(100, 200, 150, 40); ft.contents = "Flat text"; add(*d, 1, {ft}, "Add");
        Spec lk; lk.type = Type::Link; lk.rect = QRectF(100, 300, 50, 20); lk.uri = "https://example.org/"; add(*d, 1, {lk}, "Add");
        QString before = annfix::save(*d, "preflat.pdf");
        QImage i0 = annfix::renderPage(before, 1);
        QByteArray bytes = d->toBytes();
        QString err;
        QByteArray flat = flattenedCopy(bytes, &err);
        QVERIFY2(!flat.isEmpty(), qPrintable(err));
        QCOMPARE(list(*d, 1).size(), 3);                                   // original untouched
        QString p = testpdf::writeTemp(flat, "flat.pdf");
        QVERIFY(annfix::qpdfOk(p));
        std::unique_ptr<PdfDoc> f(testpdf::open(flat));
        auto l = list(*f, 1);
        QCOMPARE(l.size(), 1);                                             // only the link remains
        QCOMPARE(l[0].type, Type::Link);
        QImage i1 = annfix::renderPage(p, 1);
        QVERIFY(near(i1.pixelColor(140, 120), QColor(0, 255, 0)));
        QCOMPARE(i0.size(), i1.size());
        int diff = 0;
        for (int y = 0; y < i0.height(); y += 3) for (int x = 0; x < i0.width(); x += 3) if (!near(i0.pixelColor(x, y), i1.pixelColor(x, y), 30)) ++diff;
        QVERIFY2(diff < 20, qPrintable(QString("diff %1").arg(diff)));
        bool ok = false;
        QString txt = annfix::run("mutool", {"draw", "-F", "txt", "-o", "-", p, "2"}, &ok);
        QVERIFY(txt.contains("Flat text"));
        // in-place flatten is one undo step
        int h = d->historyPosition();
        QCOMPARE(flatten(*d), 2);
        QCOMPARE(d->historyPosition(), h + 1);
    }
    void clipboardJson_FR_ANN_06() {
        Spec s = rectSpec(Type::Line, QRectF(1, 2, 30, 40), Qt::red); s.points = {{1, 2}, {31, 42}}; s.lineEnd = 5; s.contents = "x"; s.dash = Dash::Dashed; s.fill = QColor(1, 2, 3);
        Spec h; h.type = Type::Highlight; h.quads = quadsFromRects({QRectF(5, 5, 20, 10)});
        auto back = fromClipboard(toClipboard({s, h}));
        QCOMPARE(back.size(), 2);
        QCOMPARE(back[0].type, Type::Line);
        QCOMPARE(back[0].points, s.points);
        QCOMPARE(back[0].fill, s.fill);
        QCOMPARE(back[0].dash, Dash::Dashed);
        QCOMPARE(back[1].quads[0].size(), 4);
        // paste into another document
        std::unique_ptr<PdfDoc> d(testpdf::open(annfix::doc()));
        QCOMPARE(add(*d, 1, back, "Paste").size(), 2);
        QCOMPARE(list(*d, 1).size(), 2);
    }
    void foreignAnnotations_FR_ANN_11() {
        // an annotation made with qpdf-independent means: build with our API, rewrite through mutool, read back
        std::unique_ptr<PdfDoc> d(testpdf::open(annfix::doc()));
        add(*d, 0, {rectSpec(Type::Circle, QRectF(100, 400, 60, 60), Qt::red, QColor(255, 0, 0))}, "Add");
        QString p = annfix::save(*d, "foreign.pdf");
        bool ok = false;
        QString out = testpdf::writeTemp({}, "foreign2.pdf");
        annfix::run("mutool", {"clean", "-gggg", p, out}, &ok);
        QVERIFY(ok);
        QFile f(out); f.open(QIODevice::ReadOnly);
        std::unique_ptr<PdfDoc> d2(testpdf::open(f.readAll()));
        auto l = list(*d2, 0);
        QCOMPARE(l.size(), 1);
        QCOMPARE(l[0].type, Type::Circle);
        Spec m = l[0].translated(10, 10);
        update(*d2, {m}, "Move");
        QVERIFY(qAbs(list(*d2, 0)[0].rect.left() - 110) < 1);
    }
};
QTEST_GUILESS_MAIN(TestAnnotate)
#include "test_annotate.moc"

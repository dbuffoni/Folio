#include "core/sec_ops.h"
#include "core/edit_text.h"
#include "edit_fixtures.h"
#include <QtTest>
using namespace folio;

class TestSecOps : public QObject {
    Q_OBJECT
    std::unique_ptr<PdfDoc> make(int rotate = 0) {
        testpdf::PageSpec p; p.lines << "Secret number 12345" << "Public line" << "Another secret"; p.rotate = rotate;
        testpdf::PageSpec q; q.lines << "Page two public";
        return std::unique_ptr<PdfDoc>(testpdf::open(testpdf::build({p, q})));
    }
private slots:
    void metadata() { // FR-SEC-04
        auto d = make();
        sec::Metadata m; m.title = "My Title"; m.author = "Ann"; m.subject = "S"; m.keywords = "k1, k2";
        sec::setMetadata(*d, m);
        auto r = sec::readMetadata(*d);
        QCOMPARE(r.title, QString("My Title")); QCOMPARE(r.keywords, QString("k1, k2"));
        QString f = editfx::tmpPath("m.pdf");
        QVERIFY(editfx::saveTo(d.get(), f));
        QVERIFY(editfx::run("pdfinfo", {f}).contains("My Title"));
        sec::removeAllMetadata(*d);
        QVERIFY(editfx::saveTo(d.get(), f));
        QString info = editfx::run("pdfinfo", {f});
        QVERIFY2(!info.contains("My Title") && !info.contains("Ann"), qPrintable(info));
        QVERIFY(editfx::qpdfOk(f));
        d->undo();
        QCOMPARE(sec::readMetadata(*d).title, QString("My Title"));
    }
    void hiddenData() { // FR-SEC-12
        auto d = make();
        fz_context* c = d->ctx();
        d->edit("prep", [&] {
            pdf_obj* root = pdf_dict_get(c, pdf_trailer(c, d->pdf()), PDF_NAME(Root));
            pdf_obj* names = pdf_dict_put_dict(c, root, PDF_NAME(Names), 2);
            pdf_obj* ef = pdf_dict_put_dict(c, names, PDF_NAME(EmbeddedFiles), 1);
            pdf_obj* arr = pdf_dict_put_array(c, ef, PDF_NAME(Names), 2);
            pdf_array_push_text_string(c, arr, "secret.txt");
            pdf_array_push_dict(c, arr, 1);
            pdf_obj* js = pdf_dict_put_dict(c, names, PDF_NAME(JavaScript), 1);
            Q_UNUSED(js);
            pdf_dict_put_text_string(c, root, PDF_NAME(Metadata), "x");
            pdf_obj* info = pdf_dict_put_dict(c, pdf_trailer(c, d->pdf()), PDF_NAME(Info), 2);
            pdf_dict_put_text_string(c, info, PDF_NAME(Author), "Someone");
        });
        auto rep = sec::scanHidden(*d);
        QCOMPARE(rep.attachments, QStringList({"secret.txt"}));
        QVERIFY(rep.info && rep.xmp && rep.scripts >= 1);
        auto left = sec::removeHidden(*d, sec::AllHidden);
        QVERIFY(!left.any());
        QCOMPARE(d->historyPosition(), 2);
        d->undo();
        QVERIFY(sec::scanHidden(*d).any());
    }
    void redactRaster() { // FR-SEC-03
        for (int rot : {0, 90}) {
            auto d = make(rot);
            auto runs = edit::textRuns(*d, 0);
            QCOMPARE(runs.size(), 3);
            sec::addRedactMark(*d, 0, runs[0].box.adjusted(-2, -2, 2, 2));
            QCOMPARE(sec::redactMarks(*d, 0).size(), 1);
            auto pages = sec::applyRedactions(*d, {true, 150, false, {}});
            QCOMPARE(pages, QList<int>({0}));
            QString f = editfx::tmpPath("r.pdf");
            QVERIFY(editfx::saveTo(d.get(), f));
            QVERIFY(editfx::qpdfOk(f));
            QVERIFY(qAbs(d->pageSize(0).width() - (rot ? 841.89 : 595.276)) < 0.01);
            QVERIFY2(editfx::text(f, 0).trimmed().isEmpty(), "rasterised page keeps no text");
            QVERIFY(editfx::text(f, 1).contains("Page two public"));
            // the redacted area is black
            RenderOptions ro; ro.scale = 1; QImage img = d->render(0, ro);
            QPointF c = runs[0].box.center();
            QCOMPARE(QColor(img.pixel(int(c.x()), int(c.y()))).lightness(), 0);
        }
    }
    void redactVector() { // FR-SEC-03 (content removal, rest stays vector text)
        auto d = make();
        auto runs = edit::textRuns(*d, 0);
        sec::addRedactMark(*d, 0, runs[0].box.adjusted(-1, 1, 1, -1));
        sec::applyRedactions(*d, {false, 0, false, {}});
        QString f = editfx::tmpPath("rv.pdf");
        QVERIFY(editfx::saveTo(d.get(), f));
        QVERIFY(editfx::qpdfOk(f));
        QString t = editfx::text(f, 0);
        QVERIFY2(!t.contains("12345") && !t.contains("Secret"), qPrintable(t));
        QVERIFY2(t.contains("Public line") && t.contains("Another secret"), qPrintable(t));
        QString raw = editfx::run("strings", {f});
        QVERIFY(!raw.contains("12345"));
    }
    void passwords() { // FR-SEC-01/02
        auto d = make();
        QString f = editfx::tmpPath("p.pdf"), e;
        QVERIFY(sec::saveProtectedCopy(*d, f, "user1", "owner1", &e));
        int code = 0;
        editfx::run("pdftotext", {f, "-"}, &code);
        QVERIFY(code != 0);
        QVERIFY(editfx::run("qpdf", {"--show-encryption", "--password=user1", f}).contains("AES"));
        QVERIFY(editfx::run("qpdf", {"--show-encryption", "--password=user1", f}).contains("AESv3"));
        QString err; bool need = false;
        std::unique_ptr<PdfDoc> enc(PdfDoc::open(f, "user1", &err, &need));
        QVERIFY2(enc, qPrintable(err));
        QString g = editfx::tmpPath("q.pdf");
        QVERIFY(sec::saveUnprotectedCopy(*enc, g, &e));
        QVERIFY(editfx::text(g).contains("Public line"));
        QVERIFY(editfx::run("qpdf", {"--show-encryption", g}).contains("not encrypted"));
    }
};
QTEST_GUILESS_MAIN(TestSecOps)
#include "test_sec_ops.moc"

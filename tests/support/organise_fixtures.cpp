#include "organise_fixtures.h"
#include <QDir>
#include <QFile>
#include <QPainter>
#include <QProcess>
#include <QTemporaryDir>
#include <memory>
using namespace folio;

namespace orgfix {

QString tempDir() {
    static QTemporaryDir d;
    return d.path();
}
QString writePdf(const QString& name, const QByteArray& data) {
    QString p = QDir(tempDir()).filePath(name);
    QFile f(p);
    f.open(QIODevice::WriteOnly);
    f.write(data);
    return p;
}

QByteArray doc(const QString& tag, int pages, bool outline, const QString& fieldName) {
    QList<testpdf::PageSpec> l;
    for (int i = 0; i < pages; ++i) {
        testpdf::PageSpec p;
        p.lines << QStringLiteral("%1 page %2 of %3").arg(tag).arg(i + 1).arg(pages);
        l << p;
    }
    QByteArray base = testpdf::build(l);
    if (!outline && fieldName.isEmpty()) return base;
    std::unique_ptr<PdfDoc> d(testpdf::open(base));
    d->edit("fixture", [&] {
        fz_context* c = d->ctx();
        pdf_document* pdf = d->pdf();
        guard(c, [&] {
            if (outline) {
                fz_outline_iterator* it = pdf_new_outline_iterator(c, pdf);
                fz_try(c) {
                    for (int i = 0; i < pages; ++i) {
                        QByteArray t = QStringLiteral("%1 chapter %2").arg(tag).arg(i + 1).toUtf8();
                        QByteArray uri = QStringLiteral("#page=%1").arg(i + 1).toUtf8();
                        fz_outline_item item{t.data(), uri.data(), 0};
                        fz_outline_iterator_insert(c, it, &item);
                    }
                }
                fz_always(c) fz_drop_outline_iterator(c, it);
                fz_catch(c) fz_rethrow(c);
            }
            if (!fieldName.isEmpty()) {
                pdf_obj* page = pdf_lookup_page_obj(c, pdf, 0);
                pdf_obj* f = pdf_add_new_dict(c, pdf, 10);
                QByteArray nm = fieldName.toUtf8(), val = (tag + "-value").toUtf8();
                pdf_dict_put(c, f, PDF_NAME(Type), PDF_NAME(Annot));
                pdf_dict_put(c, f, PDF_NAME(Subtype), PDF_NAME(Widget));
                pdf_dict_put(c, f, PDF_NAME(FT), PDF_NAME(Tx));
                pdf_dict_put_text_string(c, f, PDF_NAME(T), nm.constData());
                pdf_dict_put_text_string(c, f, PDF_NAME(V), val.constData());
                pdf_dict_put_int(c, f, PDF_NAME(F), 4);
                pdf_dict_put_rect(c, f, PDF_NAME(Rect), fz_make_rect(100, 600, 300, 630));
                pdf_dict_put_drop(c, f, PDF_NAME(P), pdf_new_indirect(c, pdf, pdf_to_num(c, page), 0));
                // appearance stream: a box with the value
                QByteArray ap = "q 0.9 g 0 0 200 30 re f Q BT /Helv 12 Tf 4 10 Td (" + val + ") Tj ET";
                fz_buffer* b = fz_new_buffer_from_copied_data(c, reinterpret_cast<const unsigned char*>(ap.constData()), size_t(ap.size()));
                pdf_obj* sd = pdf_new_dict(c, pdf, 4);
                pdf_dict_put_rect(c, sd, PDF_NAME(BBox), fz_make_rect(0, 0, 200, 30));
                pdf_dict_put(c, sd, PDF_NAME(Subtype), PDF_NAME(Form));
                pdf_obj* res = pdf_dict_put_dict(c, sd, PDF_NAME(Resources), 1);
                pdf_obj* fd = pdf_dict_put_dict(c, res, PDF_NAME(Font), 1);
                pdf_obj* hv = pdf_add_new_dict(c, pdf, 4);
                pdf_dict_put(c, hv, PDF_NAME(Type), PDF_NAME(Font));
                pdf_dict_put(c, hv, PDF_NAME(Subtype), PDF_NAME(Type1));
                pdf_dict_put_name(c, hv, PDF_NAME(BaseFont), "Helvetica");
                pdf_dict_put(c, fd, PDF_NAME(Helv), hv);
                pdf_obj* stream = pdf_add_stream(c, pdf, b, sd, 0);
                pdf_obj* apd = pdf_dict_put_dict(c, f, PDF_NAME(AP), 1);
                pdf_dict_put(c, apd, PDF_NAME(N), stream);
                pdf_drop_obj(c, stream); pdf_drop_obj(c, sd); pdf_drop_obj(c, hv); fz_drop_buffer(c, b);
                pdf_obj* annots = pdf_dict_get(c, page, PDF_NAME(Annots));
                if (!annots) annots = pdf_dict_put_array(c, page, PDF_NAME(Annots), 1);
                pdf_array_push(c, annots, f);
                pdf_obj* root = pdf_dict_get(c, pdf_trailer(c, pdf), PDF_NAME(Root));
                pdf_obj* form = pdf_dict_put_dict(c, root, PDF_NAME(AcroForm), 2);
                pdf_obj* fields = pdf_dict_put_array(c, form, PDF_NAME(Fields), 1);
                pdf_array_push(c, fields, f);
                pdf_drop_obj(c, f);
            }
        });
    });
    return d->toBytes();
}

QByteArray docWithAnnots() {
    std::unique_ptr<PdfDoc> d(testpdf::open(doc("L", 3)));
    d->edit("fixture", [&] {
        fz_context* c = d->ctx();
        guard(c, [&] {
            pdf_page* p0 = pdf_load_page(c, d->pdf(), 0);
            pdf_page* p1 = nullptr;
            fz_try(c) {
                fz_link* l1 = pdf_create_link(c, p0, fz_make_rect(72, 72, 200, 100), "https://example.org/");
                fz_link* l2 = pdf_create_link(c, p0, fz_make_rect(72, 120, 200, 150), "#page=3");
                fz_drop_link(c, l1); fz_drop_link(c, l2);
                pdf_update_page(c, p0);
                p1 = pdf_load_page(c, d->pdf(), 1);
                pdf_annot* a = pdf_create_annot(c, p1, PDF_ANNOT_TEXT);
                pdf_set_annot_rect(c, a, fz_make_rect(300, 300, 320, 320));
                pdf_set_annot_contents(c, a, "sticky");
                pdf_update_annot(c, a);
                pdf_drop_annot(c, a);
            }
            fz_always(c) { fz_drop_page(c, &p0->super); if (p1) fz_drop_page(c, &p1->super); }
            fz_catch(c) fz_rethrow(c);
        });
    });
    return d->toBytes();
}

QByteArray mixedSizes() {
    QList<testpdf::PageSpec> l;
    testpdf::PageSpec a; a.lines << "mixed 1"; l << a;
    testpdf::PageSpec b; b.w = 792; b.h = 612; b.lines << "mixed 2"; l << b;
    testpdf::PageSpec c; c.w = 419.5; c.h = 595.3; c.lines << "mixed 3"; l << c;
    return testpdf::build(l);
}

QString image(const QString& name, int w, int h, QColor col) {
    QImage img(w, h, QImage::Format_RGB32);
    img.fill(col);
    QPainter p(&img);
    p.setPen(Qt::white);
    p.drawLine(0, 0, w, h);
    p.end();
    QString path = QDir(tempDir()).filePath(name);
    img.save(path);
    return path;
}

QString encrypted(const QString& name, const QString& tag, int pages, const QString& password) {
    std::unique_ptr<PdfDoc> d(testpdf::open(doc(tag, pages)));
    SaveOptions so; so.userPassword = password;
    QString path = QDir(tempDir()).filePath(name), err;
    d->save(path, so, &err);
    return path;
}

bool qpdfOk(const QString& path, QString* out) {
    QProcess p;
    p.start("qpdf", {"--check", path});
    p.waitForFinished(30000);
    QString o = QString::fromUtf8(p.readAllStandardOutput() + p.readAllStandardError());
    if (out) *out = o;
    return p.exitStatus() == QProcess::NormalExit && (p.exitCode() == 0 || p.exitCode() == 3) && !o.contains("ERROR");
}

QString text(const QString& path) {
    QProcess p;
    p.start("pdftotext", {"-layout", path, "-"});
    p.waitForFinished(30000);
    return QString::fromUtf8(p.readAllStandardOutput());
}

int pageCountOf(const QString& path) {
    QProcess p;
    p.start("qpdf", {"--show-npages", path});
    p.waitForFinished(30000);
    return QString::fromUtf8(p.readAllStandardOutput()).trimmed().toInt();
}

} // namespace orgfix

#include "testpdf.h"
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <memory>

namespace testpdf {

static QString esc(const QString& s) {
    QString o;
    for (QChar c : s) { if (c == '(' || c == ')' || c == '\\') o += '\\'; o += c; }
    return o;
}

QByteArray build(const QList<PageSpec>& pages) {
    using namespace folio;
    fz_context* ctx = baseContext();
    QByteArray out;
    pdf_document* pdf = nullptr;
    fz_buffer* ob = fz_new_buffer(ctx, 1 << 16);
    fz_output* fo = nullptr;
    pdf_obj *font = nullptr, *res = nullptr;
    fz_font* f = nullptr;
    fz_try(ctx) {
        pdf = pdf_create_document(ctx);
        f = fz_new_base14_font(ctx, "Helvetica");
        font = pdf_add_simple_font(ctx, pdf, f, PDF_SIMPLE_ENCODING_LATIN);
        for (const auto& ps : pages) {
            QString cs = "BT /F1 12 Tf 18 TL 72 " + QString::number(ps.h - 72) + " Td\n";
            for (const auto& l : ps.lines) cs += "(" + esc(l) + ") Tj T*\n";
            cs += "ET\n";
            QByteArray cb = cs.toLatin1();
            fz_buffer* buf = fz_new_buffer_from_copied_data(ctx, reinterpret_cast<const unsigned char*>(cb.constData()), size_t(cb.size()));
            res = pdf_new_dict(ctx, pdf, 1);
            pdf_obj* fd = pdf_dict_put_dict(ctx, res, PDF_NAME(Font), 1);
            pdf_dict_puts(ctx, fd, "F1", font);
            pdf_obj* po = nullptr;
            fz_try(ctx) {
                po = pdf_add_page(ctx, pdf, fz_make_rect(0, 0, float(ps.w), float(ps.h)), ps.rotate, res, buf);
                pdf_insert_page(ctx, pdf, -1, po);
            }
            fz_always(ctx) { pdf_drop_obj(ctx, po); pdf_drop_obj(ctx, res); res = nullptr; fz_drop_buffer(ctx, buf); }
            fz_catch(ctx) fz_rethrow(ctx);
        }
        fo = fz_new_output_with_buffer(ctx, ob);
        pdf_write_options w = pdf_default_write_options;
        w.do_compress = 1;
        pdf_write_document(ctx, pdf, fo, &w);
        fz_close_output(ctx, fo);
        unsigned char* d = nullptr;
        size_t n = fz_buffer_storage(ctx, ob, &d);
        out = QByteArray(reinterpret_cast<const char*>(d), qsizetype(n));
    }
    fz_always(ctx) { fz_drop_output(ctx, fo); fz_drop_buffer(ctx, ob); pdf_drop_obj(ctx, font); fz_drop_font(ctx, f); pdf_drop_document(ctx, pdf); }
    fz_catch(ctx) { throw PdfError(fz_caught_message(ctx)); }
    return out;
}

QByteArray simple(int pages, int extra) {
    QList<PageSpec> l;
    for (int i = 0; i < pages; ++i) {
        PageSpec p;
        p.lines << QStringLiteral("Page %1 of %2").arg(i + 1).arg(pages);
        for (int k = 0; k < extra; ++k) p.lines << QStringLiteral("Line %1 lorem ipsum dolor sit amet consectetur").arg(k + 1);
        l << p;
    }
    return build(l);
}

QString writeTemp(const QByteArray& data, const QString& name) {
    static QTemporaryDir dir;
    QString path = dir.filePath(name);
    QFile f(path);
    f.open(QIODevice::WriteOnly);
    f.write(data);
    return path;
}

folio::PdfDoc* open(const QByteArray& data) {
    QString err;
    return folio::PdfDoc::openData(data, {}, &err);
}

} // namespace testpdf

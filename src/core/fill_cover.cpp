#include "core/fill_cover.h"
#include <algorithm>
#include <cmath>

namespace folio::fill {

BoxChoice boxAt(const QPointF& p, const QVector<Area>& areas, const QVector<TextLine>& lines, const CoverStyle& st) {
    for (int i = 0; i < areas.size(); ++i) {
        const Area& a = areas[i];
        if (a.kind == AreaKind::Checkbox) continue;
        if (p.x() >= a.rect.left() && p.x() <= a.rect.right() && p.y() >= a.rect.top() - 2 && p.y() <= a.rect.bottom() + 2)
            return {a.rect, std::min(st.fontSize, std::max(7.0, a.rect.height() * 0.7)), i};
    }
    for (const auto& l : lines) {
        if (p.y() >= l.box.top() - 2 && p.y() <= l.box.bottom() + 2) {
            double fs = std::max(7.0, l.box.height() / 1.17);
            double h = std::max(fs * 1.45, l.box.height());
            return {QRectF(p.x(), l.box.top(), 180, h), fs, -1};
        }
    }
    double h = st.fontSize * 1.45;
    return {QRectF(p.x(), p.y() - h / 2, 180, h), st.fontSize, -1};
}
double fitFontSize(const QString& text, double width, double wanted) {
    if (text.isEmpty()) return wanted;
    double fits = (width - 4) / (text.size() * 0.55);
    return std::max(std::min(6.0, wanted), std::min(wanted, fits));
}
QRectF growToText(const QRectF& r, const QString& text, double fs) {
    int perLine = std::max(1, int((r.width() - 4) / (fs * 0.55)));
    int lines = 0;
    for (const auto& l : text.split('\n')) lines += std::max(1, int(std::ceil(double(l.size()) / perLine)));
    double h = lines > 1 ? std::max(r.height(), lines * fs * 1.3 + 4) : r.height();
    return QRectF(r.left(), r.top(), r.width(), h);
}

namespace {
fz_rect toFz(const QRectF& r) { return fz_make_rect(float(r.left()), float(r.top()), float(r.right()), float(r.bottom())); }
void style(fz_context* ctx, pdf_annot* a, const QString& text, const QRectF& rect, const CoverStyle& st) {
    float col[3] = {float(st.color.redF()), float(st.color.greenF()), float(st.color.blueF())};
    pdf_set_annot_rect(ctx, a, toFz(rect));
    pdf_set_annot_contents(ctx, a, text.toUtf8().constData());
    pdf_set_annot_default_appearance(ctx, a, "Helv", float(st.fontSize), 3, col);
    pdf_set_annot_border_width(ctx, a, 0);
    pdf_set_annot_quadding(ctx, a, 0);
    pdf_dirty_annot(ctx, a);
    pdf_update_annot(ctx, a);
}
pdf_annot* findAnnot(fz_context* ctx, pdf_page* pg, qint64 id) {
    for (pdf_annot* a = pdf_first_annot(ctx, pg); a; a = pdf_next_annot(ctx, a))
        if (pdf_to_num(ctx, pdf_annot_obj(ctx, a)) == id) return a;
    return nullptr;
}
}

qint64 addCoverText(PdfDoc& d, int page, const QRectF& rect, const QString& text, const CoverStyle& st) {
    qint64 id = 0;
    QRectF box = growToText(rect, text, st.fontSize);
    d.edit(QObject::tr("Type text"), [&] {
        PdfDoc::PageRef pr(d, page);
        guard(d.ctx(), [&] {
            fz_context* ctx = d.ctx();
            pdf_annot* a = pdf_create_annot(ctx, pr.pdfPage(), PDF_ANNOT_FREE_TEXT);
            fz_try(ctx) {
                style(ctx, a, text, box, st);
                pdf_dict_puts_drop(ctx, pdf_annot_obj(ctx, a), "Subj", pdf_new_text_string(ctx, "FolioCover"));
                id = pdf_to_num(ctx, pdf_annot_obj(ctx, a));
            }
            fz_always(ctx) pdf_drop_annot(ctx, a);
            fz_catch(ctx) fz_rethrow(ctx);
        });
    }, {page});
    return id;
}

QList<qint64> addCoverTexts(PdfDoc& d, const QList<CoverAdd>& items, const QString& label) {
    QList<qint64> ids;
    QList<int> pages;
    d.edit(label, [&] {
        for (const auto& it : items) {
            QRectF box = growToText(it.rect, it.text, it.style.fontSize);
            PdfDoc::PageRef pr(d, it.page);
            guard(d.ctx(), [&] {
                fz_context* ctx = d.ctx();
                pdf_annot* a = pdf_create_annot(ctx, pr.pdfPage(), PDF_ANNOT_FREE_TEXT);
                fz_try(ctx) {
                    style(ctx, a, it.text, box, it.style);
                    pdf_dict_puts_drop(ctx, pdf_annot_obj(ctx, a), "Subj", pdf_new_text_string(ctx, "FolioCover"));
                    ids << pdf_to_num(ctx, pdf_annot_obj(ctx, a));
                }
                fz_always(ctx) pdf_drop_annot(ctx, a);
                fz_catch(ctx) fz_rethrow(ctx);
            });
            if (!pages.contains(it.page)) pages << it.page;
        }
    }, pages);
    return ids;
}

QVector<CoverItem> coverTexts(const PdfDoc& d, int page) {
    QVector<CoverItem> out;
    PdfDoc::PageRef pr(d, page);
    guard(d.ctx(), [&] {
        fz_context* ctx = d.ctx();
        for (pdf_annot* a = pdf_first_annot(ctx, pr.pdfPage()); a; a = pdf_next_annot(ctx, a)) {
            if (pdf_annot_type(ctx, a) != PDF_ANNOT_FREE_TEXT) continue;
            fz_rect r = pdf_bound_annot(ctx, a);
            out.push_back({pdf_to_num(ctx, pdf_annot_obj(ctx, a)), QRectF(r.x0, r.y0, r.x1 - r.x0, r.y1 - r.y0), qs(pdf_annot_contents(ctx, a))});
        }
    });
    return out;
}
void updateCoverText(PdfDoc& d, int page, qint64 id, const QString& text, const QRectF& rect, const CoverStyle& st) {
    d.edit(QObject::tr("Edit text"), [&] {
        PdfDoc::PageRef pr(d, page);
        guard(d.ctx(), [&] {
            if (pdf_annot* a = findAnnot(d.ctx(), pr.pdfPage(), id)) style(d.ctx(), a, text, growToText(rect, text, st.fontSize), st);
        });
    }, {page});
}
void deleteAnnotation(PdfDoc& d, int page, qint64 id) {
    d.edit(QObject::tr("Delete"), [&] {
        PdfDoc::PageRef pr(d, page);
        guard(d.ctx(), [&] { if (pdf_annot* a = findAnnot(d.ctx(), pr.pdfPage(), id)) pdf_delete_annot(d.ctx(), pr.pdfPage(), a); });
    }, {page});
}

} // namespace folio::fill

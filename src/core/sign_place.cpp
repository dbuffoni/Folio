#include "core/sign_place.h"
#include <QBuffer>
#include <QLocale>
#include <QRegularExpression>
#include <QTransform>
#include <algorithm>
#include <cmath>

namespace folio::sign {

QString dateText(const QDate& d, DateFormat f) {
    switch (f) {
    case DateFormat::Iso: return d.toString("yyyy-MM-dd");
    case DateFormat::Dmy: return d.toString("dd/MM/yyyy");
    case DateFormat::Mdy: return d.toString("MM/dd/yyyy");
    case DateFormat::Long: return QLocale::c().toString(d, "d MMMM yyyy");
    }
    return {};
}

double predominantTextSize(const PdfDoc& d, int page) {
    QVector<double> h;
    for (const auto& l : d.textLines(page)) if (!l.chars.isEmpty()) h << l.box.height();
    if (h.size() < 3) return 12;
    std::sort(h.begin(), h.end());
    double lineH = h[h.size() / 2];
    return std::clamp(lineH / 1.17, 6.0, 36.0);
}
double defaultHeight(Kind k, double body, double pct) {
    double f = body / 12.0 * pct / 100.0;
    double base = k == Kind::Signature ? 40 : k == Kind::Initials ? 28 : k == Kind::Date ? 14 : 30;
    double lo = k == Kind::Date ? 7 : 14, hi = k == Kind::Date ? 36 : 160;
    return std::clamp(base * f, lo, hi);
}
QRectF rectAround(const QSizeF& art, double height, const QPointF& at, const QSizeF& page) {
    double w = art.width() * height / std::max(1.0, art.height());
    double h = height;
    if (w > page.width()) { h *= page.width() / w; w = page.width(); }
    if (h > page.height()) { w *= page.height() / h; h = page.height(); }
    QRectF r(at.x() - w / 2, at.y() - h / 2, w, h);
    r.moveLeft(std::clamp(r.left(), 0.0, page.width() - w));
    r.moveTop(std::clamp(r.top(), 0.0, page.height() - h));
    return r;
}
QList<int> parsePageList(const QString& text, int n) {
    QSet<int> s;
    for (const auto& part : text.split(',', Qt::SkipEmptyParts)) {
        static const QRegularExpression re("^\\s*(\\d+)\\s*(?:-\\s*(\\d+)\\s*)?$");
        auto m = re.match(part);
        if (!m.hasMatch()) return {};
        int a = m.captured(1).toInt(), b = m.captured(2).isEmpty() ? a : m.captured(2).toInt();
        if (a > b) std::swap(a, b);
        for (int p = a; p <= b; ++p) if (p >= 1 && p <= n) s.insert(p - 1);
    }
    QList<int> l = s.values();
    std::sort(l.begin(), l.end());
    return l;
}

namespace {
QByteArray num(double v) { return QByteArray::number(v, 'f', 3); }
QByteArray color(const QColor& c, bool stroke) {
    return num(c.redF()) + " " + num(c.greenF()) + " " + num(c.blueF()) + (stroke ? " RG\n" : " rg\n");
}
QByteArray pathOps(const QPainterPath& p) {
    QByteArray o;
    for (int i = 0; i < p.elementCount(); ++i) {
        auto e = p.elementAt(i);
        if (e.type == QPainterPath::MoveToElement) o += num(e.x) + " " + num(e.y) + " m\n";
        else if (e.type == QPainterPath::LineToElement) o += num(e.x) + " " + num(e.y) + " l\n";
        else if (e.type == QPainterPath::CurveToElement) {
            auto c2 = p.elementAt(i + 1), q = p.elementAt(i + 2);
            o += num(e.x) + " " + num(e.y) + " " + num(c2.x) + " " + num(c2.y) + " " + num(q.x) + " " + num(q.y) + " c\n";
            i += 2;
        }
    }
    return o;
}

/// Creates the annotation dictionary + form XObject. Runs inside edit() and guard().
pdf_obj* createStamp(PdfDoc& d, const Art& art, const Place& pl, const QString& name, const QString& contents) {
    fz_context* ctx = d.ctx();
    pdf_document* doc = d.pdf();
    const double w = pl.rect.width(), h = pl.rect.height();
    // local (y-up, origin bottom-left of the unrotated box) -> page space -> PDF user space
    QPointF c = pl.rect.center();
    QTransform t;
    t.translate(c.x(), c.y());
    t.rotate(pl.rotation);
    t.scale(1, -1);
    t.translate(-w / 2, -h / 2);
    QTransform full = t * d.pageToPdf(pl.page);
    QRectF bbox = full.mapRect(QRectF(0, 0, w, h));

    QByteArray content;
    pdf_obj* res = pdf_new_dict(ctx, doc, 2);
    pdf_obj* xo = nullptr;
    pdf_obj* annot = nullptr;
    pdf_obj* imgObj = nullptr;
    fz_buffer* buf = nullptr;
    fz_image* image = nullptr;
    fz_try(ctx) {
        if (art.isRaster()) {
            QByteArray png;
            QBuffer b(&png); b.open(QIODevice::WriteOnly);
            art.raster.save(&b, "PNG");
            fz_buffer* pb = fz_new_buffer_from_copied_data(ctx, reinterpret_cast<const unsigned char*>(png.constData()), size_t(png.size()));
            fz_try(ctx) image = fz_new_image_from_buffer(ctx, pb);
            fz_always(ctx) fz_drop_buffer(ctx, pb);
            fz_catch(ctx) fz_rethrow(ctx);
            imgObj = pdf_add_image(ctx, doc, image);
            pdf_obj* xd = pdf_dict_put_dict(ctx, res, PDF_NAME(XObject), 1);
            pdf_dict_puts(ctx, xd, "Im0", imgObj);
            content = "q " + num(w) + " 0 0 " + num(h) + " 0 0 cm /Im0 Do Q\n";
        } else {
            double sx = w / std::max(0.001, art.size.width()), sy = h / std::max(0.001, art.size.height());
            content = "q 1 J 1 j " + num(sx) + " 0 0 " + num(-sy) + " 0 " + num(h) + " cm\n";
            for (const auto& s : art.shapes) {
                content += color(s.color, !s.fill);
                if (!s.fill) content += num(s.width) + " w\n";
                content += pathOps(s.path);
                content += s.fill ? "f\n" : "S\n";
            }
            content += "Q\n";
        }
        buf = fz_new_buffer_from_copied_data(ctx, reinterpret_cast<const unsigned char*>(content.constData()), size_t(content.size()));
        fz_matrix m = fz_make_matrix(float(full.m11()), float(full.m12()), float(full.m21()), float(full.m22()), float(full.dx()), float(full.dy()));
        xo = pdf_new_xobject(ctx, doc, fz_make_rect(0, 0, float(w), float(h)), m, res, buf);

        pdf_obj* pageObj = pdf_lookup_page_obj(ctx, doc, pl.page);
        pdf_obj* annots = pdf_dict_get(ctx, pageObj, PDF_NAME(Annots));
        if (!annots) annots = pdf_dict_put_array(ctx, pageObj, PDF_NAME(Annots), 4);
        annot = pdf_add_new_dict(ctx, doc, 10);
        pdf_dict_put(ctx, annot, PDF_NAME(Type), PDF_NAME(Annot));
        pdf_dict_put(ctx, annot, PDF_NAME(Subtype), PDF_NAME(Stamp));
        pdf_dict_put_rect(ctx, annot, PDF_NAME(Rect), fz_make_rect(float(bbox.left()), float(bbox.top()), float(bbox.right()), float(bbox.bottom())));
        pdf_dict_put_int(ctx, annot, PDF_NAME(F), 4);
        pdf_dict_put_text_string(ctx, annot, PDF_NAME(Contents), contents.toUtf8().constData());
        pdf_dict_put_name(ctx, annot, PDF_NAME(Name), name.toUtf8().constData());
        QString nm = QString("folio-%1-%2").arg(name.toLower()).arg(pdf_to_num(ctx, annot));
        pdf_dict_puts_drop(ctx, annot, "NM", pdf_new_text_string(ctx, nm.toUtf8().constData()));
        pdf_obj* pref = pdf_new_indirect(ctx, doc, pdf_to_num(ctx, pageObj), 0);
        pdf_dict_put_drop(ctx, annot, PDF_NAME(P), pref);
        pdf_obj* ap = pdf_dict_put_dict(ctx, annot, PDF_NAME(AP), 1);
        pdf_dict_put(ctx, ap, PDF_NAME(N), xo);
        pdf_array_push(ctx, annots, annot);
    }
    fz_always(ctx) {
        pdf_drop_obj(ctx, res); pdf_drop_obj(ctx, xo); pdf_drop_obj(ctx, imgObj);
        fz_drop_buffer(ctx, buf); fz_drop_image(ctx, image);
    }
    fz_catch(ctx) { pdf_drop_obj(ctx, annot); fz_rethrow(ctx); }
    return annot;
}
} // namespace

QList<qint64> placeStamps(PdfDoc& d, const Art& art, const QList<Place>& places, const QString& name, const QString& contents, const QString& label) {
    QList<qint64> ids;
    QList<int> pages;
    for (auto& p : places) if (!pages.contains(p.page)) pages << p.page;
    d.edit(label, [&] {
        for (const auto& p : places) {
            guard(d.ctx(), [&] {
                pdf_obj* a = createStamp(d, art, p, name, contents);
                ids << pdf_to_num(d.ctx(), a);
                pdf_drop_obj(d.ctx(), a);
            });
        }
    }, pages);
    return ids;
}
qint64 placeStamp(PdfDoc& d, const Art& art, const Place& p, const QString& name, const QString& contents, const QString& label) {
    auto ids = placeStamps(d, art, {p}, name, contents, label);
    return ids.isEmpty() ? 0 : ids.first();
}

QList<StampInfo> stampsOnPage(const PdfDoc& d, int page) {
    QList<StampInfo> out;
    PdfDoc::PageRef pr(d, page);
    fz_context* ctx = pr.ctx;
    guard(ctx, [&] {
        for (pdf_annot* a = pdf_first_annot(ctx, pr.pdfPage()); a; a = pdf_next_annot(ctx, a)) {
            if (pdf_annot_type(ctx, a) != PDF_ANNOT_STAMP) continue;
            StampInfo s;
            s.id = pdf_to_num(ctx, pdf_annot_obj(ctx, a));
            s.page = page;
            fz_rect r = pdf_bound_annot(ctx, a);
            s.rect = QRectF(r.x0, r.y0, r.x1 - r.x0, r.y1 - r.y0);
            s.name = qs(pdf_to_name(ctx, pdf_dict_get(ctx, pdf_annot_obj(ctx, a), PDF_NAME(Name))));
            s.contents = qs(pdf_annot_contents(ctx, a));
            out << s;
        }
    });
    return out;
}

} // namespace folio::sign

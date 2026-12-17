#include "core/view_docprops.h"
#include <QFileInfo>
#include <QSet>
#include <cmath>

namespace folio::view {
QString pdfDateToText(const QString& raw) {
    QString s = raw; if (s.startsWith("D:")) s = s.mid(2);
    if (s.size() < 4) return raw;
    auto part = [&](int pos, int len, const QString& def) { return s.size() >= pos + len ? s.mid(pos, len) : def; };
    QString out = part(0, 4, "") + "-" + part(4, 2, "01") + "-" + part(6, 2, "01");
    if (s.size() >= 10) out += " " + part(8, 2, "00") + ":" + part(10, 2, "00") + ":" + part(12, 2, "00");
    return out;
}

QString formatSize(const QSizeF& pts, const QString& unit) {
    auto fmt = [&](double v) {
        if (unit == "in") return QString::number(v / 72.0, 'f', 2);
        if (unit == "pt") return QString::number(v, 'f', 0);
        return QString::number(v * 25.4 / 72.0, 'f', 0);
    };
    const QString u = unit == "in" ? "in" : (unit == "pt" ? "pt" : "mm");
    QString name;
    struct P { const char* n; double w, h; };
    static const P papers[] = {{"A3", 841.89, 1190.55}, {"A4", 595.276, 841.89}, {"A5", 419.53, 595.276}, {"Letter", 612, 792}, {"Legal", 612, 1008}};
    const double a = std::min(pts.width(), pts.height()), b = std::max(pts.width(), pts.height());
    for (const P& p : papers) if (std::abs(a - p.w) < 2.5 && std::abs(b - p.h) < 2.5) { name = QString(" (%1)").arg(p.n); break; }
    return QStringLiteral("%1 × %2 %3%4").arg(fmt(pts.width()), fmt(pts.height()), u, name);
}

namespace {
struct Scan {
    fz_context* ctx; pdf_document* pdf;
    QSet<int> seenObjs, seenFonts;
    QVector<FontEntry> fonts;

    void font(pdf_obj* f) {
        int num = pdf_to_num(ctx, f);
        if (num > 0) { if (seenFonts.contains(num)) return; seenFonts.insert(num); }
        FontEntry e;
        QString base = qs(pdf_to_name(ctx, pdf_dict_get(ctx, f, PDF_NAME(BaseFont))));
        e.type = qs(pdf_to_name(ctx, pdf_dict_get(ctx, f, PDF_NAME(Subtype))));
        pdf_obj* desc = pdf_dict_get(ctx, f, PDF_NAME(FontDescriptor));
        if (e.type == "Type0") {
            pdf_obj* df = pdf_array_get(ctx, pdf_dict_get(ctx, f, PDF_NAME(DescendantFonts)), 0);
            if (df) { desc = pdf_dict_get(ctx, df, PDF_NAME(FontDescriptor)); e.type = "Type0 / " + qs(pdf_to_name(ctx, pdf_dict_get(ctx, df, PDF_NAME(Subtype)))); }
        }
        if (desc) e.embedded = pdf_dict_get(ctx, desc, PDF_NAME(FontFile)) || pdf_dict_get(ctx, desc, PDF_NAME(FontFile2)) || pdf_dict_get(ctx, desc, PDF_NAME(FontFile3));
        e.subset = base.size() > 7 && base[6] == '+';
        e.name = e.subset ? base.mid(7) : base;
        if (e.name.isEmpty()) e.name = QStringLiteral("(unnamed)");
        fonts.push_back(e);
    }
    void resources(pdf_obj* res, int depth) {
        if (!res || depth > 6) return;
        pdf_obj* fd = pdf_dict_get(ctx, res, PDF_NAME(Font));
        for (int i = 0, n = pdf_dict_len(ctx, fd); i < n; ++i) font(pdf_dict_get_val(ctx, fd, i));
        pdf_obj* xo = pdf_dict_get(ctx, res, PDF_NAME(XObject));
        for (int i = 0, n = pdf_dict_len(ctx, xo); i < n; ++i) {
            pdf_obj* x = pdf_dict_get_val(ctx, xo, i);
            int num = pdf_to_num(ctx, x);
            if (num > 0) { if (seenObjs.contains(num)) continue; seenObjs.insert(num); }
            if (pdf_name_eq(ctx, pdf_dict_get(ctx, x, PDF_NAME(Subtype)), PDF_NAME(Form))) resources(pdf_dict_get(ctx, x, PDF_NAME(Resources)), depth + 1);
        }
    }
};
}

DocProps gatherProps(PdfDoc& doc, const QString& pathForSize) {
    DocProps p;
    p.info = doc.info();
    p.pages = doc.pageCount();
    if (!pathForSize.isEmpty() && QFileInfo::exists(pathForSize)) p.fileSize = QFileInfo(pathForSize).size();
    fz_context* ctx = doc.ctx();
    auto meta = [&](const char* k) { char buf[256] = {0}; fz_try(ctx) fz_lookup_metadata(ctx, doc.doc(), k, buf, sizeof buf); fz_catch(ctx) buf[0] = 0; return qs(buf); };
    p.created = pdfDateToText(meta("info:CreationDate"));
    p.modified = pdfDateToText(meta("info:ModDate"));
    if (p.info.encrypted) {
        try {
            guard(ctx, [&] {
                p.encryption = QStringLiteral("%1, %2-bit").arg(qs(pdf_crypt_method(ctx, doc.pdf()->crypt)), QString::number(pdf_crypt_length(ctx, doc.pdf()->crypt)));
                p.printAllowed = pdf_has_permission(ctx, doc.pdf(), FZ_PERMISSION_PRINT);
                p.copyAllowed = pdf_has_permission(ctx, doc.pdf(), FZ_PERMISSION_COPY);
                p.editAllowed = pdf_has_permission(ctx, doc.pdf(), FZ_PERMISSION_EDIT);
            });
        } catch (const PdfError&) { p.encryption = QStringLiteral("Encrypted"); }
    }
    // sizes: group consecutive identical sizes' counts (all pages), first page of each size
    QVector<SizeGroup> groups;
    for (int i = 0; i < p.pages; ++i) {
        QSizeF s = doc.pageSize(i);
        bool found = false;
        for (auto& g : groups) if (std::abs(g.size.width() - s.width()) < 1 && std::abs(g.size.height() - s.height()) < 1) { ++g.count; found = true; break; }
        if (!found) groups.push_back({s, 1, i});
    }
    p.sizes = groups;
    // fonts
    Scan sc{ctx, doc.pdf(), {}, {}, {}};
    try {
        guard(ctx, [&] {
            for (int i = 0; i < p.pages; ++i) {
                pdf_obj* po = pdf_lookup_page_obj(ctx, doc.pdf(), i);
                sc.resources(pdf_dict_get_inheritable(ctx, po, PDF_NAME(Resources)), 0);
            }
        });
    } catch (const PdfError&) {}
    p.fonts = sc.fonts;
    std::sort(p.fonts.begin(), p.fonts.end(), [](const FontEntry& a, const FontEntry& b) { return a.name.compare(b.name, Qt::CaseInsensitive) < 0; });
    return p;
}
}

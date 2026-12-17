#include "core/annotate_model.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QUuid>
#include <algorithm>
#include <cmath>
#include <map>

namespace folio::annot {

const char* const kClipboardMime = "application/x-folio-annotations";

// ------------------------------------------------------------------ helpers
namespace {
fz_rect toFz(const QRectF& r) { return fz_make_rect(float(r.left()), float(r.top()), float(r.right()), float(r.bottom())); }
QRectF fromFz(fz_rect r) { return QRectF(r.x0, r.y0, r.x1 - r.x0, r.y1 - r.y0).normalized(); }
fz_point toFz(const QPointF& p) { return fz_make_point(float(p.x()), float(p.y())); }
QPointF fromFz(fz_point p) { return {p.x, p.y}; }

QColor readColor(int n, const float c[4]) {
    if (n == 1) return QColor::fromRgbF(c[0], c[0], c[0]);
    if (n == 3) return QColor::fromRgbF(c[0], c[0 + 1], c[2]);
    if (n == 4) return QColor::fromCmykF(c[0], c[1], c[2], c[3]);
    return {};
}
void rgb(const QColor& c, float out[3]) { out[0] = float(c.redF()); out[1] = float(c.greenF()); out[2] = float(c.blueF()); }

QString hex(const QColor& c) { return c.isValid() ? c.name(QColor::HexRgb) : QString(); }

Type fromMu(int t) {
    switch (t) {
    case PDF_ANNOT_HIGHLIGHT: return Type::Highlight;
    case PDF_ANNOT_UNDERLINE: return Type::Underline;
    case PDF_ANNOT_STRIKE_OUT: return Type::StrikeOut;
    case PDF_ANNOT_SQUIGGLY: return Type::Squiggly;
    case PDF_ANNOT_TEXT: return Type::Text;
    case PDF_ANNOT_FREE_TEXT: return Type::FreeText;
    case PDF_ANNOT_SQUARE: return Type::Square;
    case PDF_ANNOT_CIRCLE: return Type::Circle;
    case PDF_ANNOT_LINE: return Type::Line;
    case PDF_ANNOT_POLY_LINE: return Type::PolyLine;
    case PDF_ANNOT_POLYGON: return Type::Polygon;
    case PDF_ANNOT_INK: return Type::Ink;
    case PDF_ANNOT_STAMP: return Type::Stamp;
    case PDF_ANNOT_LINK: return Type::Link;
    default: return Type::Other;
    }
}
int toMu(Type t) {
    switch (t) {
    case Type::Highlight: return PDF_ANNOT_HIGHLIGHT;
    case Type::Underline: return PDF_ANNOT_UNDERLINE;
    case Type::StrikeOut: return PDF_ANNOT_STRIKE_OUT;
    case Type::Squiggly: return PDF_ANNOT_SQUIGGLY;
    case Type::Text: return PDF_ANNOT_TEXT;
    case Type::FreeText: return PDF_ANNOT_FREE_TEXT;
    case Type::Square: return PDF_ANNOT_SQUARE;
    case Type::Circle: return PDF_ANNOT_CIRCLE;
    case Type::Line: return PDF_ANNOT_LINE;
    case Type::PolyLine: return PDF_ANNOT_POLY_LINE;
    case Type::Polygon: return PDF_ANNOT_POLYGON;
    case Type::Ink: return PDF_ANNOT_INK;
    case Type::Stamp: return PDF_ANNOT_STAMP;
    default: return PDF_ANNOT_UNKNOWN;
    }
}

pdf_annot* findAnnot(fz_context* c, pdf_page* pp, int num) {
    for (pdf_annot* a = pdf_first_annot(c, pp); a; a = pdf_next_annot(c, a))
        if (pdf_to_num(c, pdf_annot_obj(c, a)) == num) return a;
    return nullptr;
}

// ---- free text fonts
struct FtFont { std::string base14; QString file; };
FtFont ftFontFor(const Spec& s) {
    const QString& f = s.font;
    bool b = s.bold, i = s.italic;
    if (f.startsWith(QLatin1String("Liberation"))) {
        QString fam = f.contains("Serif") ? "Serif" : f.contains("Mono") ? "Mono" : "Sans";
        QString st = b && i ? "BoldItalic" : b ? "Bold" : i ? "Italic" : "Regular";
        return {{}, liberationDir() + "/Liberation" + fam + "-" + st + ".ttf"};
    }
    if (f.startsWith(QLatin1String("Times"))) return {b && i ? "Times-BoldItalic" : b ? "Times-Bold" : i ? "Times-Italic" : "Times-Roman", {}};
    if (f.startsWith(QLatin1String("Courier"))) return {b && i ? "Courier-BoldOblique" : b ? "Courier-Bold" : i ? "Courier-Oblique" : "Courier", {}};
    return {b && i ? "Helvetica-BoldOblique" : b ? "Helvetica-Bold" : i ? "Helvetica-Oblique" : "Helvetica", {}};
}
const char* daName(const Spec& s) {
    bool b = s.bold, i = s.italic;
    if (s.font.contains("Times") || s.font.contains("Serif")) return b && i ? "TiBI" : b ? "TiBo" : i ? "TiIt" : "TiRo";
    if (s.font.contains("Courier") || s.font.contains("Mono")) return b && i ? "CoBO" : b ? "CoBo" : i ? "CoOb" : "Cour";
    return b && i ? "HeBO" : b ? "HeBo" : i ? "HeOb" : "Helv";
}

QByteArray latin1(const QString& s) {
    QByteArray out;
    for (QChar ch : s) {
        ushort u = ch.unicode();
        if (u == 0x2019 || u == 0x2018) out += '\'';
        else if (u == 0x201C || u == 0x201D) out += '"';
        else if (u == 0x2013 || u == 0x2014) out += '-';
        else if (u == 0x20AC) out += char(0x80);
        else out += u < 256 ? char(u) : '?';
    }
    return out;
}
QByteArray pdfString(const QByteArray& b) {
    QByteArray o = "(";
    for (uchar ch : b) {
        if (ch == '(' || ch == ')' || ch == '\\') { o += '\\'; o += char(ch); }
        else if (ch < 32 || ch > 126) o += QByteArray("\\") + QByteArray::number(ch, 8).rightJustified(3, '0');
        else o += char(ch);
    }
    return o + ")";
}
QByteArray num_(double v) { return QByteArray::number(v, 'f', 3); }

// Wrap `text` into lines no wider than `maxW` using the font's advances.
QStringList wrap(fz_context* c, fz_font* font, const QString& text, double size, double maxW) {
    auto width = [&](const QString& s) {
        double w = 0;
        for (QChar ch : s) { int g = fz_encode_character(c, font, ch.unicode()); w += fz_advance_glyph(c, font, g, 0) * size; }
        return w;
    };
    QStringList out;
    for (const QString& para : text.split('\n')) {
        QString line;
        const QStringList words = para.split(' ');
        for (const QString& w : words) {
            QString cand = line.isEmpty() ? w : line + ' ' + w;
            if (width(cand) <= maxW || line.isEmpty()) {
                line = cand;
                while (width(line) > maxW && line.size() > 1) {            // break a too-long word
                    int k = line.size() - 1;
                    while (k > 1 && width(line.left(k)) > maxW) --k;
                    out << line.left(k);
                    line = line.mid(k);
                }
            } else { out << line; line = w; }
        }
        out << line;
    }
    return out;
}

std::map<pdf_document*, std::map<QString, int>>& fontCache() { static std::map<pdf_document*, std::map<QString, int>> m; return m; }

pdf_obj* freeTextFontObj(fz_context* c, pdf_document* doc, const Spec& s, fz_font** metrics) {
    FtFont ff = ftFontFor(s);
    QString key = ff.file.isEmpty() ? QString::fromStdString(ff.base14) : ff.file;
    *metrics = ff.file.isEmpty() ? fz_new_base14_font(c, ff.base14.c_str()) : fz_new_font_from_file(c, nullptr, ff.file.toUtf8().constData(), 0, 0);
    auto& cache = fontCache()[doc];
    auto it = cache.find(key);
    if (it != cache.end()) {                       // validate the cached object (undo reopens the file)
        pdf_obj* o = nullptr; bool ok = false;
        fz_try(c) {
            if (it->second < pdf_xref_len(c, doc)) {
                o = pdf_load_object(c, doc, it->second);
                ok = pdf_is_dict(c, o) && pdf_dict_get(c, o, PDF_NAME(Type)) == PDF_NAME(Font);
            }
        }
        fz_always(c) pdf_drop_obj(c, o);
        fz_catch(c) ok = false;
        if (ok) return pdf_new_indirect(c, doc, it->second, 0);
    }
    pdf_obj* fo = nullptr;
    if (ff.file.isEmpty()) {
        fo = pdf_new_dict(c, doc, 5);
        fz_try(c) {
            pdf_dict_put(c, fo, PDF_NAME(Type), PDF_NAME(Font));
            pdf_dict_put(c, fo, PDF_NAME(Subtype), PDF_NAME(Type1));
            pdf_dict_put_name(c, fo, PDF_NAME(BaseFont), ff.base14.c_str());
            pdf_dict_put(c, fo, PDF_NAME(Encoding), PDF_NAME(WinAnsiEncoding));
            fo = pdf_add_object_drop(c, doc, fo);
        }
        fz_catch(c) { pdf_drop_obj(c, fo); fz_rethrow(c); }
    } else {
        fo = pdf_add_simple_font(c, doc, *metrics, PDF_SIMPLE_ENCODING_LATIN);
    }
    cache[key] = pdf_to_num(c, fo);
    return fo;
}

void writeFreeText(PdfDoc& d, int page, pdf_page* pp, pdf_annot* a, const Spec& s) {
    fz_context* c = d.ctx();
    pdf_document* doc = d.pdf();
    pdf_obj* obj = pdf_annot_obj(c, a);
    QTransform p2p = d.pageToPdf(page);
    QRectF pr = p2p.mapRect(s.rect);
    const double W = s.rect.width(), H = s.rect.height();
    pdf_dict_put_rect(c, obj, PDF_NAME(Rect), toFz(pr));
    pdf_dict_put_text_string(c, obj, PDF_NAME(Contents), s.contents.toUtf8().constData());
    pdf_dict_put_int(c, obj, PDF_NAME(Q), s.align);
    pdf_dict_put_int(c, obj, PDF_NAME(F), 4);
    if (s.fill.isValid()) { float col[3]; rgb(s.fill, col); pdf_obj* arr = pdf_new_array(c, doc, 3); for (float v : col) pdf_array_push_real(c, arr, v); pdf_dict_put_drop(c, obj, PDF_NAME(C), arr); }
    else pdf_dict_del(c, obj, PDF_NAME(C));
    float tc[3]; rgb(s.color, tc);
    const QByteArray da = QByteArray("/") + daName(s) + " " + num_(s.fontSize) + " Tf " + num_(tc[0]) + " " + num_(tc[1]) + " " + num_(tc[2]) + " rg";
    pdf_dict_put_text_string(c, obj, PDF_NAME(DA), da.constData());
    pdf_dict_puts_drop(c, obj, "FolioFont", pdf_new_text_string(c, (s.font + "|" + (s.bold ? "b" : "") + (s.italic ? "i" : "")).toUtf8().constData()));
    pdf_dict_put_real(c, obj, PDF_NAME(CA), s.opacity);
    pdf_obj* bs = pdf_dict_put_dict(c, obj, PDF_NAME(BS), 2);
    pdf_dict_put_real(c, bs, PDF_NAME(W), s.border ? std::max(0.25, s.width) : 0);
    pdf_dict_put(c, bs, PDF_NAME(S), PDF_NAME(S));

    // appearance stream
    fz_font* metrics = nullptr;
    pdf_obj* fontObj = nullptr;
    fz_buffer* buf = nullptr; pdf_obj* res = nullptr; pdf_obj* xo = nullptr;
    fz_try(c) {
        fontObj = freeTextFontObj(c, doc, s, &metrics);
        const double pad = 3 + (s.border ? s.width : 0), line = s.fontSize * 1.2;
        const QStringList lines = wrap(c, metrics, s.contents, s.fontSize, std::max(1.0, W - 2 * pad));
        QByteArray cs = "q\n";
        if (s.fill.isValid()) cs += num_(s.fill.redF()) + " " + num_(s.fill.greenF()) + " " + num_(s.fill.blueF()) + " rg 0 0 " + num_(W) + " " + num_(H) + " re f\n";
        if (s.border && s.width > 0) cs += num_(tc[0]) + " " + num_(tc[1]) + " " + num_(tc[2]) + " RG " + num_(s.width) + " w " + num_(s.width / 2) + " " + num_(s.width / 2) + " " + num_(W - s.width) + " " + num_(H - s.width) + " re S\n";
        if (s.opacity < 1) cs = "/GS0 gs\n" + cs;
        cs += num_(pad) + " " + num_(pad) + " " + num_(std::max(1.0, W - 2 * pad)) + " " + num_(std::max(1.0, H - 2 * pad)) + " re W n\n";
        cs += "BT /F1 " + num_(s.fontSize) + " Tf " + num_(tc[0]) + " " + num_(tc[1]) + " " + num_(tc[2]) + " rg\n";
        double y = H - pad - s.fontSize * 0.9;
        for (const QString& ln : lines) {
            double lw = 0;
            for (QChar ch : ln) lw += fz_advance_glyph(c, metrics, fz_encode_character(c, metrics, ch.unicode()), 0) * s.fontSize;
            double x = s.align == 1 ? (W - lw) / 2 : s.align == 2 ? W - pad - lw : pad;
            cs += "1 0 0 1 " + num_(x) + " " + num_(y) + " Tm " + pdfString(latin1(ln)) + " Tj\n";
            y -= line;
        }
        cs += "ET\nQ\n";
        buf = fz_new_buffer_from_copied_data(c, reinterpret_cast<const unsigned char*>(cs.constData()), size_t(cs.size()));
        res = pdf_new_dict(c, doc, 3);
        pdf_obj* fd = pdf_dict_put_dict(c, res, PDF_NAME(Font), 1);
        pdf_dict_puts(c, fd, "F1", fontObj);
        if (s.opacity < 1) {
            pdf_obj* eg = pdf_dict_put_dict(c, res, PDF_NAME(ExtGState), 1);
            pdf_obj* g = pdf_dict_puts_dict(c, eg, "GS0", 2);
            pdf_dict_put_real(c, g, PDF_NAME(CA), s.opacity);
            pdf_dict_put_real(c, g, PDF_NAME(ca), s.opacity);
        }
        QTransform lin = p2p; lin.setMatrix(lin.m11(), lin.m12(), 0, lin.m21(), lin.m22(), 0, 0, 0, 1);
        fz_matrix m = fz_make_matrix(float(lin.m11()), float(lin.m12()), float(lin.m21()), float(lin.m22()), 0, 0);
        xo = pdf_new_xobject(c, doc, fz_make_rect(0, 0, float(W), float(H)), m, res, buf);
        pdf_obj* ap = pdf_new_dict(c, doc, 1);
        pdf_dict_put_drop(c, obj, PDF_NAME(AP), ap);
        pdf_dict_put(c, ap, PDF_NAME(N), xo);
    }
    fz_always(c) { pdf_drop_obj(c, xo); pdf_drop_obj(c, res); pdf_drop_obj(c, fontObj); fz_drop_buffer(c, buf); fz_drop_font(c, metrics); }
    fz_catch(c) fz_rethrow(c);
    Q_UNUSED(pp)
}

void applyBorder(fz_context* c, pdf_annot* a, const Spec& s) {
    pdf_set_annot_border_width(c, a, float(s.width));
    pdf_clear_annot_border_dash(c, a);
    if (s.dash == Dash::Solid) pdf_set_annot_border_style(c, a, PDF_BORDER_STYLE_SOLID);
    else {
        pdf_set_annot_border_style(c, a, PDF_BORDER_STYLE_DASHED);
        double w = std::max(1.0, s.width);
        if (s.dash == Dash::Dashed) { pdf_add_annot_border_dash_item(c, a, float(3 * w)); pdf_add_annot_border_dash_item(c, a, float(2 * w)); }
        else { pdf_add_annot_border_dash_item(c, a, float(w)); pdf_add_annot_border_dash_item(c, a, float(1.5 * w)); }
    }
}

QRectF inflated(const QRectF& r, double m) { return r.adjusted(-m, -m, m, m); }

void applySpec(PdfDoc& d, int page, pdf_page* pp, pdf_annot* a, const Spec& s, bool isNew) {
    fz_context* c = d.ctx();
    if (s.type == Type::FreeText) { writeFreeText(d, page, pp, a, s); }
    else {
        const float op = float(s.opacity);
        float col[3];
        switch (s.type) {
        case Type::Highlight: case Type::Underline: case Type::StrikeOut: case Type::Squiggly: {
            pdf_clear_annot_quad_points(c, a);
            QRectF bb;
            for (const QPolygonF& q : s.quads) {
                if (q.size() < 4) continue;
                fz_quad fq{toFz(q[0]), toFz(q[1]), toFz(q[2]), toFz(q[3])};
                pdf_add_annot_quad_point(c, a, fq);
                bb = bb.united(q.boundingRect());
            }
            rgb(s.color, col); pdf_set_annot_color(c, a, 3, col);
            pdf_set_annot_opacity(c, a, op);
            break;
        }
        case Type::Text:
            pdf_set_annot_rect(c, a, toFz(QRectF(s.rect.topLeft(), QSizeF(20, 20))));
            pdf_set_annot_icon_name(c, a, s.icon.toUtf8().constData());
            rgb(s.color, col); pdf_set_annot_color(c, a, 3, col);
            pdf_set_annot_opacity(c, a, op);
            break;
        case Type::Square: case Type::Circle:
            pdf_dict_dels(c, pdf_annot_obj(c, a), "RD");
            pdf_set_annot_rect(c, a, toFz(s.rect));
            rgb(s.color, col); pdf_set_annot_color(c, a, 3, col);
            if (s.fill.isValid()) { rgb(s.fill, col); pdf_set_annot_interior_color(c, a, 3, col); } else pdf_set_annot_interior_color(c, a, 0, col);
            applyBorder(c, a, s);
            pdf_set_annot_opacity(c, a, op);
            break;
        case Type::Line: {
            if (s.points.size() >= 2) {
                                pdf_set_annot_line(c, a, toFz(s.points[0]), toFz(s.points[1]));
            }
            pdf_set_annot_line_ending_styles(c, a, pdf_line_ending(s.lineStart), pdf_line_ending(s.lineEnd));
            rgb(s.color, col); pdf_set_annot_color(c, a, 3, col);
            applyBorder(c, a, s);
            pdf_set_annot_opacity(c, a, op);
            break;
        }
        case Type::PolyLine: case Type::Polygon: {
            QPolygonF pg(s.points);
            Q_UNUSED(pg)
            pdf_clear_annot_vertices(c, a);
            for (const QPointF& p : s.points) pdf_add_annot_vertex(c, a, toFz(p));
            if (s.type == Type::PolyLine) pdf_set_annot_line_ending_styles(c, a, pdf_line_ending(s.lineStart), pdf_line_ending(s.lineEnd));
            rgb(s.color, col); pdf_set_annot_color(c, a, 3, col);
            if (s.fill.isValid()) { rgb(s.fill, col); pdf_set_annot_interior_color(c, a, 3, col); }
            applyBorder(c, a, s);
            pdf_set_annot_opacity(c, a, op);
            break;
        }
        case Type::Ink: {
            QRectF bb;
            pdf_clear_annot_ink_list(c, a);
            for (const auto& st : s.strokes) {
                if (st.isEmpty()) continue;
                pdf_add_annot_ink_list_stroke(c, a);
                for (const QPointF& p : st) { pdf_add_annot_ink_list_stroke_vertex(c, a, toFz(p)); bb = bb.united(QRectF(p, QSizeF(0.01, 0.01))); }
            }
            Q_UNUSED(bb)
            rgb(s.color, col); pdf_set_annot_color(c, a, 3, col);
            pdf_set_annot_border_width(c, a, float(s.width));
            pdf_set_annot_opacity(c, a, op);
            break;
        }
        default:
            if (pdf_annot_has_rect(c, a) && !s.rect.isNull()) pdf_set_annot_rect(c, a, toFz(s.rect));
            break;
        }
        if (s.type != Type::Other && s.type != Type::Stamp) pdf_set_annot_contents(c, a, s.contents.toUtf8().constData());
        else if (!s.contents.isNull()) pdf_set_annot_contents(c, a, s.contents.toUtf8().constData());
    }
    const QByteArray au = s.author.toUtf8();
    if (!au.isEmpty()) pdf_set_annot_author(c, a, au.constData());
    pdf_obj* obj = pdf_annot_obj(c, a);
    if (isNew) {
        pdf_set_annot_creation_date(c, a, (s.created.isValid() ? s.created : QDateTime::currentDateTime()).toSecsSinceEpoch());
        const QByteArray nm = (s.name.isEmpty() ? QStringLiteral("folio-") + QUuid::createUuid().toString(QUuid::WithoutBraces) : s.name).toUtf8();
        pdf_dict_puts_drop(c, obj, "NM", pdf_new_text_string(c, nm.constData()));
    }
    pdf_set_annot_modification_date(c, a, QDateTime::currentSecsSinceEpoch());
    if (s.type != Type::FreeText) pdf_update_annot(c, a);
}

Spec readAnnot(PdfDoc& d, int page, pdf_annot* a) {
    fz_context* c = d.ctx();
    Spec s;
    s.page = page;
    pdf_obj* obj = pdf_annot_obj(c, a);
    s.objNum = pdf_to_num(c, obj);
    int mt = pdf_annot_type(c, a);
    s.type = fromMu(mt);
    if (s.type == Type::Other) s.subtype = qs(pdf_string_from_annot_type(c, pdf_annot_type(c, a)));
    s.rect = fromFz(pdf_annot_has_rect(c, a) ? pdf_annot_rect(c, a) : pdf_bound_annot(c, a));
    int n = 0; float col[4] = {0, 0, 0, 0};
    pdf_annot_color(c, a, &n, col);
    QColor cc = readColor(n, col);
    if (cc.isValid()) s.color = cc;
    else if (s.type == Type::Square || s.type == Type::Circle || s.type == Type::Line || s.type == Type::Ink) s.color = Qt::black;
    s.opacity = pdf_annot_opacity(c, a);
    s.contents = qs(pdf_annot_contents(c, a));
    s.author = qs(pdf_annot_author(c, a));
    if (pdf_obj* nm = pdf_dict_gets(c, obj, "NM")) s.name = qs(pdf_to_text_string(c, nm));
    if (int64_t t = pdf_annot_modification_date(c, a)) s.modified = QDateTime::fromSecsSinceEpoch(t);
    if (int64_t t = pdf_annot_creation_date(c, a)) s.created = QDateTime::fromSecsSinceEpoch(t);
    s.locked = (pdf_annot_flags(c, a) & PDF_ANNOT_IS_LOCKED) != 0;
    if (pdf_annot_has_border(c, a) || s.type == Type::Square || s.type == Type::Circle || s.type == Type::Line) {
        s.width = pdf_annot_border_width(c, a);
        if (s.width <= 0 && s.type != Type::FreeText) s.width = std::max(0.0, double(pdf_annot_border(c, a)));
        if (pdf_annot_border_style(c, a) == PDF_BORDER_STYLE_DASHED) {
            double d0 = pdf_annot_border_dash_count(c, a) > 0 ? pdf_annot_border_dash_item(c, a, 0) : 3;
            s.dash = d0 <= std::max(1.0, s.width) * 1.1 ? Dash::Dotted : Dash::Dashed;
        }
    }
    switch (s.type) {
    case Type::Highlight: case Type::Underline: case Type::StrikeOut: case Type::Squiggly: {
        int nq = pdf_annot_quad_point_count(c, a);
        for (int i = 0; i < nq; ++i) { fz_quad q = pdf_annot_quad_point(c, a, i); s.quads << QPolygonF({fromFz(q.ul), fromFz(q.ur), fromFz(q.ll), fromFz(q.lr)}); }
        break;
    }
    case Type::Text: { s.icon = qs(pdf_annot_icon_name(c, a)); break; }
    case Type::Square: case Type::Circle: case Type::Polygon: case Type::PolyLine: case Type::Line: {
        if ((s.type == Type::Square || s.type == Type::Circle)) if (pdf_obj* rd = pdf_dict_gets(c, obj, "RD"); rd && pdf_array_len(c, rd) == 4) {
            // RD insets the visible rectangle from /Rect (page space approximation: values are in PDF space, symmetric)
            double l = pdf_to_real(c, pdf_array_get(c, rd, 0)), t = pdf_to_real(c, pdf_array_get(c, rd, 1)), r = pdf_to_real(c, pdf_array_get(c, rd, 2)), b = pdf_to_real(c, pdf_array_get(c, rd, 3));
            double dx = (d.pageRotation(page) % 180) ? t : l, dx2 = (d.pageRotation(page) % 180) ? b : r, dy = (d.pageRotation(page) % 180) ? l : t, dy2 = (d.pageRotation(page) % 180) ? r : b;
            s.rect.adjust(dx, dy, -dx2, -dy2);
        }
        n = 0; pdf_annot_interior_color(c, a, &n, col);
        s.fill = readColor(n, col);
        if (s.type == Type::Line) {
            fz_point p0, p1; pdf_annot_line(c, a, &p0, &p1);
            s.points << fromFz(p0) << fromFz(p1);
        }
        if (s.type == Type::Line || s.type == Type::PolyLine) {
            pdf_line_ending e0, e1; pdf_annot_line_ending_styles(c, a, &e0, &e1);
            s.lineStart = e0; s.lineEnd = e1;
        }
        if (s.type == Type::PolyLine || s.type == Type::Polygon) {
            int nv = pdf_annot_vertex_count(c, a);
            for (int i = 0; i < nv; ++i) s.points << fromFz(pdf_annot_vertex(c, a, i));
        }
        break;
    }
    case Type::Ink: {
        int ns = pdf_annot_ink_list_count(c, a);
        for (int i = 0; i < ns; ++i) {
            QVector<QPointF> st;
            int nv = pdf_annot_ink_list_stroke_count(c, a, i);
            for (int k = 0; k < nv; ++k) st << fromFz(pdf_annot_ink_list_stroke_vertex(c, a, i, k));
            s.strokes << st;
        }
        break;
    }
    case Type::FreeText: {
        const char* fn = nullptr; float fs = 12; int nc = 0; float dc[4] = {0, 0, 0, 0};
        pdf_annot_default_appearance(c, a, &fn, &fs, &nc, dc);
        s.fontSize = fs > 0 ? fs : 12;
        QColor tc = readColor(nc, dc);
        s.color = tc.isValid() ? tc : QColor(Qt::black);
        const QString f = qs(fn);
        if (f.startsWith("Ti")) s.font = "Times"; else if (f.startsWith("Co")) s.font = "Courier"; else s.font = "Helvetica";
        s.bold = f.size() >= 4 && (f.contains("Bo") || f.endsWith("BO") || f.endsWith("BI"));
        s.italic = f.contains("Ob") || f.contains("It") || f.endsWith("BO") || f.endsWith("BI");
        if (pdf_obj* ff = pdf_dict_gets(c, obj, "FolioFont")) {
            const QString v = qs(pdf_to_text_string(c, ff));
            const QStringList parts = v.split('|');
            if (parts.size() == 2) { s.font = parts[0]; s.bold = parts[1].contains('b'); s.italic = parts[1].contains('i'); }
        }
        s.align = pdf_annot_quadding(c, a);
        n = 0; pdf_annot_color(c, a, &n, col);
        s.fill = readColor(n, col);
        pdf_obj* bs = pdf_dict_get(c, obj, PDF_NAME(BS));
        double bw = bs ? pdf_dict_get_real(c, bs, PDF_NAME(W)) : 0;
        s.border = bw > 0; s.width = bw > 0 ? bw : 1;
        s.rect = fromFz(pdf_annot_rect(c, a));
        break;
    }
    default: break;
    }
    if (s.type == Type::Text) s.rect = fromFz(pdf_annot_rect(c, a));
    return s;
}

QVector<Spec> readLinks(PdfDoc& d, int page, pdf_page* pp) {
    fz_context* c = d.ctx();
    QVector<Spec> out;
    pdf_obj* arr = pdf_dict_get(c, pp->obj, PDF_NAME(Annots));
    if (!arr) return out;
    const QVector<LinkInfo> infos = d.links(page);
    QTransform t = d.pdfToPage(page);
    for (int i = 0; i < pdf_array_len(c, arr); ++i) {
        pdf_obj* o = pdf_array_get(c, arr, i);
        if (pdf_dict_get(c, o, PDF_NAME(Subtype)) != PDF_NAME(Link)) continue;
        Spec s; s.type = Type::Link; s.page = page; s.objNum = pdf_to_num(c, o);
        s.rect = t.mapRect(fromFz(pdf_dict_get_rect(c, o, PDF_NAME(Rect))));
        for (const LinkInfo& li : infos) {
            if (qAbs(li.rect.left() - s.rect.left()) < 0.6 && qAbs(li.rect.top() - s.rect.top()) < 0.6 && qAbs(li.rect.width() - s.rect.width()) < 0.6) {
                s.uri = li.uri; s.destPage = li.external() ? -1 : li.page; break;
            }
        }
        s.color = QColor(0, 102, 204);
        out << s;
    }
    return out;
}

Spec createLink(PdfDoc& d, int page, pdf_page* pp, const Spec& s) {
    fz_context* c = d.ctx();
    QByteArray uri = s.destPage >= 0 ? QByteArray("#page=") + QByteArray::number(s.destPage + 1) : s.uri.toUtf8();
    fz_link* l = pdf_create_link(c, pp, toFz(s.rect), uri.constData());
    Q_UNUSED(l)
    pdf_obj* arr = pdf_dict_get(c, pp->obj, PDF_NAME(Annots));
    Spec r = s;
    r.page = page;
    r.objNum = pdf_to_num(c, pdf_array_get(c, arr, pdf_array_len(c, arr) - 1));
    return r;
}

void deleteLink(fz_context* c, pdf_page* pp, int num) {
    pdf_obj* arr = pdf_dict_get(c, pp->obj, PDF_NAME(Annots));
    for (int i = 0; arr && i < pdf_array_len(c, arr); ++i)
        if (pdf_to_num(c, pdf_array_get(c, arr, i)) == num) { pdf_array_delete(c, arr, i); return; }
}

bool isLinkNum(fz_context* c, pdf_page* pp, int num) {
    pdf_obj* arr = pdf_dict_get(c, pp->obj, PDF_NAME(Annots));
    for (int i = 0; arr && i < pdf_array_len(c, arr); ++i) {
        pdf_obj* o = pdf_array_get(c, arr, i);
        if (pdf_to_num(c, o) == num) return pdf_dict_get(c, o, PDF_NAME(Subtype)) == PDF_NAME(Link);
    }
    return false;
}
} // namespace

// ------------------------------------------------------------------ Spec
bool isMarkup(Type t) { return t == Type::Highlight || t == Type::Underline || t == Type::StrikeOut || t == Type::Squiggly; }
bool isShape(Type t) { return t == Type::Square || t == Type::Circle || t == Type::Line || t == Type::PolyLine || t == Type::Polygon; }
static const char* const kKeys[] = {"highlight", "underline", "strikeout", "squiggly", "text", "freetext", "square", "circle", "line", "polyline", "polygon", "ink", "link", "stamp", "other"};
const char* typeKey(Type t) { return kKeys[int(t)]; }
Type typeFromKey(const QString& k) { for (int i = 0; i <= int(Type::Other); ++i) if (k == kKeys[i]) return Type(i); return Type::Other; }

bool Spec::canResize() const { return !isMarkup(type) && type != Type::Text && !locked; }
bool Spec::canRotate() const { return (type == Type::Line || type == Type::PolyLine || type == Type::Polygon || type == Type::Ink || type == Type::Square || type == Type::Circle) && !locked; }

Spec Spec::transformed(const QTransform& t) const {
    Spec s = *this;
    s.rect = t.mapRect(rect);
    for (auto& q : s.quads) q = t.map(q);
    for (auto& p : s.points) p = t.map(p);
    for (auto& st : s.strokes) for (auto& p : st) p = t.map(p);
    return s;
}

static QJsonArray ptsJson(const QVector<QPointF>& v) { QJsonArray a; for (auto& p : v) { a << p.x(); a << p.y(); } return a; }
static QVector<QPointF> ptsFrom(const QJsonArray& a) { QVector<QPointF> v; for (int i = 0; i + 1 < a.size(); i += 2) v << QPointF(a[i].toDouble(), a[i + 1].toDouble()); return v; }

QJsonObject Spec::toJson() const {
    QJsonObject o;
    o["type"] = typeKey(type); o["subtype"] = subtype;
    o["rect"] = QJsonArray{rect.x(), rect.y(), rect.width(), rect.height()};
    QJsonArray qs_; for (auto& q : quads) qs_ << ptsJson(q); o["quads"] = qs_;
    o["points"] = ptsJson(points);
    QJsonArray ss; for (auto& st : strokes) ss << ptsJson(st); o["strokes"] = ss;
    o["color"] = hex(color); o["fill"] = hex(fill);
    o["opacity"] = opacity; o["width"] = width; o["dash"] = int(dash);
    o["ls"] = lineStart; o["le"] = lineEnd;
    o["contents"] = contents; o["author"] = author; o["icon"] = icon;
    o["font"] = font; o["bold"] = bold; o["italic"] = italic; o["size"] = fontSize; o["align"] = align; o["border"] = border;
    o["uri"] = uri; o["destPage"] = destPage;
    return o;
}
Spec Spec::fromJson(const QJsonObject& o) {
    Spec s;
    s.type = typeFromKey(o["type"].toString()); s.subtype = o["subtype"].toString();
    QJsonArray r = o["rect"].toArray();
    if (r.size() == 4) s.rect = QRectF(r[0].toDouble(), r[1].toDouble(), r[2].toDouble(), r[3].toDouble());
    for (auto q : o["quads"].toArray()) s.quads << QPolygonF(ptsFrom(q.toArray()));
    s.points = ptsFrom(o["points"].toArray());
    for (auto st : o["strokes"].toArray()) s.strokes << ptsFrom(st.toArray());
    s.color = QColor(o["color"].toString()); s.fill = QColor(o["fill"].toString());
    s.opacity = o["opacity"].toDouble(1); s.width = o["width"].toDouble(1); s.dash = Dash(o["dash"].toInt());
    s.lineStart = o["ls"].toInt(); s.lineEnd = o["le"].toInt();
    s.contents = o["contents"].toString(); s.author = o["author"].toString(); s.icon = o["icon"].toString("Comment");
    s.font = o["font"].toString("Helvetica"); s.bold = o["bold"].toBool(); s.italic = o["italic"].toBool();
    s.fontSize = o["size"].toDouble(12); s.align = o["align"].toInt(); s.border = o["border"].toBool();
    s.uri = o["uri"].toString(); s.destPage = o["destPage"].toInt(-1);
    return s;
}

QByteArray toClipboard(const QVector<Spec>& specs) {
    QJsonArray a; for (const Spec& s : specs) a << s.toJson();
    return QJsonDocument(QJsonObject{{"folio-annotations", a}}).toJson(QJsonDocument::Compact);
}
QVector<Spec> fromClipboard(const QByteArray& data) {
    QVector<Spec> out;
    const QJsonDocument j = QJsonDocument::fromJson(data);
    for (auto v : j.object()["folio-annotations"].toArray()) out << Spec::fromJson(v.toObject());
    return out;
}

static void rdp(const QVector<QPointF>& p, int a, int b, double eps, QVector<bool>& keep) {
    double dmax = 0; int idx = -1;
    QPointF A = p[a], B = p[b]; QPointF ab = B - A; double l2 = ab.x() * ab.x() + ab.y() * ab.y();
    for (int i = a + 1; i < b; ++i) {
        double d;
        if (l2 <= 0) d = std::hypot(p[i].x() - A.x(), p[i].y() - A.y());
        else d = std::abs((p[i].x() - A.x()) * ab.y() - (p[i].y() - A.y()) * ab.x()) / std::sqrt(l2);
        if (d > dmax) { dmax = d; idx = i; }
    }
    if (idx >= 0 && dmax > eps) { keep[idx] = true; rdp(p, a, idx, eps, keep); rdp(p, idx, b, eps, keep); }
}
QVector<QPointF> smoothStroke(const QVector<QPointF>& pts, double eps, int rounds) {
    if (pts.size() < 3) return pts;
    QVector<bool> keep(pts.size(), false);
    keep[0] = keep[pts.size() - 1] = true;
    rdp(pts, 0, int(pts.size()) - 1, eps, keep);
    QVector<QPointF> v;
    for (int i = 0; i < pts.size(); ++i) if (keep[i]) v << pts[i];
    for (int r = 0; r < rounds && v.size() > 2; ++r) {
        QVector<QPointF> n; n << v.first();
        for (int i = 0; i + 1 < v.size(); ++i) {
            QPointF a = v[i], b = v[i + 1];
            n << a * 0.75 + b * 0.25 << a * 0.25 + b * 0.75;
        }
        n << v.last();
        v = n;
    }
    return v;
}

QVector<QPolygonF> quadsFromRects(const QVector<QRectF>& rects) {
    QVector<QPolygonF> out;
    for (const QRectF& r : rects) out << QPolygonF({r.topLeft(), r.topRight(), r.bottomLeft(), r.bottomRight()});
    return out;
}

QStringList freeTextFamilies() { return {"Helvetica", "Times", "Courier", "Liberation Sans", "Liberation Serif", "Liberation Mono"}; }

QString liberationDir() {
    static QString dir;
    if (!dir.isEmpty()) return dir;
    QStringList cand;
    if (qEnvironmentVariableIsSet("FOLIO_FONT_DIR")) cand << qEnvironmentVariable("FOLIO_FONT_DIR");
    const QString app = QCoreApplication::applicationDirPath();
    cand << app + "/../share/folio/fonts/liberation" << app + "/../share/folio/fonts" << app + "/../assets/fonts/liberation"
         << QFileInfo(QString::fromUtf8(__FILE__)).dir().absoluteFilePath("../../assets/fonts/liberation");
    for (const QString& c : cand) if (QFileInfo::exists(c + "/LiberationSans-Regular.ttf")) return dir = QDir::cleanPath(c);
    return dir = cand.last();
}

QString defaultAuthor() {
    for (const char* v : {"USER", "USERNAME", "LOGNAME"}) { QString u = qEnvironmentVariable(v); if (!u.isEmpty()) return u; }
    return QStringLiteral("user");
}

// ------------------------------------------------------------------ services
QVector<Spec> list(PdfDoc& d, int page) {
    QVector<Spec> out;
    fz_context* c = d.ctx();
    PdfDoc::PageRef ref(d, page);
    pdf_page* pp = ref.pdfPage();
    guard(c, [&] {
        for (pdf_annot* a = pdf_first_annot(c, pp); a; a = pdf_next_annot(c, a)) {
            int t = pdf_annot_type(c, a);
            if (t == PDF_ANNOT_POPUP || t == PDF_ANNOT_WIDGET || t == PDF_ANNOT_LINK) continue;
            out << readAnnot(d, page, a);
        }
        out << readLinks(d, page, pp);
    });
    return out;
}

QVector<Spec> add(PdfDoc& d, int page, const QVector<Spec>& specs, const QString& label) {
    QVector<Spec> result;
    d.edit(label, [&] {
        result.clear();
        fz_context* c = d.ctx();
        PdfDoc::PageRef ref(d, page);
        pdf_page* pp = ref.pdfPage();
        guard(c, [&] {
            for (const Spec& s : specs) {
                if (s.type == Type::Link) { result << createLink(d, page, pp, s); continue; }
                int mt = toMu(s.type);
                if (mt == PDF_ANNOT_UNKNOWN) continue;
                pdf_annot* a = pdf_create_annot(c, pp, (enum pdf_annot_type)mt);
                applySpec(d, page, pp, a, s, true);
                Spec r = s; r.page = page; r.objNum = pdf_to_num(c, pdf_annot_obj(c, a));
                result << r;
            }
        });
    }, {page});
    return result;
}

QVector<Spec> update(PdfDoc& d, const QVector<Spec>& specs, const QString& label) {
    QVector<Spec> result;
    QList<int> pages;
    for (const Spec& s : specs) if (!pages.contains(s.page)) pages << s.page;
    d.edit(label, [&] {
        result.clear();
        fz_context* c = d.ctx();
        for (const Spec& s : specs) {
            PdfDoc::PageRef ref(d, s.page);
            pdf_page* pp = ref.pdfPage();
            guard(c, [&] {
                if (s.type == Type::Link) {
                    deleteLink(c, pp, s.objNum);
                    result << createLink(d, s.page, pp, s);
                    return;
                }
                pdf_annot* a = findAnnot(c, pp, s.objNum);
                if (!a) throw PdfError("annotation not found");
                applySpec(d, s.page, pp, a, s, false);
                result << s;
            });
        }
    }, pages);
    return result;
}

void remove(PdfDoc& d, const QVector<Ref>& refs, const QString& label) {
    QList<int> pages;
    for (const Ref& r : refs) if (!pages.contains(r.page)) pages << r.page;
    d.edit(label, [&] {
        fz_context* c = d.ctx();
        for (const Ref& r : refs) {
            PdfDoc::PageRef ref(d, r.page);
            pdf_page* pp = ref.pdfPage();
            guard(c, [&] {
                if (isLinkNum(c, pp, r.objNum)) { deleteLink(c, pp, r.objNum); return; }
                if (pdf_annot* a = findAnnot(c, pp, r.objNum)) pdf_delete_annot(c, pp, a);
            });
        }
    }, pages);
}

void reorder(PdfDoc& d, const QVector<Ref>& refs, ZOrder op, const QString& label) {
    if (refs.isEmpty()) return;
    const int page = refs.first().page;
    d.edit(label, [&] {
        fz_context* c = d.ctx();
        PdfDoc::PageRef ref(d, page);
        pdf_page* pp = ref.pdfPage();
        guard(c, [&] {
            pdf_obj* arr = pdf_dict_get(c, pp->obj, PDF_NAME(Annots));
            if (!arr) return;
            const int n = pdf_array_len(c, arr);
            QVector<int> nums;                         // object numbers in current order
            for (int i = 0; i < n; ++i) nums << pdf_to_num(c, pdf_array_get(c, arr, i));
            QVector<int> sel;
            for (const Ref& r : refs) if (r.page == page) sel << r.objNum;
            QVector<int> order = nums;
            auto isSel = [&](int v) { return sel.contains(v); };
            if (op == ZOrder::ToFront || op == ZOrder::ToBack) {
                QVector<int> a, b;
                for (int v : order) (isSel(v) ? a : b) << v;
                order = op == ZOrder::ToFront ? b + a : a + b;
            } else if (op == ZOrder::Forward) {
                for (int i = int(order.size()) - 2; i >= 0; --i) if (isSel(order[i]) && !isSel(order[i + 1])) std::swap(order[i], order[i + 1]);
            } else {
                for (int i = 1; i < order.size(); ++i) if (isSel(order[i]) && !isSel(order[i - 1])) std::swap(order[i], order[i - 1]);
            }
            if (order == nums) return;
            pdf_obj* na = pdf_new_array(c, d.pdf(), n);
            fz_try(c) {
                for (int v : order) {
                    int idx = int(nums.indexOf(v));
                    pdf_array_push(c, na, pdf_array_get(c, arr, idx));
                }
                pdf_dict_put(c, pp->obj, PDF_NAME(Annots), na);
            }
            fz_always(c) pdf_drop_obj(c, na);
            fz_catch(c) fz_rethrow(c);
        });
    }, {page});
}

// ------------------------------------------------------------------ flatten
int flatten(PdfDoc& d, const QList<int>& pagesIn) {
    int count = 0;
    QList<int> pages = pagesIn;
    if (pages.isEmpty()) for (int i = 0; i < d.pageCount(); ++i) pages << i;
    d.edit(QStringLiteral("Flatten annotations"), [&] {
        count = 0;
        fz_context* c = d.ctx();
        pdf_document* doc = d.pdf();
        int serial = 0;
        for (int page : pages) {
            PdfDoc::PageRef ref(d, page);
            pdf_page* pp = ref.pdfPage();
            guard(c, [&] {
                QVector<int> nums;
                for (pdf_annot* a = pdf_first_annot(c, pp); a; a = pdf_next_annot(c, a)) {
                    int t = pdf_annot_type(c, a);
                    if (t == PDF_ANNOT_WIDGET || t == PDF_ANNOT_LINK) continue;
                    nums << pdf_to_num(c, pdf_annot_obj(c, a));
                }
                if (nums.isEmpty()) return;
                pdf_obj* pageobj = pp->obj;
                // resources: own copy of the (possibly inherited) dictionary, with an XObject sub-dictionary
                pdf_obj* res = pdf_dict_get(c, pageobj, PDF_NAME(Resources));
                if (!res) {
                    pdf_obj* inh = pdf_dict_get_inheritable(c, pageobj, PDF_NAME(Resources));
                    pdf_dict_put_drop(c, pageobj, PDF_NAME(Resources), inh ? pdf_copy_dict(c, inh) : pdf_new_dict(c, doc, 2));
                    res = pdf_dict_get(c, pageobj, PDF_NAME(Resources));
                }
                pdf_obj* xo = pdf_dict_get(c, res, PDF_NAME(XObject));
                if (!xo) xo = pdf_dict_put_dict(c, res, PDF_NAME(XObject), 8);
                QByteArray cs = "Q\nq\n";
                QVector<int> done;
                for (int num : nums) {
                    pdf_annot* a = findAnnot(c, pp, num);
                    if (!a) continue;
                    pdf_obj* aobj = pdf_annot_obj(c, a);
                    int flags = pdf_annot_flags(c, a);
                    if (flags & (PDF_ANNOT_IS_HIDDEN | PDF_ANNOT_IS_NO_VIEW)) { done << num; continue; }
                    if (pdf_annot_type(c, a) != PDF_ANNOT_FREE_TEXT) pdf_update_annot(c, a);
                    pdf_obj* ap = pdf_annot_ap(c, a);
                    if (!ap) continue;                      // nothing to draw: keep the annotation
                    fz_rect bbox = pdf_dict_get_rect(c, ap, PDF_NAME(BBox));
                    fz_matrix m = pdf_dict_get_matrix(c, ap, PDF_NAME(Matrix));
                    fz_rect tb = fz_transform_rect(bbox, m);
                    fz_rect rc = pdf_dict_get_rect(c, aobj, PDF_NAME(Rect));
                    float tw = tb.x1 - tb.x0, th = tb.y1 - tb.y0;
                    if (tw <= 0 || th <= 0) { done << num; continue; }
                    float sx = (rc.x1 - rc.x0) / tw, sy = (rc.y1 - rc.y0) / th;
                    float tx = rc.x0 - tb.x0 * sx, ty = rc.y0 - tb.y0 * sy;
                    const QByteArray nm = "FolioFlat" + QByteArray::number(++serial);
                    pdf_dict_puts(c, xo, nm.constData(), ap);
                    cs += num_(sx) + " 0 0 " + num_(sy) + " " + num_(tx) + " " + num_(ty) + " cm /" + nm + " Do\n";
                    cs += "Q\nq\n";
                    done << num;
                    ++count;
                }
                cs += "Q\n";
                // contents: q <old> Q <flattened annotations>
                pdf_obj* old = pdf_dict_get(c, pageobj, PDF_NAME(Contents));
                pdf_obj* arr = pdf_new_array(c, doc, 4);
                fz_try(c) {
                    auto addStream = [&](const QByteArray& b) {
                        fz_buffer* buf = fz_new_buffer_from_copied_data(c, reinterpret_cast<const unsigned char*>(b.constData()), size_t(b.size()));
                        pdf_obj* s = nullptr;
                        fz_try(c) s = pdf_add_stream(c, doc, buf, nullptr, 0);
                        fz_always(c) fz_drop_buffer(c, buf);
                        fz_catch(c) fz_rethrow(c);
                        pdf_array_push_drop(c, arr, s);
                    };
                    addStream("q\n");
                    if (old && pdf_is_array(c, old)) for (int i = 0; i < pdf_array_len(c, old); ++i) pdf_array_push(c, arr, pdf_array_get(c, old, i));
                    else if (old) pdf_array_push(c, arr, old);
                    addStream(cs);
                    pdf_dict_put(c, pageobj, PDF_NAME(Contents), arr);
                }
                fz_always(c) pdf_drop_obj(c, arr);
                fz_catch(c) fz_rethrow(c);
                for (int num : done) if (pdf_annot* a = findAnnot(c, pp, num)) pdf_delete_annot(c, pp, a);
            });
        }
    }, pages);
    return count;
}

QByteArray flattenedCopy(const QByteArray& pdf, QString* error) {
    QString err;
    std::unique_ptr<PdfDoc> doc(PdfDoc::openData(pdf, {}, &err));
    if (!doc) { if (error) *error = err; return {}; }
    try {
        flatten(*doc);
        return doc->toBytes({}, error);
    } catch (const std::exception& e) {
        if (error) *error = QString::fromUtf8(e.what());
        return {};
    }
}

} // namespace folio::annot

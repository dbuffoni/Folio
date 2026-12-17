#include <QMutexLocker>
#include "core/edit_content.h"
#include <QDebug>
#include <QFile>
#include <QImage>
#include <QtMath>
#include <cmath>
#include <cstring>

namespace folio::edit {

// ================================================================== tokenizer
static bool isWs(char c) { return c == ' ' || c == '\n' || c == '\r' || c == '\t' || c == '\f' || c == '\0'; }
static bool isDelim(char c) { return c == '(' || c == ')' || c == '<' || c == '>' || c == '[' || c == ']' || c == '{' || c == '}' || c == '/' || c == '%'; }

static int skipWs(const QByteArray& d, int i) {
    const int n = d.size();
    while (i < n) {
        if (isWs(d[i])) ++i;
        else if (d[i] == '%') { while (i < n && d[i] != '\n' && d[i] != '\r') ++i; }
        else break;
    }
    return i;
}

static int scanString(const QByteArray& d, int i) {      // d[i] == '('
    int depth = 0; const int n = d.size();
    for (; i < n; ++i) {
        if (d[i] == '\\') { ++i; continue; }
        if (d[i] == '(') ++depth;
        else if (d[i] == ')') { if (--depth == 0) return i + 1; }
    }
    return n;
}

// end of one complete token (arrays and dictionaries are returned whole)
static int scanToken(const QByteArray& d, int i) {
    const int n = d.size();
    char c = d[i];
    if (c == '(') return scanString(d, i);
    if (c == '/') { ++i; while (i < n && !isWs(d[i]) && !isDelim(d[i])) ++i; return i; }
    if (c == '[') {
        ++i;
        while (true) {
            i = skipWs(d, i);
            if (i >= n) return n;
            if (d[i] == ']') return i + 1;
            i = scanToken(d, i);
        }
    }
    if (c == '<') {
        if (i + 1 < n && d[i + 1] == '<') {
            i += 2;
            while (true) {
                i = skipWs(d, i);
                if (i >= n) return n;
                if (d[i] == '>' && i + 1 < n && d[i + 1] == '>') return i + 2;
                i = scanToken(d, i);
            }
        }
        while (i < n && d[i] != '>') ++i;
        return std::min(n, i + 1);
    }
    if (c == ']' || c == '>' || c == ')' || c == '{' || c == '}') return i + 1;
    while (i < n && !isWs(d[i]) && !isDelim(d[i])) ++i;
    return i;
}

static bool isOperand(const QByteArray& t) {
    if (t.isEmpty()) return false;
    char c = t[0];
    if (c == '/' || c == '(' || c == '<' || c == '[') return true;
    if ((c >= '0' && c <= '9') || c == '+' || c == '-' || c == '.') return true;
    return t == "true" || t == "false" || t == "null";
}

QVector<Op> parseContent(const QByteArray& d) {
    QVector<Op> ops;
    QList<QByteArray> args;
    int argStart = -1;
    const int n = d.size();
    int i = 0;
    while (true) {
        i = skipWs(d, i);
        if (i >= n) break;
        int e = scanToken(d, i);
        if (e <= i) e = i + 1;
        QByteArray tok = d.mid(i, e - i);
        if (isOperand(tok) || tok == "]" || tok == ">>") {
            if (args.isEmpty()) argStart = i;
            args << tok;
            i = e;
            continue;
        }
        Op op; op.name = tok; op.args = args;
        op.start = args.isEmpty() ? i : argStart; op.end = e;
        if (tok == "BI") {
            // key/value pairs until ID
            int j = e;
            QByteArray dict;
            while (true) {
                j = skipWs(d, j);
                if (j >= n) break;
                int je = scanToken(d, j);
                QByteArray t = d.mid(j, je - j);
                if (t == "ID") { j = je; break; }
                op.args << t; j = je;
            }
            if (j < n) ++j;   // single whitespace after ID
            int k = j;
            int endData = n, after = n;
            while (k < n) {
                int p = d.indexOf("EI", k);
                if (p < 0) break;
                bool before = p == 0 || isWs(d[p - 1]);
                bool aft = p + 2 >= n || isWs(d[p + 2]);
                if (before && aft) { endData = p; after = p + 2; break; }
                k = p + 2;
            }
            if (endData > j && isWs(d[endData - 1])) --endData;
            op.inlineData = d.mid(j, endData - j);
            op.end = after;
            i = after;
        } else {
            i = e;
        }
        ops << op;
        args.clear(); argStart = -1;
    }
    return ops;
}

QByteArray fmt(double v) {
    if (std::fabs(v) < 1e-9) return "0";
    QByteArray s = QByteArray::number(v, 'f', 4);
    if (s.contains('.')) { while (s.endsWith('0')) s.chop(1); if (s.endsWith('.')) s.chop(1); }
    return s;
}

QByteArray matrixOps(const QTransform& t) {
    return fmt(t.m11()) + ' ' + fmt(t.m12()) + ' ' + fmt(t.m21()) + ' ' + fmt(t.m22()) + ' ' + fmt(t.dx()) + ' ' + fmt(t.dy()) + " cm";
}

QByteArray pdfString(const QByteArray& b) {
    QByteArray o = "(";
    for (char c : b) {
        if (c == '(' || c == ')' || c == '\\') { o += '\\'; o += c; }
        else if (c == '\r') o += "\\r";
        else if (c == '\n') o += "\\n";
        else o += c;
    }
    return o + ')';
}
QByteArray pdfStringFromQ(const QString& s) { return pdfString(s.toLatin1()); }

// ================================================================== page content
static pdf_obj* pageObj(PdfDoc& d, int page) { return pdf_lookup_page_obj(d.ctx(), d.pdf(), page); }

QByteArray pageContent(PdfDoc& d, int page) {
    QMutexLocker docLock(&d.lock());   // the tile workers read the same document
    fz_context* c = d.ctx();
    QByteArray out;
    guard(c, [&] {
        pdf_obj* contents = pdf_dict_get(c, pageObj(d, page), PDF_NAME(Contents));
        auto addStream = [&](pdf_obj* s) {
            if (!pdf_is_stream(c, s)) return;
            fz_buffer* b = pdf_load_stream(c, s);
            unsigned char* data = nullptr;
            size_t len = fz_buffer_storage(c, b, &data);
            out.append(reinterpret_cast<const char*>(data), qsizetype(len));
            out.append('\n');
            fz_drop_buffer(c, b);
        };
        if (pdf_is_array(c, contents)) { int n = pdf_array_len(c, contents); for (int i = 0; i < n; ++i) addStream(pdf_array_get(c, contents, i)); }
        else addStream(contents);
    });
    return out;
}

static pdf_obj* addStreamObj(PdfDoc& d, const QByteArray& data) {
    fz_context* c = d.ctx();
    fz_buffer* b = fz_new_buffer_from_copied_data(c, reinterpret_cast<const unsigned char*>(data.constData()), size_t(data.size()));
    pdf_obj* o = nullptr;
    fz_try(c) o = pdf_add_stream(c, d.pdf(), b, nullptr, 0);
    fz_always(c) fz_drop_buffer(c, b);
    fz_catch(c) fz_rethrow(c);
    return o;
}

void setPageContent(PdfDoc& d, int page, const QByteArray& content) {
    fz_context* c = d.ctx();
    guard(c, [&] {
        pdf_obj* s = addStreamObj(d, content);
        fz_try(c) pdf_dict_put(c, pageObj(d, page), PDF_NAME(Contents), s);
        fz_always(c) pdf_drop_obj(c, s);
        fz_catch(c) fz_rethrow(c);
    });
}

void appendContent(PdfDoc& d, int page, const QByteArray& ops) {
    fz_context* c = d.ctx();
    guard(c, [&] {
        pdf_obj* po = pageObj(d, page);
        pdf_obj* old = pdf_dict_get(c, po, PDF_NAME(Contents));
        pdf_obj *pre = nullptr, *post = nullptr, *arr = nullptr;
        fz_try(c) {
            pre = addStreamObj(d, "q\n");
            post = addStreamObj(d, "Q\nq\n" + ops + "\nQ\n");
            arr = pdf_new_array(c, d.pdf(), 4);
            pdf_array_push(c, arr, pre);
            if (pdf_is_array(c, old)) { int n = pdf_array_len(c, old); for (int i = 0; i < n; ++i) pdf_array_push(c, arr, pdf_array_get(c, old, i)); }
            else if (old && !pdf_is_null(c, old)) pdf_array_push(c, arr, old);
            pdf_array_push(c, arr, post);
            pdf_dict_put(c, po, PDF_NAME(Contents), arr);
        }
        fz_always(c) { pdf_drop_obj(c, pre); pdf_drop_obj(c, post); pdf_drop_obj(c, arr); }
        fz_catch(c) fz_rethrow(c);
    });
}

QTransform upFrame(PdfDoc& d, int page) {
    double H = d.pageSize(page).height();
    return QTransform(1, 0, 0, -1, 0, H) * d.pageToPdf(page);
}
QPointF toUp(PdfDoc& d, int page, const QPointF& p) { return QPointF(p.x(), d.pageSize(page).height() - p.y()); }

// ================================================================== resources
pdf_obj* ownResources(PdfDoc& d, int page) {
    fz_context* c = d.ctx();
    pdf_obj* res = nullptr;
    guard(c, [&] {
        pdf_obj* po = pageObj(d, page);
        pdf_obj* own = pdf_dict_get(c, po, PDF_NAME(Resources));
        pdf_obj* src = own ? own : pdf_dict_get_inheritable(c, po, PDF_NAME(Resources));
        pdf_obj* copy = src && pdf_is_dict(c, src) ? pdf_copy_dict(c, src) : pdf_new_dict(c, d.pdf(), 4);
        fz_try(c) pdf_dict_put(c, po, PDF_NAME(Resources), copy);
        fz_always(c) pdf_drop_obj(c, copy);
        fz_catch(c) fz_rethrow(c);
        res = pdf_dict_get(c, po, PDF_NAME(Resources));
    });
    return res;
}

static pdf_obj* privateSubDict(fz_context* c, pdf_document* doc, pdf_obj* res, const char* category) {
    pdf_obj* key = pdf_new_name(c, category);
    pdf_obj* sub = nullptr;
    fz_try(c) {
        pdf_obj* cur = pdf_dict_get(c, res, key);
        pdf_obj* copy = cur && pdf_is_dict(c, cur) ? pdf_copy_dict(c, cur) : pdf_new_dict(c, doc, 4);
        fz_try(c) pdf_dict_put(c, res, key, copy);
        fz_always(c) pdf_drop_obj(c, copy);
        fz_catch(c) fz_rethrow(c);
        sub = pdf_dict_get(c, res, key);
    }
    fz_always(c) pdf_drop_obj(c, key);
    fz_catch(c) fz_rethrow(c);
    return sub;
}

QByteArray addResource(PdfDoc& d, int page, const char* category, const QByteArray& base, pdf_obj* obj) {
    fz_context* c = d.ctx();
    QByteArray name;
    pdf_obj* res = ownResources(d, page);
    guard(c, [&] {
        pdf_obj* sub = privateSubDict(c, d.pdf(), res, category);
        for (int i = 1;; ++i) {
            name = base + QByteArray::number(i);
            if (!pdf_dict_gets(c, sub, name.constData())) break;
        }
        pdf_dict_puts(c, sub, name.constData(), obj);
    });
    return name;
}

QByteArray addOpacity(PdfDoc& d, int page, double alpha) {
    fz_context* c = d.ctx();
    QByteArray name;
    guard(c, [&] {
        pdf_obj* gs = pdf_new_dict(c, d.pdf(), 3);
        fz_try(c) {
            pdf_dict_put_real(c, gs, PDF_NAME(CA), alpha);
            pdf_dict_put_real(c, gs, PDF_NAME(ca), alpha);
            name = addResource(d, page, "ExtGState", "FolioGS", gs);
        }
        fz_always(c) pdf_drop_obj(c, gs);
        fz_catch(c) fz_rethrow(c);
    });
    return name;
}

// ================================================================== fonts
QString familyName(Family f) { return f == Family::Sans ? QStringLiteral("Liberation Sans") : f == Family::Serif ? QStringLiteral("Liberation Serif") : QStringLiteral("Liberation Mono"); }

static QString fontFile(const FontSpec& s) {
    const char* fam = s.family == Family::Sans ? "Sans" : s.family == Family::Serif ? "Serif" : "Mono";
    const char* st = s.bold ? (s.italic ? "BoldItalic" : "Bold") : (s.italic ? "Italic" : "Regular");
    return QStringLiteral(":/data/Liberation%1-%2.ttf").arg(fam, st);
}

FontCache::~FontCache() {
    for (auto& kv : m_f) {
        if (kv.second.font) fz_drop_font(m_doc.ctx(), kv.second.font);
        if (kv.second.obj) pdf_drop_obj(m_doc.ctx(), kv.second.obj);
    }
}

FontCache::E& FontCache::entry(const FontSpec& s) {
    auto it = m_f.find(s);
    if (it != m_f.end()) return it->second;
    QFile f(fontFile(s));
    if (!f.open(QIODevice::ReadOnly)) throw PdfError("bundled font missing: " + fontFile(s).toStdString());
    QByteArray bytes = f.readAll();
    fz_context* c = m_doc.ctx();
    E e;
    guard(c, [&] {
        fz_buffer* b = fz_new_buffer_from_copied_data(c, reinterpret_cast<const unsigned char*>(bytes.constData()), size_t(bytes.size()));
        fz_try(c) e.font = fz_new_font_from_buffer(c, nullptr, b, 0, 0);
        fz_always(c) fz_drop_buffer(c, b);
        fz_catch(c) fz_rethrow(c);
    });
    return m_f.emplace(s, e).first->second;
}

fz_font* FontCache::font(const FontSpec& s) { return entry(s).font; }

pdf_obj* FontCache::pdfFont(const FontSpec& s) {
    E& e = entry(s);
    if (!e.obj) guard(m_doc.ctx(), [&] { e.obj = pdf_add_cid_font(m_doc.ctx(), m_doc.pdf(), e.font); });
    return e.obj;
}

QByteArray FontCache::encode(const FontSpec& s, const QString& text) {
    fz_font* f = font(s);
    QByteArray hex = "<";
    for (char32_t u : text.toUcs4()) {
        int gid = fz_encode_character(m_doc.ctx(), f, int(u));
        if (!gid) gid = fz_encode_character(m_doc.ctx(), f, '?');
        hex += QByteArray::number(gid, 16).rightJustified(4, '0');
    }
    return hex + '>';
}

bool FontCache::canEncode(const FontSpec& s, const QString& text) {
    fz_font* f = font(s);
    for (char32_t u : text.toUcs4()) if (!fz_encode_character(m_doc.ctx(), f, int(u))) return false;
    return true;
}

double FontCache::advance(const FontSpec& s, const QString& text, double size) {
    fz_font* f = font(s);
    double w = 0;
    for (char32_t u : text.toUcs4()) {
        int gid = fz_encode_character(m_doc.ctx(), f, int(u));
        w += fz_advance_glyph(m_doc.ctx(), f, gid, 0) * size;
    }
    return w;
}

// ================================================================== images
static double num(const QByteArray& a) { return a.toDouble(); }

QVector<ImageObj> pageImages(PdfDoc& d, int page) {
    QMutexLocker docLock(&d.lock());   // the tile workers read the same document
    fz_context* c = d.ctx();
    QVector<ImageObj> out;
    const QByteArray data = pageContent(d, page);
    const QVector<Op> ops = parseContent(data);
    QTransform ctm;
    QVector<QTransform> stack;
    const QTransform toPage = d.pdfToPage(page);
    pdf_obj* res = nullptr;
    guard(c, [&] { res = pdf_dict_get_inheritable(c, pageObj(d, page), PDF_NAME(Resources)); });
    int lastCm = -1; QTransform beforeCm;
    for (int i = 0; i < ops.size(); ++i) {
        const Op& op = ops[i];
        if (op.name == "q") { stack.push_back(ctm); }
        else if (op.name == "Q") { if (!stack.isEmpty()) { ctm = stack.takeLast(); } }
        else if (op.name == "cm" && op.args.size() == 6) {
            beforeCm = ctm;
            ctm = QTransform(num(op.args[0]), num(op.args[1]), num(op.args[2]), num(op.args[3]), num(op.args[4]), num(op.args[5])) * ctm;
            lastCm = i;
            continue;
        } else if ((op.name == "Do" && op.args.size() == 1) || op.name == "BI") {
            ImageObj im; im.inlineImage = op.name == "BI";
            im.ctm = ctm; im.opStart = op.start; im.opEnd = op.end;
            if (lastCm >= 0 && lastCm == i - 1) { im.cmOp = lastCm; im.parentCtm = beforeCm; }
            bool ok = true;
            if (!im.inlineImage) {
                im.name = op.args[0].mid(1);
                guard(c, [&] {
                    pdf_obj* xo = pdf_dict_gets(c, pdf_dict_get(c, res, PDF_NAME(XObject)), im.name.constData());
                    if (!xo || !pdf_name_eq(c, pdf_dict_get(c, xo, PDF_NAME(Subtype)), PDF_NAME(Image))) { ok = false; return; }
                    im.objNum = pdf_to_num(c, xo);
                    im.pxW = pdf_to_int(c, pdf_dict_get(c, xo, PDF_NAME(Width)));
                    im.pxH = pdf_to_int(c, pdf_dict_get(c, xo, PDF_NAME(Height)));
                });
            } else {
                for (int k = 0; k + 1 < op.args.size(); ++k) {
                    if (op.args[k] == "/W" || op.args[k] == "/Width") im.pxW = op.args[k + 1].toInt();
                    if (op.args[k] == "/H" || op.args[k] == "/Height") im.pxH = op.args[k + 1].toInt();
                }
            }
            if (ok) {
                im.index = out.size();
                QPolygonF q; q << QPointF(0, 0) << QPointF(1, 0) << QPointF(1, 1) << QPointF(0, 1);
                im.quad = (im.ctm * toPage).map(q);
                im.box = im.quad.boundingRect();
                QPointF e = im.quad[1] - im.quad[0];
                im.rotation = qRadiansToDegrees(std::atan2(e.y(), e.x()));
                out << im;
            }
        }
        lastCm = -1;
    }
    return out;
}

struct Edit { int from, to; QByteArray repl; };
static void applyEdits(PdfDoc& d, int page, QByteArray data, QVector<Edit> edits) {
    std::sort(edits.begin(), edits.end(), [](const Edit& a, const Edit& b) { return a.from > b.from; });
    for (const Edit& e : edits) data.replace(e.from, e.to - e.from, e.repl);
    setPageContent(d, page, data);
}

void transformImage(PdfDoc& d, int page, int idx, const QTransform& deltaPage) {
    const QVector<ImageObj> imgs = pageImages(d, page);
    if (idx < 0 || idx >= imgs.size()) throw PdfError("no such image");
    const ImageObj& im = imgs[idx];
    if (!im.ctm.isInvertible()) throw PdfError("degenerate image matrix");
    QByteArray data = pageContent(d, page);
    const QVector<Op> ops = parseContent(data);
    QTransform delta = d.pdfToPage(page) * deltaPage * d.pageToPdf(page);   // user space
    QTransform newCtm = im.ctm * delta;
    if (im.cmOp >= 0 && im.parentCtm.isInvertible()) {
        const Op& cm = ops[im.cmOp];
        QTransform m = newCtm * im.parentCtm.inverted();
        applyEdits(d, page, data, {{cm.start, cm.end, matrixOps(m)}});
    } else {
        QTransform m = im.ctm * delta * im.ctm.inverted();
        applyEdits(d, page, data, {{im.opStart, im.opStart, "q " + matrixOps(m) + "\n"}, {im.opEnd, im.opEnd, "\nQ"}});
    }
}

void deleteImage(PdfDoc& d, int page, int idx) {
    const QVector<ImageObj> imgs = pageImages(d, page);
    if (idx < 0 || idx >= imgs.size()) throw PdfError("no such image");
    applyEdits(d, page, pageContent(d, page), {{imgs[idx].opStart, imgs[idx].opEnd, ""}});
}

static fz_image* imageFromBytes(fz_context* c, const QByteArray& bytes) {
    fz_buffer* b = fz_new_buffer_from_copied_data(c, reinterpret_cast<const unsigned char*>(bytes.constData()), size_t(bytes.size()));
    fz_image* img = nullptr;
    fz_try(c) img = fz_new_image_from_buffer(c, b);
    fz_always(c) fz_drop_buffer(c, b);
    fz_catch(c) fz_rethrow(c);
    return img;
}

pdf_obj* addImageObject(PdfDoc& d, const QByteArray& encoded, QSize* px) {
    fz_context* c = d.ctx();
    pdf_obj* o = nullptr;
    guard(c, [&] {
        fz_image* img = imageFromBytes(c, encoded);
        fz_try(c) { if (px) *px = QSize(img->w, img->h); o = pdf_add_image(c, d.pdf(), img); }
        fz_always(c) fz_drop_image(c, img);
        fz_catch(c) fz_rethrow(c);
    });
    return o;   // owned reference: caller drops through dropObj
}

static void dropObj(PdfDoc& d, pdf_obj* o) { pdf_drop_obj(d.ctx(), o); }

void replaceImage(PdfDoc& d, int page, int idx, const QString& file) {
    const QVector<ImageObj> imgs = pageImages(d, page);
    if (idx < 0 || idx >= imgs.size()) throw PdfError("no such image");
    const ImageObj& im = imgs[idx];
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) throw PdfError("cannot read image");
    QSize px;
    pdf_obj* xo = addImageObject(d, f.readAll(), &px);
    QByteArray nm;
    try { nm = addResource(d, page, "XObject", "FolioIm", xo); } catch (...) { dropObj(d, xo); throw; }
    dropObj(d, xo);
    double aOld = std::hypot(im.ctm.m11(), im.ctm.m12()) / std::max(1e-9, std::hypot(im.ctm.m21(), im.ctm.m22()));
    double aNew = double(px.width()) / std::max(1, px.height());
    double sx = 1, sy = 1, tx = 0, ty = 0;
    if (aNew > aOld) { sy = aOld / aNew; ty = (1 - sy) / 2; } else { sx = aNew / aOld; tx = (1 - sx) / 2; }
    QByteArray data = pageContent(d, page);
    QByteArray repl = "q " + fmt(sx) + " 0 0 " + fmt(sy) + ' ' + fmt(tx) + ' ' + fmt(ty) + " cm /" + nm + " Do Q";
    applyEdits(d, page, data, {{im.opStart, im.opEnd, repl}});
}

bool extractImage(PdfDoc& d, int page, int idx, const QString& file, QString* error) {
    QMutexLocker docLock(&d.lock());   // the tile workers read the same document
    fz_context* c = d.ctx();
    const QVector<ImageObj> imgs = pageImages(d, page);
    if (idx < 0 || idx >= imgs.size() || imgs[idx].objNum == 0) { if (error) *error = QObject::tr("This image cannot be extracted."); return false; }
    try {
        QByteArray out;
        bool jpeg = false;
        guard(c, [&] {
            pdf_obj* xo = pdf_new_indirect(c, d.pdf(), imgs[idx].objNum, 0);
            fz_image* img = nullptr;
            fz_buffer* buf = nullptr;
            fz_try(c) {
                img = pdf_load_image(c, d.pdf(), xo);
                fz_compressed_buffer* cb = fz_compressed_image_buffer(c, img);
                if (cb && cb->params.type == FZ_IMAGE_JPEG && !img->mask && !pdf_dict_get(c, xo, PDF_NAME(SMask))) {
                    jpeg = true;
                    buf = fz_keep_buffer(c, cb->buffer);
                } else {
                    buf = fz_new_buffer_from_image_as_png(c, img, fz_default_color_params);
                }
                unsigned char* p = nullptr; size_t n = fz_buffer_storage(c, buf, &p);
                out = QByteArray(reinterpret_cast<const char*>(p), qsizetype(n));
            }
            fz_always(c) { fz_drop_buffer(c, buf); fz_drop_image(c, img); pdf_drop_obj(c, xo); }
            fz_catch(c) fz_rethrow(c);
        });
        QString target = file;
        if (jpeg && !target.endsWith(".jpg", Qt::CaseInsensitive) && !target.endsWith(".jpeg", Qt::CaseInsensitive)) target += ".jpg";
        if (!jpeg && !target.endsWith(".png", Qt::CaseInsensitive)) target += ".png";
        QFile f(target);
        if (!f.open(QIODevice::WriteOnly)) { if (error) *error = f.errorString(); return false; }
        f.write(out);
        return true;
    } catch (const PdfError& e) { if (error) *error = QString::fromUtf8(e.what()); return false; }
}

void placeImage(PdfDoc& d, int page, const QByteArray& encoded, const QRectF& r, double opacity, double rotation) {
    QSize px;
    pdf_obj* xo = addImageObject(d, encoded, &px);
    QByteArray nm;
    try { nm = addResource(d, page, "XObject", "FolioIm", xo); } catch (...) { dropObj(d, xo); throw; }
    dropObj(d, xo);
    // y-up frame: image occupies r (page space, y down) -> flip y
    QPointF c = toUp(d, page, r.center());
    QTransform t;
    t.translate(c.x(), c.y());
    t.rotate(-rotation);
    t.scale(r.width(), r.height());
    t.translate(-0.5, -0.5);
    QByteArray ops = matrixOps(upFrame(d, page)) + '\n';
    if (opacity < 0.999) ops += '/' + addOpacity(d, page, opacity) + " gs\n";
    ops += matrixOps(t) + " /" + nm + " Do";
    appendContent(d, page, ops);
}

} // namespace folio::edit

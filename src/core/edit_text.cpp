#include <QMutexLocker>
#include "core/edit_text.h"
#include <QDebug>
#include <QFile>
#include <QHash>
#include <QImage>
#include <QMap>
#include <QRegularExpression>
#include <QtMath>
#include <cmath>

namespace folio::edit {

static QRectF toQ(fz_rect r) { return QRectF(r.x0, r.y0, r.x1 - r.x0, r.y1 - r.y0); }

static QString cleanFontName(const char* n) {
    QString s = QString::fromUtf8(n ? n : "");
    int plus = s.indexOf('+');
    if (plus == 6) s = s.mid(7);
    return s;
}

// ================================================================== runs
QVector<TextRun> textRuns(PdfDoc& d, int page) {
    QMutexLocker docLock(&d.lock());   // the tile workers read the same document
    fz_context* c = d.ctx();
    QVector<TextRun> out;
    fz_stext_page* st = nullptr;
    guard(c, [&] {
        PdfDoc::PageRef pr(d, page);
        fz_stext_options o{}; o.flags = FZ_STEXT_PRESERVE_WHITESPACE | FZ_STEXT_PRESERVE_LIGATURES;
        st = fz_new_stext_page_from_page(c, pr.page, &o);
    });
    for (fz_stext_block* b = st->first_block; b; b = b->next) {
        if (b->type != FZ_STEXT_BLOCK_TEXT) continue;
        for (fz_stext_line* ln = b->u.t.first_line; ln; ln = ln->next) {
            TextRun r; r.page = page; r.box = toQ(ln->bbox);
            r.horizontal = ln->wmode == 0;
            r.angle = qRadiansToDegrees(std::atan2(double(ln->dir.y), double(ln->dir.x)));
            bool first = true;
            for (fz_stext_char* ch = ln->first_char; ch; ch = ch->next) {
                r.text += ch->c <= 0xFFFF ? QString(QChar(char16_t(ch->c))) : QString::fromUcs4(reinterpret_cast<const char32_t*>(&ch->c), 1);
                r.charBoxes << toQ(fz_rect_from_quad(ch->quad));
                if (first) {
                    first = false;
                    r.origin = QPointF(ch->origin.x, ch->origin.y);
                    r.size = ch->size;
                    r.color = 0xff000000u | uint(ch->color);
                    if (ch->font) {
                        r.fontName = cleanFontName(fz_font_name(c, ch->font));
                        r.bold = fz_font_is_bold(c, ch->font); r.italic = fz_font_is_italic(c, ch->font);
                        r.serif = fz_font_is_serif(c, ch->font); r.mono = fz_font_is_monospaced(c, ch->font);
                    }
                }
            }
            if (!r.text.trimmed().isEmpty()) out << r;
        }
    }
    fz_drop_stext_page(c, st);
    return out;
}

bool looksScanned(PdfDoc& d, int page) {
    QMutexLocker docLock(&d.lock());   // the tile workers read the same document
    if (!d.textLines(page).isEmpty()) return false;
    return !pageImages(d, page).isEmpty();
}

// ================================================================== reusable original font
struct Reuse {
    QByteArray resName;
    QMap<int, int> codeOf;        // unicode -> code
    double widths[256] = {0};     // advance per code in em
    QString name;
};

static bool findReusable(PdfDoc& d, int page, const TextRun& run, const QString& text, Reuse& out) {
    fz_context* c = d.ctx();
    bool found = false;
    // find the stext font for the run: re-extract the first char font name via textRuns font name match
    guard(c, [&] {
        pdf_obj* po = pdf_lookup_page_obj(c, d.pdf(), page);
        pdf_obj* res = pdf_dict_get_inheritable(c, po, PDF_NAME(Resources));
        pdf_obj* fonts = pdf_dict_get(c, res, PDF_NAME(Font));
        int n = pdf_dict_len(c, fonts);
        for (int i = 0; i < n && !found; ++i) {
            pdf_obj* key = pdf_dict_get_key(c, fonts, i);
            pdf_obj* fo = pdf_dict_get_val(c, fonts, i);
            pdf_obj* sub = pdf_dict_get(c, fo, PDF_NAME(Subtype));
            if (pdf_name_eq(c, sub, PDF_NAME(Type0)) || pdf_name_eq(c, sub, PDF_NAME(Type3))) continue;
            pdf_font_desc* fd = nullptr;
            fz_try(c) {
                fd = pdf_load_font(c, d.pdf(), res, fo);
                if (cleanFontName(fz_font_name(c, fd->font)) == run.fontName) {
                    Reuse r; r.name = run.fontName; r.resName = QByteArray(pdf_to_name(c, key));
                    for (int code = 0; code < 256; ++code) {
                        int ucs = size_t(code) < fd->cid_to_ucs_len ? fd->cid_to_ucs[code] : 0;
                        if (!ucs) continue;
                        int gid = pdf_font_cid_to_gid(c, fd, code);
                        if (!gid && code != 32) continue;
                        if (!r.codeOf.contains(ucs)) r.codeOf.insert(ucs, code);
                        r.widths[code] = pdf_lookup_hmtx(c, fd, code).w / 1000.0;
                    }
                    bool all = true;
                    for (char32_t u : text.toUcs4()) if (!r.codeOf.contains(int(u))) { all = false; break; }
                    if (all) { out = r; found = true; }
                }
            }
            fz_always(c) pdf_drop_font(c, fd);
            fz_catch(c) fz_rethrow(c);
        }
    });
    return found;
}

static QByteArray encodeReuse(const Reuse& r, const QString& text) {
    QByteArray b;
    for (char32_t u : text.toUcs4()) b += char(r.codeOf.value(int(u)));
    return b;
}

static FontSpec specFor(const TextRun& run, const RunStyle& st) {
    if (st.forceFont) return st.font;
    FontSpec f; f.family = run.mono ? Family::Mono : run.serif ? Family::Serif : Family::Sans; f.bold = run.bold; f.italic = run.italic;
    return f;
}

struct Planned { RunPlan plan; bool reuse = false; Reuse r; FontSpec spec; double size; };

static Planned plan(PdfDoc& d, const TextRun& run, const QString& text, const RunStyle& st) {
    Planned p;
    p.size = st.size > 0 ? st.size : run.size;
    if (!st.forceFont && findReusable(d, run.page, run, text, p.r)) {
        p.reuse = true; p.plan.reused = true; p.plan.fontName = run.fontName;
        double w = 0;
        for (char32_t u : text.toUcs4()) w += p.r.widths[p.r.codeOf.value(int(u))] * p.size + st.charSpacing;
        p.plan.width = w;
    } else {
        p.spec = specFor(run, st);
        FontCache fc(d);
        p.plan.fontName = familyName(p.spec.family) + (p.spec.bold ? QStringLiteral(" Bold") : QString()) + (p.spec.italic ? QStringLiteral(" Italic") : QString());
        p.plan.width = fc.advance(p.spec, text, p.size) + st.charSpacing * text.size();
    }
    // available width: to the right margin or the next text on the same line
    QSizeF ps = d.pageSize(run.page);
    double limit = ps.width() - 36;
    for (const TextRun& o : textRuns(d, run.page)) {
        if (o.box == run.box) continue;
        if (o.box.left() > run.box.right() - 0.5 && o.box.top() < run.box.bottom() && o.box.bottom() > run.box.top())
            limit = std::min(limit, o.box.left() - 2);
    }
    p.plan.available = std::max(0.0, limit - run.origin.x());
    p.plan.overflow = p.plan.width > p.plan.available + 0.5 && p.plan.width > run.box.width() + 0.5;
    return p;
}

RunPlan planRun(PdfDoc& d, const TextRun& run, const QString& t, const RunStyle& st) { return plan(d, run, t, st).plan; }

// ================================================================== glyph removal through the sanitize filter
struct RemoveCtx {
    QRectF region;                 // page space
    QTransform toPage;             // user space -> page space
    bool images = false;
    int removedChars = 0;
};

static int removeText(fz_context*, void* op, int*, int, fz_matrix trm, fz_matrix ctm, fz_rect bbox) {
    auto* rc = static_cast<RemoveCtx*>(op);
    QRectF b = rc->toPage.mapRect(toQ(fz_transform_rect(fz_transform_rect(bbox, trm), ctm)));
    if (rc->region.contains(b.center())) { ++rc->removedChars; return 1; }
    return 0;
}

// Images fully inside the region are dropped through image_filter. A culler would also catch filled paths, but its mere
// presence makes MuPDF 1.23 emit clip `re` ahead of q/BDC (Word PDFs then fill black, card 323), so it is not used.
static fz_image* imageFn(fz_context* c, void* op, fz_matrix ctm, const char*, fz_image* image) {
    auto* rc = static_cast<RemoveCtx*>(op);
    if (rc->images) {
        QRectF b = rc->toPage.mapRect(toQ(fz_transform_rect(fz_unit_rect, ctm)));
        if (rc->region.contains(b)) return nullptr;
    }
    return fz_keep_image(c, image);
}

static int removeInRegion(PdfDoc& d, int page, const QRectF& region, bool images) {
    fz_context* c = d.ctx();
    RemoveCtx rc; rc.region = region; rc.toPage = d.pdfToPage(page); rc.images = images;
    guard(c, [&] {
        PdfDoc::PageRef pr(d, page);
        pdf_page* pp = pr.pdfPage();
        pdf_sanitize_filter_options so{};
        so.opaque = &rc; so.text_filter = removeText;
        if (images) so.image_filter = imageFn;
        pdf_filter_factory ff[2] = {{pdf_new_sanitize_filter, &so}, {nullptr, nullptr}};
        pdf_filter_options fo{};
        fo.recurse = 1; fo.instance_forms = 1; fo.filters = ff;
        pdf_filter_page_contents(c, d.pdf(), pp, &fo);
    });
    return rc.removedChars;
}

// ================================================================== text commit
static QByteArray colorOps(const QColor& col) {
    return fmt(col.redF()) + ' ' + fmt(col.greenF()) + ' ' + fmt(col.blueF()) + " rg ";
}

static QRectF removalRegion(const TextRun& run) {
    bool horiz = std::fabs(std::cos(qDegreesToRadians(run.angle))) > 0.7;
    return horiz ? run.box.adjusted(0, run.box.height() * 0.2, 0, -run.box.height() * 0.2)
                 : run.box.adjusted(run.box.width() * 0.2, 0, -run.box.width() * 0.2, 0);
}

// removes the old glyphs and writes the new text; must run inside edit()
static void rewriteRun(PdfDoc& d, const TextRun& run, const QString& newText, const RunStyle& st, const Planned& p) {
    removeInRegion(d, run.page, removalRegion(run), false);
    if (newText.isEmpty()) return;
    QColor col = st.color.isValid() ? st.color : QColor::fromRgba(run.color);
    QPointF o = toUp(d, run.page, run.origin);
    double th = qDegreesToRadians(-run.angle);
    QByteArray tm = fmt(std::cos(th)) + ' ' + fmt(std::sin(th)) + ' ' + fmt(-std::sin(th)) + ' ' + fmt(std::cos(th)) + ' ' + fmt(o.x()) + ' ' + fmt(o.y()) + " Tm\n";
    QByteArray ops = matrixOps(upFrame(d, run.page)) + '\n' + colorOps(col) + "BT\n";
    if (st.charSpacing != 0) ops += fmt(st.charSpacing) + " Tc\n";
    if (p.reuse) {
        ops += '/' + p.r.resName + ' ' + fmt(p.size) + " Tf\n" + tm + pdfString(encodeReuse(p.r, newText)) + " Tj\nET";
    } else {
        FontCache fc(d);
        QByteArray nm = addResource(d, run.page, "Font", "FolioF", fc.pdfFont(p.spec));
        ops += '/' + nm + ' ' + fmt(p.size) + " Tf\n" + tm + fc.encode(p.spec, newText) + " Tj\nET";
    }
    appendContent(d, run.page, ops);
}

RunPlan commitRun(PdfDoc& d, const TextRun& run, const QString& newText, const RunStyle& st, const QString& label) {
    RunPlan result;
    d.edit(label.isEmpty() ? QObject::tr("Edit text") : label, [&] {
        Planned p = plan(d, run, newText, st);
        result = p.plan;
        rewriteRun(d, run, newText, st, p);
    }, {run.page});
    return result;
}

void addTextContent(PdfDoc& d, int page, const QPointF& baseline, const QString& text, const FontSpec& f, double size, const QColor& c) {
    d.edit(QObject::tr("Add text"), [&] {
        FontCache fc(d);
        pdf_obj* fo = fc.pdfFont(f);
        QByteArray nm = addResource(d, page, "Font", "FolioF", fo);
        QPointF o = toUp(d, page, baseline);
        QByteArray ops = matrixOps(upFrame(d, page)) + '\n' + colorOps(c) + "BT\n/" + nm + ' ' + fmt(size) + " Tf\n" + fmt(size * 1.2) + " TL\n1 0 0 1 " + fmt(o.x()) + ' ' + fmt(o.y()) + " Tm\n";
        const QStringList lines = text.split('\n');
        for (int i = 0; i < lines.size(); ++i) {
            if (i) ops += "T*\n";
            ops += fc.encode(f, lines[i]) + " Tj\n";
        }
        ops += "ET";
        appendContent(d, page, ops);
    }, {page});
}

void addFreeText(PdfDoc& d, int page, const QRectF& rect, const QString& text, double size, const QColor& c) {
    d.edit(QObject::tr("Add text"), [&] {
        fz_context* ctx = d.ctx();
        guard(ctx, [&] {
            PdfDoc::PageRef pr(d, page);
            pdf_page* pp = pr.pdfPage();
            pdf_annot* a = pdf_create_annot(ctx, pp, PDF_ANNOT_FREE_TEXT);
            fz_try(ctx) {
                QRectF u = rect.normalized();   // annotation API works in page space
                pdf_set_annot_rect(ctx, a, fz_make_rect(float(u.left()), float(u.top()), float(u.right()), float(u.bottom())));
                float col[3] = {float(c.redF()), float(c.greenF()), float(c.blueF())};
                pdf_set_annot_default_appearance(ctx, a, "Helv", float(size), 3, col);
                QByteArray t = text.toUtf8();
                pdf_set_annot_contents(ctx, a, t.constData());
                pdf_update_annot(ctx, a);
            }
            fz_always(ctx) pdf_drop_annot(ctx, a);
            fz_catch(ctx) fz_rethrow(ctx);
        });
    }, {page});
}

// ================================================================== whiteout
QColor samplePageColor(PdfDoc& d, int page, const QRectF& r) {
    QMutexLocker docLock(&d.lock());   // the tile workers read the same document
    QRectF clip = r.adjusted(-4, -4, 4, 4).intersected(QRectF(QPointF(0, 0), d.pageSize(page)));
    RenderOptions o; o.scale = 2.0; o.clip = clip; o.annotations = true;
    QImage img = d.render(page, o);
    if (img.isNull()) return Qt::white;
    QHash<QRgb, int> hist;
    QRectF inner = QRectF((r.left() - clip.left()) * 2, (r.top() - clip.top()) * 2, r.width() * 2, r.height() * 2);
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x) {
            if (inner.contains(x + 0.5, y + 0.5)) continue;
            QRgb p = img.pixel(x, y) & 0xfff8f8f8u;   // quantise
            hist[p]++;
        }
    if (hist.isEmpty()) {   // rectangle covers the whole clip: use the centre pixel
        return QColor(img.pixel(img.width() / 2, img.height() / 2));
    }
    QRgb best = 0; int bc = -1;
    for (auto it = hist.begin(); it != hist.end(); ++it) if (it.value() > bc) { bc = it.value(); best = it.key(); }
    return QColor(best | 0x00040404u);
}

void whiteout(PdfDoc& d, int page, const QRectF& r, const QColor& color, bool removeUnder) {
    d.edit(QObject::tr("Cover area"), [&] {
        if (removeUnder) removeInRegion(d, page, r, true);
        QPointF tl = toUp(d, page, r.bottomLeft());
        QByteArray ops = matrixOps(upFrame(d, page)) + '\n' + colorOps(color) + fmt(tl.x()) + ' ' + fmt(tl.y()) + ' ' + fmt(r.width()) + ' ' + fmt(r.height()) + " re f";
        appendContent(d, page, ops);
    }, {page});
}

// ================================================================== find & replace
static QString replaceIn(const QString& line, const QString& f, const QString& w, bool cs, bool whole) {
    if (f.isEmpty()) return line;
    QString pat = QRegularExpression::escape(f);
    if (whole) pat = QStringLiteral("(?<![\\p{L}\\p{N}])") + pat + QStringLiteral("(?![\\p{L}\\p{N}])");
    QRegularExpression re(pat, cs ? QRegularExpression::UseUnicodePropertiesOption : QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
    QString out = line;
    out.replace(re, QString(w).replace("\\", "\\\\"));
    return out;
}

QVector<ReplaceHit> findReplacePreview(PdfDoc& d, const QString& f, const QString& w, bool cs, bool whole) {
    QVector<ReplaceHit> hits;
    if (f.isEmpty()) return hits;
    for (int p = 0; p < d.pageCount(); ++p) {
        const auto runs = textRuns(d, p);
        for (int i = 0; i < runs.size(); ++i) {
            const TextRun& r = runs[i];
            if (!r.horizontal) continue;
            QString after = replaceIn(r.text, f, w, cs, whole);
            if (after == r.text) continue;
            ReplaceHit h; h.page = p; h.line = i; h.box = r.box; h.before = r.text; h.after = after;
            RunStyle st;
            h.needsFontChange = !planRun(d, r, after, st).reused;
            hits << h;
        }
    }
    return hits;
}

int applyReplace(PdfDoc& d, const QString& f, const QString& w, bool cs, bool whole, const QVector<ReplaceHit>& accepted) {
    if (accepted.isEmpty()) return 0;
    int n = 0;
    QList<int> pages;
    for (const auto& h : accepted) if (!pages.contains(h.page)) pages << h.page;
    d.edit(QObject::tr("Replace text"), [&] {
        for (int p : pages) {
            // every replacement re-reads the page (positions are stable: only matching lines are touched)
            QVector<TextRun> runs = textRuns(d, p);
            for (const auto& h : accepted) {
                if (h.page != p) continue;
                for (const TextRun& r : runs) {
                    if (r.box == h.box && r.text == h.before) {
                        RunStyle st;
                        rewriteRun(d, r, h.after, st, plan(d, r, h.after, st));
                        ++n;
                        break;
                    }
                }
            }
        }
    }, pages);
    return n;
}

// ================================================================== watermark / header-footer
static QList<int> allPages(PdfDoc& d, const QList<int>& sel) {
    if (!sel.isEmpty()) return sel;
    QList<int> l; for (int i = 0; i < d.pageCount(); ++i) l << i; return l;
}

void addWatermark(PdfDoc& d, const WatermarkOpts& o) {
    const QList<int> pages = allPages(d, o.pages);
    d.edit(QObject::tr("Add watermark"), [&] {
        FontCache fc(d);
        QByteArray imgBytes;
        if (!o.imageFile.isEmpty()) { QFile f(o.imageFile); if (!f.open(QIODevice::ReadOnly)) throw PdfError("cannot read watermark image"); imgBytes = f.readAll(); }
        for (int p : pages) {
            QSizeF ps = d.pageSize(p);
            double cw, ch;
            QSize px;
            if (imgBytes.isEmpty()) { cw = fc.advance(o.font, o.text, o.size); ch = o.size; }
            else {
                QImage im; im.loadFromData(imgBytes); px = im.size();
                cw = ps.width() * o.imageScale; ch = cw * std::max(1, px.height()) / std::max(1, px.width());
            }
            QPointF c;
            double m = o.margin;
            switch (o.pos) {
            case WatermarkOpts::Center: c = {ps.width() / 2, ps.height() / 2}; break;
            case WatermarkOpts::TopLeft: c = {m + cw / 2, m + ch / 2}; break;
            case WatermarkOpts::TopCenter: c = {ps.width() / 2, m + ch / 2}; break;
            case WatermarkOpts::TopRight: c = {ps.width() - m - cw / 2, m + ch / 2}; break;
            case WatermarkOpts::BottomLeft: c = {m + cw / 2, ps.height() - m - ch / 2}; break;
            case WatermarkOpts::BottomCenter: c = {ps.width() / 2, ps.height() - m - ch / 2}; break;
            case WatermarkOpts::BottomRight: c = {ps.width() - m - cw / 2, ps.height() - m - ch / 2}; break;
            }
            if (!imgBytes.isEmpty()) { placeImage(d, p, imgBytes, QRectF(c.x() - cw / 2, c.y() - ch / 2, cw, ch), o.opacity, o.rotation); continue; }
            QByteArray nm = addResource(d, p, "Font", "FolioF", fc.pdfFont(o.font));
            QByteArray gs = addOpacity(d, p, o.opacity);
            QPointF cu = toUp(d, p, c);
            QTransform t; t.translate(cu.x(), cu.y()); t.rotate(-o.rotation);
            // centre text: baseline offset = -size*0.3
            QByteArray ops = matrixOps(upFrame(d, p)) + "\n/" + gs + " gs\n" + matrixOps(t) + '\n' + colorOps(o.color) + "BT\n/" + nm + ' ' + fmt(o.size) + " Tf\n1 0 0 1 " + fmt(-cw / 2) + ' ' + fmt(-o.size * 0.3) + " Tm\n" + fc.encode(o.font, o.text) + " Tj\nET";
            appendContent(d, p, ops);
        }
    }, pages);
}

QString expandTokens(const QString& tpl, int page, int pages, const QString& name, const QDate& date, int first) {
    QString s = tpl;
    s.replace("{page}", QString::number(page + first));
    s.replace("{pages}", QString::number(pages));
    s.replace("{date}", date.toString(Qt::ISODate));
    s.replace("{name}", name);
    s.replace("{filename}", name);
    return s;
}

void addHeaderFooter(PdfDoc& d, const HeaderFooterOpts& o) {
    const QList<int> pages = allPages(d, o.pages);
    const int total = d.pageCount();
    d.edit(QObject::tr("Add header and footer"), [&] {
        FontCache fc(d);
        for (int p : pages) {
            QSizeF ps = d.pageSize(p);
            struct Slot { const QString* tpl; int align; bool top; } slotList[] = {
                {&o.headerLeft, 0, true}, {&o.headerCenter, 1, true}, {&o.headerRight, 2, true},
                {&o.footerLeft, 0, false}, {&o.footerCenter, 1, false}, {&o.footerRight, 2, false}};
            QByteArray body;
            QByteArray nm;
            for (const Slot& s : slotList) {
                if (s.tpl->trimmed().isEmpty()) continue;
                if (nm.isEmpty()) nm = addResource(d, p, "Font", "FolioF", fc.pdfFont(o.font));
                QString txt = expandTokens(*s.tpl, p, total, o.fileName, o.date.isValid() ? o.date : QDate::currentDate(), o.firstNumber);
                double w = fc.advance(o.font, txt, o.size);
                double x = s.align == 0 ? o.margin : s.align == 1 ? (ps.width() - w) / 2 : ps.width() - o.margin - w;
                double yDown = s.top ? o.margin : ps.height() - o.margin;
                QPointF u = toUp(d, p, QPointF(x, yDown));
                body += "BT\n/" + nm + ' ' + fmt(o.size) + " Tf\n1 0 0 1 " + fmt(u.x()) + ' ' + fmt(u.y()) + " Tm\n" + fc.encode(o.font, txt) + " Tj\nET\n";
            }
            if (body.isEmpty()) continue;
            appendContent(d, p, matrixOps(upFrame(d, p)) + '\n' + colorOps(o.color) + '\n' + body);
        }
    }, pages);
}

} // namespace folio::edit

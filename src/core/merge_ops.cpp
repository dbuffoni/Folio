#include "core/merge_ops.h"
#include "core/organise_ops.h"
#include "core/organise_raw.h"
#include <QBuffer>
#include <QCoreApplication>
#include <QCollator>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace folio::merge {
using raw::Grafter;
using raw::RawDoc;

static QString tr(const char* s) { return QCoreApplication::translate("merge", s); }

// ------------------------------------------------------------------ images
static const QStringList kImageExt = {QStringLiteral("jpg"), QStringLiteral("jpeg"), QStringLiteral("png"), QStringLiteral("webp"),
                                      QStringLiteral("tif"), QStringLiteral("tiff")};
bool isImagePath(const QString& path) { return kImageExt.contains(QFileInfo(path).suffix().toLower()); }
QStringList imageNameFilters() { QStringList l; for (const auto& e : kImageExt) l << "*." + e; return l; }

static QSizeF paperOf(PageSize p) {
    switch (p) {
    case PageSize::A3: return {841.89, 1190.551};
    case PageSize::A5: return {419.528, 595.276};
    case PageSize::Letter: return {612, 792};
    case PageSize::Legal: return {612, 1008};
    default: return {595.276, 841.89};
    }
}

ImageLayout layoutImagePage(QSize px, const ImagePageOptions& o) {
    const double dpi = o.dpi > 0 ? o.dpi : 96;
    const QSizeF nat(px.width() * 72.0 / dpi, px.height() * 72.0 / dpi);
    ImageLayout L;
    if (o.pageSize == PageSize::Image) {
        L.page = QSizeF(nat.width() + 2 * o.margin, nat.height() + 2 * o.margin);
        L.rect = QRectF(o.margin, o.margin, nat.width(), nat.height());
        L.clip = QRectF(QPointF(0, 0), L.page);
        return L;
    }
    QSizeF base = paperOf(o.pageSize);
    bool land = o.orientation == Orientation::Landscape || (o.orientation == Orientation::Auto && px.width() > px.height());
    L.page = land ? QSizeF(base.height(), base.width()) : base;
    double m = std::min({o.margin, L.page.width() / 2 - 1, L.page.height() / 2 - 1});
    m = std::max(0.0, m);
    L.clip = QRectF(m, m, L.page.width() - 2 * m, L.page.height() - 2 * m);
    double s = 1.0;
    if (o.fit == Fit::Fit) s = std::min(L.clip.width() / nat.width(), L.clip.height() / nat.height());
    else if (o.fit == Fit::Fill) s = std::max(L.clip.width() / nat.width(), L.clip.height() / nat.height());
    QSizeF sz(nat.width() * s, nat.height() * s);
    L.rect = QRectF(L.clip.center().x() - sz.width() / 2, L.clip.center().y() - sz.height() / 2, sz.width(), sz.height());
    return L;
}

static QByteArray imageDataForMupdf(const QString& path, QString* err) {
    const QString ext = QFileInfo(path).suffix().toLower();
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) { if (err) *err = f.errorString(); return {}; }
    QByteArray data = f.readAll();
    if (ext == "jpg" || ext == "jpeg" || ext == "png" || ext == "tif" || ext == "tiff") return data;
    QImage img;
    img.loadFromData(data);
    if (img.isNull()) { if (err) *err = tr("Unsupported or damaged image"); return {}; }
    QByteArray png;
    QBuffer b(&png);
    b.open(QIODevice::WriteOnly);
    img.save(&b, "PNG");
    return png;
}

static QByteArray num(double v) { return QByteArray::number(v, 'f', 4); }

// Appends one page showing the image. Returns false (err set) when the image cannot be decoded.
static bool appendImagePage(RawDoc& dst, const QString& path, const ImagePageOptions& o, QString* err) {
    QByteArray data = imageDataForMupdf(path, err);
    if (data.isEmpty()) return false;
    fz_context* c = dst.ctx();
    try {
        guard(c, [&] {
            fz_buffer* buf = fz_new_buffer_from_copied_data(c, reinterpret_cast<const unsigned char*>(data.constData()), size_t(data.size()));
            fz_image* image = nullptr;
            pdf_obj *imgRef = nullptr, *res = nullptr, *xo = nullptr, *page = nullptr;
            fz_buffer* content = nullptr;
            fz_try(c) {
                image = fz_new_image_from_buffer(c, buf);
                ImageLayout L = layoutImagePage(QSize(image->w, image->h), o);
                imgRef = pdf_add_image(c, dst.pdf(), image);
                res = pdf_new_dict(c, dst.pdf(), 1);
                xo = pdf_dict_put_dict(c, res, PDF_NAME(XObject), 1);
                pdf_dict_puts(c, xo, "Im0", imgRef);
                QByteArray s = "q " + num(L.clip.x()) + " " + num(L.clip.y()) + " " + num(L.clip.width()) + " " + num(L.clip.height()) + " re W n "
                    + num(L.rect.width()) + " 0 0 " + num(L.rect.height()) + " " + num(L.rect.x()) + " " + num(L.rect.y()) + " cm /Im0 Do Q\n";
                content = fz_new_buffer_from_copied_data(c, reinterpret_cast<const unsigned char*>(s.constData()), size_t(s.size()));
                page = pdf_add_page(c, dst.pdf(), fz_make_rect(0, 0, float(L.page.width()), float(L.page.height())), 0, res, content);
                pdf_insert_page(c, dst.pdf(), -1, page);
            }
            fz_always(c) {
                fz_drop_buffer(c, buf); fz_drop_buffer(c, content); fz_drop_image(c, image);
                pdf_drop_obj(c, imgRef); pdf_drop_obj(c, res); pdf_drop_obj(c, page);
            }
            fz_catch(c) fz_rethrow(c);
        });
    } catch (const PdfError& e) {
        if (err) *err = QString::fromUtf8(e.what());
        return false;
    }
    return true;
}

// ------------------------------------------------------------------ page contents helpers
// Replace /Contents with [q-prefix, old..., Q-suffix(, extra)] so graphics state changes cannot leak.
static void wrapContents(fz_context* c, pdf_document* doc, pdf_obj* pageObj, const QByteArray& prefix, const QByteArray& suffix) {
    pdf_obj* old = pdf_dict_get(c, pageObj, PDF_NAME(Contents));
    pdf_obj* arr = pdf_new_array(c, doc, 4);
    fz_buffer *b1 = nullptr, *b2 = nullptr;
    fz_try(c) {
        b1 = fz_new_buffer_from_copied_data(c, reinterpret_cast<const unsigned char*>(prefix.constData()), size_t(prefix.size()));
        pdf_array_push_drop(c, arr, pdf_add_stream(c, doc, b1, nullptr, 0));
        if (pdf_is_array(c, old)) {
            for (int i = 0, n = pdf_array_len(c, old); i < n; ++i) pdf_array_push(c, arr, pdf_array_get(c, old, i));
        } else if (old) {
            pdf_array_push(c, arr, old);
        }
        b2 = fz_new_buffer_from_copied_data(c, reinterpret_cast<const unsigned char*>(suffix.constData()), size_t(suffix.size()));
        pdf_array_push_drop(c, arr, pdf_add_stream(c, doc, b2, nullptr, 0));
        pdf_dict_put(c, pageObj, PDF_NAME(Contents), arr);
    }
    fz_always(c) { fz_drop_buffer(c, b1); fz_drop_buffer(c, b2); pdf_drop_obj(c, arr); }
    fz_catch(c) fz_rethrow(c);
}

static pdf_obj* ownResources(fz_context* c, pdf_document* doc, pdf_obj* pageObj) {
    pdf_obj* res = pdf_dict_get(c, pageObj, PDF_NAME(Resources));
    if (pdf_is_dict(c, res)) return res;
    pdf_obj* inh = pdf_dict_get_inheritable(c, pageObj, PDF_NAME(Resources));
    pdf_obj* copy = inh ? pdf_copy_dict(c, inh) : pdf_new_dict(c, doc, 4);
    pdf_dict_put_drop(c, pageObj, PDF_NAME(Resources), copy);
    return pdf_dict_get(c, pageObj, PDF_NAME(Resources));
}

// ------------------------------------------------------------------ form fields
static std::string getName(fz_context* c, pdf_obj* field) {
    pdf_obj* t = pdf_dict_get(c, field, PDF_NAME(T));
    return t ? std::string(pdf_to_text_string(c, t)) : std::string();
}

// After the pages [first, last) of `src` were grafted: register their fields in the destination AcroForm.
static void adoptFormFields(RawDoc& dst, Grafter& g, pdf_document* src, int first, int last, QSet<QString>& names) {
    fz_context* c = dst.ctx();
    pdf_document* d = dst.pdf();
    guard(c, [&] {
        pdf_obj* root = pdf_dict_get(c, pdf_trailer(c, d), PDF_NAME(Root));
        pdf_obj* form = pdf_dict_get(c, root, PDF_NAME(AcroForm));
        std::set<int> seen;
        for (int pg = first; pg < last; ++pg) {
            pdf_obj* page = pdf_lookup_page_obj(c, d, pg);
            pdf_obj* annots = pdf_dict_get(c, page, PDF_NAME(Annots));
            for (int i = 0, n = pdf_array_len(c, annots); i < n; ++i) {
                pdf_obj* a = pdf_array_get(c, annots, i);
                if (pdf_dict_get(c, a, PDF_NAME(Subtype)) != PDF_NAME(Widget)) continue;
                pdf_obj* top = a;
                for (int guardN = 0; guardN < 32; ++guardN) {
                    pdf_obj* par = pdf_dict_get(c, top, PDF_NAME(Parent));
                    if (!par) break;
                    top = par;
                }
                int num = pdf_to_num(c, top);
                if (seen.count(num)) continue;
                seen.insert(num);
                if (!form) {
                    form = pdf_new_dict(c, d, 4);
                    pdf_dict_put_drop(c, root, PDF_NAME(AcroForm), form);
                    form = pdf_dict_get(c, root, PDF_NAME(AcroForm));
                    pdf_dict_put_array(c, form, PDF_NAME(Fields), 8);
                    // /DA and /DR of the first source with a form
                    pdf_obj* sform = pdf_dict_get(c, pdf_dict_get(c, pdf_trailer(c, src), PDF_NAME(Root)), PDF_NAME(AcroForm));
                    if (sform) {
                        pdf_graft_map* map = g.mapFor(src);
                        if (pdf_obj* da = pdf_dict_get(c, sform, PDF_NAME(DA))) pdf_dict_put_drop(c, form, PDF_NAME(DA), pdf_graft_mapped_object(c, map, da));
                        if (pdf_obj* dr = pdf_dict_get(c, sform, PDF_NAME(DR))) pdf_dict_put_drop(c, form, PDF_NAME(DR), pdf_graft_mapped_object(c, map, dr));
                    }
                }
                pdf_obj* fields = pdf_dict_get(c, form, PDF_NAME(Fields));
                if (!fields) fields = pdf_dict_put_array(c, form, PDF_NAME(Fields), 8);
                std::string nm = getName(c, top);
                QString q = QString::fromStdString(nm);
                if (!nm.empty()) {
                    if (names.contains(q)) {
                        int k = 2;
                        while (names.contains(q + QStringLiteral("_%1").arg(k))) ++k;
                        q += QStringLiteral("_%1").arg(k);
                        QByteArray u = q.toUtf8();
                        pdf_dict_put_text_string(c, top, PDF_NAME(T), u.constData());
                    }
                    names.insert(q);
                }
                pdf_array_push(c, fields, top);
            }
        }
    });
}

// Form fields as static content: append each widget's normal appearance to the page and drop the widget.
static void bakeWidgets(RawDoc& dst, int first, int last) {
    fz_context* c = dst.ctx();
    pdf_document* d = dst.pdf();
    static int counter = 0;
    for (int pg = first; pg < last; ++pg) guard(c, [&] {
        pdf_obj* page = pdf_lookup_page_obj(c, d, pg);
        pdf_obj* annots = pdf_dict_get(c, page, PDF_NAME(Annots));
        if (!annots) return;
        QByteArray draw;
        std::vector<int> drop;
        for (int i = 0, n = pdf_array_len(c, annots); i < n; ++i) {
            pdf_obj* a = pdf_array_get(c, annots, i);
            if (pdf_dict_get(c, a, PDF_NAME(Subtype)) != PDF_NAME(Widget)) continue;
            drop.push_back(i);
            pdf_obj* nobj = pdf_dict_getp(c, a, "AP/N");
            if (nobj && !pdf_is_stream(c, nobj)) {
                pdf_obj* as = pdf_dict_get(c, a, PDF_NAME(AS));
                nobj = as && pdf_is_dict(c, nobj) ? pdf_dict_get(c, nobj, as) : nullptr;
            }
            if (!nobj || !pdf_is_stream(c, nobj)) continue;
            fz_rect r = pdf_to_rect(c, pdf_dict_get(c, a, PDF_NAME(Rect)));
            r = fz_make_rect(std::min(r.x0, r.x1), std::min(r.y0, r.y1), std::max(r.x0, r.x1), std::max(r.y0, r.y1));
            fz_rect bb = pdf_to_rect(c, pdf_dict_get(c, nobj, PDF_NAME(BBox)));
            fz_matrix m = pdf_dict_get_matrix(c, nobj, PDF_NAME(Matrix));
            fz_rect tb = fz_transform_rect(bb, m);
            float sx = tb.x1 - tb.x0 > 0 ? (r.x1 - r.x0) / (tb.x1 - tb.x0) : 1, sy = tb.y1 - tb.y0 > 0 ? (r.y1 - r.y0) / (tb.y1 - tb.y0) : 1;
            QByteArray name = "FolioW" + QByteArray::number(counter++);
            pdf_obj* res = ownResources(c, d, page);
            pdf_obj* xo = pdf_dict_get(c, res, PDF_NAME(XObject));
            if (!xo) xo = pdf_dict_put_dict(c, res, PDF_NAME(XObject), 4);
            pdf_dict_puts(c, xo, name.constData(), nobj);
            draw += "q " + num(sx) + " 0 0 " + num(sy) + " " + num(r.x0 - tb.x0 * sx) + " " + num(r.y0 - tb.y0 * sy) + " cm /" + name + " Do Q\n";
        }
        for (auto it = drop.rbegin(); it != drop.rend(); ++it) pdf_array_delete(c, annots, *it);
        if (pdf_array_len(c, annots) == 0) pdf_dict_del(c, page, PDF_NAME(Annots));
        if (!draw.isEmpty()) wrapContents(c, d, page, "q\n", "Q\n" + draw);
    });
}

// ------------------------------------------------------------------ unify page size
static void unifyPageSizes(RawDoc& dst, const QSizeF& target) {
    fz_context* c = dst.ctx();
    pdf_document* d = dst.pdf();
    int n = dst.pageCount();
    for (int pg = 0; pg < n; ++pg) {
        QSizeF sz = dst.pageSize(pg);
        if (std::abs(sz.width() - target.width()) < 0.5 && std::abs(sz.height() - target.height()) < 0.5) continue;
        guard(c, [&] {
            fz_matrix ctm;
            fz_rect mb;
            pdf_page* p = pdf_load_page(c, d, pg);
            fz_try(c) pdf_page_transform(c, p, &mb, &ctm);
            fz_always(c) fz_drop_page(c, &p->super);
            fz_catch(c) fz_rethrow(c);
            float s = float(std::min(target.width() / sz.width(), target.height() / sz.height()));
            float dx = float((target.width() - sz.width() * s) / 2), dy = float((target.height() - sz.height() * s) / 2);
            fz_matrix M = fz_concat(fz_concat(ctm, fz_scale(s, s)), fz_translate(dx, dy));
            M = fz_concat(M, fz_make_matrix(1, 0, 0, -1, 0, float(target.height())));
            pdf_obj* page = pdf_lookup_page_obj(c, d, pg);
            QByteArray pre = "q " + num(M.a) + " " + num(M.b) + " " + num(M.c) + " " + num(M.d) + " " + num(M.e) + " " + num(M.f) + " cm\n";
            wrapContents(c, d, page, pre, "Q\n");
            pdf_obj* annots = pdf_dict_get(c, page, PDF_NAME(Annots));
            for (int i = 0, k = pdf_array_len(c, annots); i < k; ++i) {
                pdf_obj* a = pdf_array_get(c, annots, i);
                if (!pdf_dict_get(c, a, PDF_NAME(Rect))) continue;
                fz_rect r = fz_transform_rect(pdf_to_rect(c, pdf_dict_get(c, a, PDF_NAME(Rect))), M);
                pdf_dict_put_rect(c, a, PDF_NAME(Rect), r);
            }
            pdf_dict_put_rect(c, page, PDF_NAME(MediaBox), fz_make_rect(0, 0, float(target.width()), float(target.height())));
            pdf_dict_del(c, page, PDF_NAME(CropBox));
            pdf_dict_put_int(c, page, PDF_NAME(Rotate), 0);
        });
    }
}

// ------------------------------------------------------------------ outline
struct Node { QString title; int page = 0; bool open = false; QList<Node> kids; };

static void remapOutline(fz_context* c, fz_document* doc, fz_outline* o, const std::map<int, int>& pageMap, QList<Node>& out) {
    for (; o; o = o->next) {
        QList<Node> kids;
        if (o->down) remapOutline(c, doc, o->down, pageMap, kids);
        int sp = -1;
        guard(c, [&] {
            fz_location loc = o->page;
            if (loc.page < 0 && o->uri) loc = fz_resolve_link(c, doc, o->uri, nullptr, nullptr);
            if (loc.page >= 0) sp = fz_page_number_from_location(c, doc, loc);
        });
        auto it = pageMap.find(sp);
        if (it == pageMap.end()) { out += kids; continue; }       // target page not part of the merge: keep children
        out.push_back(Node{o->title ? QString::fromUtf8(o->title) : QString(), it->second, o->is_open != 0, kids});
    }
}

static int visibleCount(const QList<Node>& n) {
    int t = 0;
    for (const auto& k : n) t += 1 + (k.open ? visibleCount(k.kids) : 0);
    return t;
}

static void writeItems(fz_context* c, pdf_document* d, pdf_obj* parent, const QList<Node>& nodes, int level) {
    pdf_obj* prev = nullptr;
    pdf_obj* parentRef = pdf_new_indirect(c, d, pdf_to_num(c, parent), pdf_to_gen(c, parent));
    fz_try(c) {
        for (int i = 0; i < nodes.size(); ++i) {
            const Node& nd = nodes[i];
            pdf_obj* item = pdf_add_new_dict(c, d, 8);
            QByteArray t = nd.title.toUtf8();
            pdf_dict_put_text_string(c, item, PDF_NAME(Title), t.constData());
            pdf_dict_put(c, item, PDF_NAME(Parent), parentRef);
            pdf_obj* pg = pdf_lookup_page_obj(c, d, nd.page);
            pdf_obj* dest = pdf_dict_put_array(c, item, PDF_NAME(Dest), 2);
            pdf_array_push_drop(c, dest, pdf_new_indirect(c, d, pdf_to_num(c, pg), pdf_to_gen(c, pg)));
            pdf_array_push(c, dest, PDF_NAME(Fit));
            if (!nd.kids.isEmpty()) {
                writeItems(c, d, item, nd.kids, level + 1);
                int v = visibleCount(nd.kids);
                pdf_dict_put_int(c, item, PDF_NAME(Count), nd.open ? v : -v);
            }
            if (prev) {
                pdf_dict_put(c, item, PDF_NAME(Prev), prev);
                pdf_dict_put(c, prev, PDF_NAME(Next), item);
            } else {
                pdf_dict_put(c, parent, PDF_NAME(First), item);
            }
            pdf_dict_put(c, parent, PDF_NAME(Last), item);
            prev = item;
        }
    }
    fz_always(c) pdf_drop_obj(c, parentRef);
    fz_catch(c) fz_rethrow(c);
}

static void setOutline(RawDoc& dst, const QList<Node>& top) {
    if (top.isEmpty()) return;
    fz_context* c = dst.ctx();
    pdf_document* d = dst.pdf();
    guard(c, [&] {
        pdf_obj* root = pdf_dict_get(c, pdf_trailer(c, d), PDF_NAME(Root));
        pdf_obj* outlines = pdf_add_new_dict(c, d, 4);
        fz_try(c) {
            pdf_dict_put(c, outlines, PDF_NAME(Type), PDF_NAME(Outlines));
            writeItems(c, d, outlines, top, 0);
            pdf_dict_put_int(c, outlines, PDF_NAME(Count), visibleCount(top));
            pdf_dict_put(c, root, PDF_NAME(Outlines), outlines);
        }
        fz_always(c) pdf_drop_obj(c, outlines);
        fz_catch(c) fz_rethrow(c);
    });
}

// ------------------------------------------------------------------ inspect / sort
bool naturalLess(const QString& a, const QString& b) {
    QCollator col;
    col.setNumericMode(true);
    col.setCaseSensitivity(Qt::CaseInsensitive);
    return col.compare(a, b) < 0;
}

void sortSources(QList<Source>& list, bool byDate) {
    std::stable_sort(list.begin(), list.end(), [&](const Source& a, const Source& b) {
        if (byDate && a.modified != b.modified) return a.modified < b.modified;
        return naturalLess(QFileInfo(a.path).fileName(), QFileInfo(b.path).fileName());
    });
}

SourceInfo inspect(const Source& s, int thumbSide) {
    using P = SourceInfo::Problem;
    SourceInfo info;
    info.fileSize = QFileInfo(s.path).size();
    if (isImagePath(s.path)) {
        info.isImage = true;
        QImageReader r(s.path);
        r.setAutoTransform(true);
        QImage img = r.read();
        if (img.isNull()) { info.problem = P::Invalid; info.message = tr("Cannot read this image"); return info; }
        info.totalPages = info.pageCount = 1;
        info.firstPageSize = QSizeF(img.size());
        info.thumbnail = img.scaled(thumbSide, thumbSide, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        return info;
    }
    RawDoc::Status st;
    QString err;
    auto doc = RawDoc::open(s.path, s.password, &st, &err);
    if (!doc) {
        if (st == RawDoc::Status::NeedPassword) { info.problem = P::PasswordRequired; info.message = tr("Password required"); }
        else if (st == RawDoc::Status::WrongPassword) { info.problem = P::WrongPassword; info.message = tr("Wrong password"); }
        else { info.problem = P::Invalid; info.message = err.isEmpty() ? tr("Not a valid PDF") : err; }
        return info;
    }
    try {
        info.totalPages = doc->pageCount();
        if (info.totalPages == 0) { info.problem = P::Empty; info.message = tr("The file has no pages"); return info; }
        QList<int> pages;
        QString rerr;
        if (!organise::parseRanges(s.range, info.totalPages, &pages, &rerr)) { info.problem = P::BadRange; info.message = rerr; }
        else info.pageCount = int(pages.size());
        info.firstPageSize = doc->pageSize(0);
        info.thumbnail = doc->thumbnail(0, thumbSide);
    } catch (const PdfError& e) {
        info.problem = P::Invalid;
        info.message = QString::fromUtf8(e.what());
    }
    return info;
}

// ------------------------------------------------------------------ merge
Result mergeSources(const QList<Source>& sources, const Options& o, const std::atomic<bool>* cancel, const std::function<void(int, int)>& progress) {
    Result res;
    if (sources.isEmpty()) { res.error = tr("Nothing to merge"); return res; }
    auto cancelled = [&] { return cancel && cancel->load(); };
    try {
        auto dst = RawDoc::create();
        Grafter graft(*dst);
        QList<Node> top;
        QSet<QString> fieldNames;
        for (int k = 0; k < sources.size(); ++k) {
            const Source& s = sources[k];
            if (cancelled()) { res.cancelled = true; return res; }
            const QString name = QFileInfo(s.path).fileName();
            const QString stem = QFileInfo(s.path).completeBaseName();
            const int start = dst->pageCount();
            if (isImagePath(s.path)) {
                QString err;
                if (!appendImagePage(*dst, s.path, o.image, &err)) { res.error = tr("%1: %2").arg(name, err); return res; }
                if (o.bookmarks) top.push_back(Node{stem, start, false, {}});
            } else {
                RawDoc::Status st;
                QString err;
                auto src = RawDoc::open(s.path, s.password, &st, &err);
                if (!src) {
                    res.error = tr("%1: %2").arg(name, st == RawDoc::Status::NeedPassword ? tr("password required") : st == RawDoc::Status::WrongPassword ? tr("wrong password") : err);
                    return res;
                }
                QList<int> pages;
                if (!organise::parseRanges(s.range, src->pageCount(), &pages, &err)) { res.error = tr("%1: %2").arg(name, err); return res; }
                std::map<int, int> pageMap;
                for (int i = 0; i < pages.size(); ++i) {
                    if (cancelled()) { res.cancelled = true; return res; }
                    graft.page(src->pdf(), pages[i]);
                    pageMap.emplace(pages[i], start + i);
                }
                const int end = dst->pageCount();
                if (o.keepFormFields) adoptFormFields(*dst, graft, src->pdf(), start, end, fieldNames);
                else bakeWidgets(*dst, start, end);
                if (o.bookmarks) {
                    Node n{stem, start, true, {}};
                    fz_outline* ol = nullptr;
                    guard(src->ctx(), [&] { ol = fz_load_outline(src->ctx(), &src->pdf()->super); });
                    if (ol) {
                        fz_try(src->ctx()) remapOutline(src->ctx(), &src->pdf()->super, ol, pageMap, n.kids);
                        fz_always(src->ctx()) fz_drop_outline(src->ctx(), ol);
                        fz_catch(src->ctx()) fz_rethrow(src->ctx());
                    }
                    top.push_back(n);
                }
                graft.release(src->pdf());
            }
            if (progress) progress(k + 1, int(sources.size()));
        }
        if (cancelled()) { res.cancelled = true; return res; }
        if (o.unifyPageSize && dst->pageCount() > 1) unifyPageSizes(*dst, dst->pageSize(0));
        if (o.bookmarks) setOutline(*dst, top);
        res.pages = dst->pageCount();
        res.bytes = dst->toBytes(&res.error);
    } catch (const PdfError& e) {
        res.error = QString::fromUtf8(e.what());
        res.bytes.clear();
    }
    return res;
}

} // namespace folio::merge

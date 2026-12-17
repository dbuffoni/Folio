#include <QMutexLocker>
#include "core/sec_ops.h"
#include <QBuffer>
#include <QDateTime>
#include <QImage>
#include <QDebug>
#include <QSet>
#include <cmath>
#include "core/edit_content.h"

namespace folio::sec {

static pdf_obj* trailerRoot(fz_context* c, PdfDoc& d) { return pdf_dict_get(c, pdf_trailer(c, d.pdf()), PDF_NAME(Root)); }
static pdf_obj* infoDict(fz_context* c, PdfDoc& d, bool create) {
    pdf_obj* tr = pdf_trailer(c, d.pdf());
    pdf_obj* info = pdf_dict_get(c, tr, PDF_NAME(Info));
    if (!info && create) {
        pdf_obj* n = pdf_new_dict(c, d.pdf(), 8);
        pdf_obj* ref = nullptr;
        fz_try(c) { ref = pdf_add_object(c, d.pdf(), n); pdf_dict_put(c, pdf_trailer(c, d.pdf()), PDF_NAME(Info), ref); }
        fz_always(c) { pdf_drop_obj(c, n); pdf_drop_obj(c, ref); }
        fz_catch(c) fz_rethrow(c);
        info = pdf_dict_get(c, pdf_trailer(c, d.pdf()), PDF_NAME(Info));
    }
    return info;
}

Metadata readMetadata(PdfDoc& d) {
    QMutexLocker docLock(&d.lock());   // the tile workers read the same document
    Metadata m;
    fz_context* c = d.ctx();
    guard(c, [&] {
        pdf_obj* info = infoDict(c, d, false);
        if (!info) return;
        auto get = [&](const char* k) { return QString::fromUtf8(pdf_to_text_string(c, pdf_dict_gets(c, info, k))); };
        m = {get("Title"), get("Author"), get("Subject"), get("Keywords"), get("Creator"), get("Producer")};
    });
    return m;
}

void setMetadata(PdfDoc& d, const Metadata& m) {
    d.edit(QObject::tr("Edit document properties"), [&] {
        fz_context* c = d.ctx();
        guard(c, [&] {
            pdf_obj* info = infoDict(c, d, true);
            auto put = [&](const char* k, const QString& v) {
                if (v.isEmpty()) pdf_dict_dels(c, info, k);
                else pdf_dict_put_text_string(c, info, pdf_new_name(c, k), v.toUtf8().constData());
            };
            put("Title", m.title); put("Author", m.author); put("Subject", m.subject); put("Keywords", m.keywords);
            put("Creator", m.creator); put("Producer", m.producer);
            // a stale XMP packet would still show the old values
            pdf_obj* root = trailerRoot(c, d);
            if (pdf_dict_get(c, root, PDF_NAME(Metadata))) pdf_dict_del(c, root, PDF_NAME(Metadata));
        });
    });
}

static void clearDict(fz_context* c, pdf_obj* dict) {
    while (pdf_dict_len(c, dict) > 0) pdf_dict_del(c, dict, pdf_dict_get_key(c, dict, 0));
}

void removeAllMetadata(PdfDoc& d) {
    d.edit(QObject::tr("Remove all metadata"), [&] {
        fz_context* c = d.ctx();
        guard(c, [&] {
            if (pdf_obj* info = infoDict(c, d, false)) clearDict(c, info);
            pdf_obj* root = trailerRoot(c, d);
            pdf_dict_del(c, root, PDF_NAME(Metadata));
            pdf_dict_dels(c, root, "PieceInfo");
            int n = pdf_count_pages(c, d.pdf());
            for (int i = 0; i < n; ++i) {
                pdf_obj* po = pdf_lookup_page_obj(c, d.pdf(), i);
                pdf_dict_del(c, po, PDF_NAME(Metadata));
                pdf_dict_dels(c, po, "PieceInfo");
            }
        });
    });
}

// ================================================================== hidden data
static void collectNames(fz_context* c, pdf_obj* tree, QStringList& out, int depth = 0) {
    if (!tree || depth > 20) return;
    pdf_obj* names = pdf_dict_get(c, tree, PDF_NAME(Names));
    for (int i = 0; names && i + 1 < pdf_array_len(c, names); i += 2) out << QString::fromUtf8(pdf_to_text_string(c, pdf_array_get(c, names, i)));
    pdf_obj* kids = pdf_dict_get(c, tree, PDF_NAME(Kids));
    for (int i = 0; kids && i < pdf_array_len(c, kids); ++i) collectNames(c, pdf_array_get(c, kids, i), out, depth + 1);
}

static bool isScriptAction(fz_context* c, pdf_obj* a) {
    if (!a || !pdf_is_dict(c, a)) return false;
    pdf_obj* s = pdf_dict_get(c, a, PDF_NAME(S));
    return pdf_name_eq(c, s, PDF_NAME(JavaScript)) || pdf_name_eq(c, s, PDF_NAME(Launch)) || QByteArray(pdf_to_name(c, s)) == "ImportData" || QByteArray(pdf_to_name(c, s)) == "SubmitForm";
}

HiddenReport scanHidden(PdfDoc& d) {
    QMutexLocker docLock(&d.lock());   // the tile workers read the same document
    fz_context* c = d.ctx();
    HiddenReport r;
    guard(c, [&] {
        pdf_obj* root = trailerRoot(c, d);
        collectNames(c, pdf_dict_getp(c, root, "Names/EmbeddedFiles"), r.attachments);
        if (pdf_obj* info = infoDict(c, d, false)) r.info = pdf_dict_len(c, info) > 0;
        r.xmp = pdf_dict_get(c, root, PDF_NAME(Metadata)) != nullptr;
        if (pdf_dict_getp(c, root, "Names/JavaScript")) ++r.scripts;
        if (pdf_dict_gets(c, root, "OpenAction") && isScriptAction(c, pdf_dict_gets(c, root, "OpenAction"))) ++r.scripts;
        if (pdf_dict_get(c, root, PDF_NAME(AA))) ++r.scripts;
        int n = pdf_count_pages(c, d.pdf());
        for (int i = 0; i < n; ++i) {
            pdf_obj* po = pdf_lookup_page_obj(c, d.pdf(), i);
            if (pdf_dict_gets(c, po, "Thumb")) ++r.thumbnails;
            if (pdf_dict_get(c, po, PDF_NAME(AA))) ++r.scripts;
            pdf_obj* an = pdf_dict_get(c, po, PDF_NAME(Annots));
            for (int k = 0; an && k < pdf_array_len(c, an); ++k) {
                pdf_obj* a = pdf_array_get(c, an, k);
                pdf_obj* st = pdf_dict_get(c, a, PDF_NAME(Subtype));
                if (pdf_name_eq(c, st, PDF_NAME(FileAttachment))) {
                    pdf_obj* fs = pdf_dict_get(c, a, PDF_NAME(FS));
                    QString nm = QString::fromUtf8(pdf_to_text_string(c, pdf_dict_get(c, fs, PDF_NAME(UF))));
                    if (nm.isEmpty()) nm = QString::fromUtf8(pdf_to_text_string(c, pdf_dict_get(c, fs, PDF_NAME(F))));
                    r.attachments << (nm.isEmpty() ? QObject::tr("Attachment on page %1").arg(i + 1) : nm);
                }
                if (isScriptAction(c, pdf_dict_get(c, a, PDF_NAME(A))) || pdf_dict_get(c, a, PDF_NAME(AA))) ++r.scripts;
                if (!pdf_name_eq(c, st, PDF_NAME(Widget)) && !pdf_name_eq(c, st, PDF_NAME(Link)) && pdf_dict_get(c, a, PDF_NAME(T))) ++r.commentAuthors;
            }
        }
    });
    return r;
}

HiddenReport removeHidden(PdfDoc& d, int flags) {
    d.edit(QObject::tr("Remove hidden data"), [&] {
        fz_context* c = d.ctx();
        guard(c, [&] {
            pdf_obj* root = trailerRoot(c, d);
            if (flags & Attachments) {
                pdf_obj* names = pdf_dict_get(c, root, PDF_NAME(Names));
                if (names) pdf_dict_del(c, names, PDF_NAME(EmbeddedFiles));
                pdf_dict_dels(c, root, "AF");
            }
            if (flags & InfoDict) if (pdf_obj* info = infoDict(c, d, false)) clearDict(c, info);
            if (flags & Xmp) pdf_dict_del(c, root, PDF_NAME(Metadata));
            if (flags & Scripts) {
                if (pdf_obj* names = pdf_dict_get(c, root, PDF_NAME(Names))) pdf_dict_del(c, names, PDF_NAME(JavaScript));
                if (isScriptAction(c, pdf_dict_gets(c, root, "OpenAction"))) pdf_dict_dels(c, root, "OpenAction");
                pdf_dict_del(c, root, PDF_NAME(AA));
            }
            int n = pdf_count_pages(c, d.pdf());
            for (int i = 0; i < n; ++i) {
                pdf_obj* po = pdf_lookup_page_obj(c, d.pdf(), i);
                if (flags & Thumbnails) pdf_dict_dels(c, po, "Thumb");
                if (flags & Scripts) pdf_dict_del(c, po, PDF_NAME(AA));
                pdf_obj* an = pdf_dict_get(c, po, PDF_NAME(Annots));
                for (int k = pdf_array_len(c, an) - 1; an && k >= 0; --k) {
                    pdf_obj* a = pdf_array_get(c, an, k);
                    pdf_obj* st = pdf_dict_get(c, a, PDF_NAME(Subtype));
                    if ((flags & Attachments) && pdf_name_eq(c, st, PDF_NAME(FileAttachment))) { pdf_array_delete(c, an, k); continue; }
                    if (flags & Scripts) {
                        if (isScriptAction(c, pdf_dict_get(c, a, PDF_NAME(A)))) pdf_dict_del(c, a, PDF_NAME(A));
                        pdf_dict_del(c, a, PDF_NAME(AA));
                    }
                    if ((flags & CommentAuthors) && !pdf_name_eq(c, st, PDF_NAME(Widget)) && !pdf_name_eq(c, st, PDF_NAME(Link))) pdf_dict_del(c, a, PDF_NAME(T));
                }
            }
        });
    });
    return scanHidden(d);
}

// ================================================================== redaction
static QRectF toQ(fz_rect r) { return QRectF(r.x0, r.y0, r.x1 - r.x0, r.y1 - r.y0); }

QVector<QRectF> redactMarks(PdfDoc& d, int page) {
    QMutexLocker docLock(&d.lock());   // the tile workers read the same document
    fz_context* c = d.ctx();
    QVector<QRectF> out;
    guard(c, [&] {
        PdfDoc::PageRef pr(d, page);
        pdf_page* pp = pr.pdfPage();
        for (pdf_annot* a = pdf_first_annot(c, pp); a; a = pdf_next_annot(c, a))
            if (pdf_annot_type(c, a) == PDF_ANNOT_REDACT) out << toQ(pdf_bound_annot(c, a));
    });
    return out;
}

void addRedactMark(PdfDoc& d, int page, const QRectF& r) {
    d.edit(QObject::tr("Mark for redaction"), [&] {
        fz_context* c = d.ctx();
        guard(c, [&] {
            PdfDoc::PageRef pr(d, page);
            pdf_page* pp = pr.pdfPage();
            pdf_annot* a = pdf_create_annot(c, pp, PDF_ANNOT_REDACT);
            fz_try(c) {
                QRectF u = r.normalized();   // annotation API works in page space
                pdf_set_annot_rect(c, a, fz_make_rect(float(u.left()), float(u.top()), float(u.right()), float(u.bottom())));
                pdf_update_annot(c, a);
            }
            fz_always(c) pdf_drop_annot(c, a);
            fz_catch(c) fz_rethrow(c);
        });
    }, {page});
}

void clearRedactMarks(PdfDoc& d, int page) {
    d.edit(QObject::tr("Clear redaction marks"), [&] {
        fz_context* c = d.ctx();
        guard(c, [&] {
            PdfDoc::PageRef pr(d, page);
            pdf_page* pp = pr.pdfPage();
            QList<pdf_annot*> del;
            for (pdf_annot* a = pdf_first_annot(c, pp); a; a = pdf_next_annot(c, a)) if (pdf_annot_type(c, a) == PDF_ANNOT_REDACT) del << a;
            for (pdf_annot* a : del) pdf_delete_annot(c, pp, a);
        });
    }, {page});
}

// replace the whole page by one image of its current look
static void rasterisePage(PdfDoc& d, int page, const QList<QRectF>& marks, int dpi) {
    fz_context* c = d.ctx();
    QSizeF ps = d.pageSize(page);
    double scale = dpi / 72.0;
    QByteArray jpeg;
    int pw = 0, ph = 0;
    guard(c, [&] {
        PdfDoc::PageRef pr(d, page);
        pdf_page* pp = pr.pdfPage();
        QList<pdf_annot*> del;
        for (pdf_annot* a = pdf_first_annot(c, pp); a; a = pdf_next_annot(c, a)) if (pdf_annot_type(c, a) == PDF_ANNOT_REDACT) del << a;
        for (pdf_annot* a : del) pdf_delete_annot(c, pp, a);
        fz_matrix ctm = fz_scale(float(scale), float(scale));
        fz_rect b = fz_bound_page(c, pr.page);
        fz_irect ib = fz_round_rect(fz_transform_rect(b, ctm));
        fz_pixmap* pix = fz_new_pixmap_with_bbox(c, fz_device_rgb(c), ib, nullptr, 0);
        fz_device* dev = nullptr; fz_buffer* buf = nullptr;
        fz_try(c) {
            fz_clear_pixmap_with_value(c, pix, 0xff);
            dev = fz_new_draw_device(c, ctm, pix);
            fz_run_page(c, pr.page, dev, fz_identity, nullptr);
            fz_close_device(c, dev);
            // paint the marks black so even the rendered pixels are gone
            for (const QRectF& m : marks) {
                fz_irect r = fz_round_rect(fz_transform_rect(fz_make_rect(float(m.left()), float(m.top()), float(m.right()), float(m.bottom())), ctm));
                r = fz_intersect_irect(r, ib);
                if (fz_is_empty_irect(r)) continue;
                for (int y = r.y0; y < r.y1; ++y) {
                    unsigned char* row = fz_pixmap_samples(c, pix) + size_t(y - ib.y0) * fz_pixmap_stride(c, pix) + size_t(r.x0 - ib.x0) * 3;
                    memset(row, 0, size_t(r.x1 - r.x0) * 3);
                }
            }
            pw = fz_pixmap_width(c, pix); ph = fz_pixmap_height(c, pix);
            QImage qi(fz_pixmap_samples(c, pix), pw, ph, int(fz_pixmap_stride(c, pix)), QImage::Format_RGB888);
            QBuffer qb(&jpeg); qb.open(QIODevice::WriteOnly);
            qi.save(&qb, "JPEG", 90);
        }
        fz_always(c) { fz_drop_device(c, dev); fz_drop_buffer(c, buf); fz_drop_pixmap(c, pix); }
        fz_catch(c) fz_rethrow(c);
    });
    // new content: one image, own resources, no annotations/thumbnail
    guard(c, [&] {
        pdf_obj* po = pdf_lookup_page_obj(c, d.pdf(), page);
        pdf_obj* res = pdf_new_dict(c, d.pdf(), 2);
        fz_try(c) pdf_dict_put(c, po, PDF_NAME(Resources), res);
        fz_always(c) pdf_drop_obj(c, res);
        fz_catch(c) fz_rethrow(c);
        pdf_dict_del(c, po, PDF_NAME(Annots));
        pdf_dict_dels(c, po, "Thumb");
        pdf_dict_del(c, po, PDF_NAME(AA));
    });
    QSize px;
    pdf_obj* xo = edit::addImageObject(d, jpeg, &px);
    QByteArray nm;
    try { nm = edit::addResource(d, page, "XObject", "FolioRaster", xo); } catch (...) { pdf_drop_obj(c, xo); throw; }
    pdf_drop_obj(c, xo);
    QByteArray ops = edit::matrixOps(edit::upFrame(d, page)) + '\n' + edit::fmt(ps.width()) + " 0 0 " + edit::fmt(ps.height()) + " 0 0 cm /" + nm + " Do";
    edit::setPageContent(d, page, ops);
    (void)pw; (void)ph;
}

QList<int> applyRedactions(PdfDoc& d, const RedactOptions& o) {
    QList<int> pages = o.pages;
    if (pages.isEmpty()) for (int i = 0; i < d.pageCount(); ++i) if (!redactMarks(d, i).isEmpty()) pages << i;
    if (pages.isEmpty()) return {};
    QMap<int, QList<QRectF>> marks;
    for (int p : pages) { auto m = redactMarks(d, p); marks[p] = QList<QRectF>(m.begin(), m.end()); }
    d.edit(QObject::tr("Apply redactions"), [&] {
        fz_context* c = d.ctx();
        for (int p : pages) {
            if (o.rasterise) rasterisePage(d, p, marks[p], o.dpi);
            else guard(c, [&] {
                PdfDoc::PageRef pr(d, p);
                pdf_redact_options ro{1, PDF_REDACT_IMAGE_PIXELS};
                pdf_redact_page(c, d.pdf(), pr.pdfPage(), &ro);
            });
        }
        if (o.scrubMetadata) {
            guard(c, [&] {
                if (pdf_obj* info = infoDict(c, d, false)) clearDict(c, info);
                pdf_dict_del(c, trailerRoot(c, d), PDF_NAME(Metadata));
            });
        }
    }, pages);
    return pages;
}

// ================================================================== passwords
bool saveProtectedCopy(PdfDoc& d, const QString& path, const QString& user, const QString& owner, QString* error) {
    if (user.isEmpty() && owner.isEmpty()) { if (error) *error = QObject::tr("Enter a password."); return false; }
    SaveOptions o; o.userPassword = user; o.ownerPassword = owner.isEmpty() ? user + QStringLiteral("-owner") : owner;
    return d.save(path, o, error);
}
bool saveUnprotectedCopy(PdfDoc& d, const QString& path, QString* error) {
    SaveOptions o; o.removeEncryption = true;
    return d.save(path, o, error);
}

} // namespace folio::sec

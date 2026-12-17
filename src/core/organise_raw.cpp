#include "core/organise_raw.h"
#include <QFile>

namespace folio::raw {


std::unique_ptr<RawDoc> RawDoc::open(const QString& path, const QString& password, Status* st, QString* err) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (st) *st = Status::Invalid;
        if (err) *err = f.errorString();
        return nullptr;
    }
    // Read into memory: the file may be replaced while a long job runs, and the worker keeps a stable view.
    return openData(f.readAll(), password, st, err);
}

std::unique_ptr<RawDoc> RawDoc::openData(const QByteArray& data, const QString& password, Status* st, QString* err) {
    std::unique_ptr<RawDoc> d(new RawDoc);
    d->m_ctx = threadContext();
    d->m_data = data;
    fz_context* c = d->m_ctx;
    if (st) *st = Status::Ok;
    try {
        guard(c, [&] {
            fz_stream* s = fz_open_memory(c, reinterpret_cast<const unsigned char*>(d->m_data.constData()), size_t(d->m_data.size()));
            fz_try(c) d->m_doc = fz_open_document_with_stream(c, "application/pdf", s);
            fz_always(c) fz_drop_stream(c, s);
            fz_catch(c) fz_rethrow(c);
        });
        guard(c, [&] { d->m_pdf = pdf_specifics(c, d->m_doc); });
        if (!d->m_pdf) throw PdfError("Not a PDF document");
        int needs = 0;
        guard(c, [&] { needs = fz_needs_password(c, d->m_doc); });
        if (needs) {
            int ok = 0;
            if (!password.isEmpty()) {
                QByteArray pw = password.toUtf8();
                guard(c, [&] { ok = fz_authenticate_password(c, d->m_doc, pw.constData()); });
            }
            if (!ok) {
                if (st) *st = password.isEmpty() ? Status::NeedPassword : Status::WrongPassword;
                if (err) *err = QStringLiteral("Password required");
                return nullptr;
            }
        }
    } catch (const PdfError& e) {
        if (st) *st = Status::Invalid;
        if (err) *err = QString::fromUtf8(e.what());
        return nullptr;
    }
    return d;
}

std::unique_ptr<RawDoc> RawDoc::create() {
    std::unique_ptr<RawDoc> d(new RawDoc);
    d->m_ctx = threadContext();
    guard(d->m_ctx, [&] {
        d->m_pdf = pdf_create_document(d->m_ctx);
        d->m_doc = &d->m_pdf->super;
    });
    return d;
}

RawDoc::~RawDoc() {
    if (m_doc && m_ctx) fz_drop_document(m_ctx, m_doc);
}

int RawDoc::pageCount() const {
    int n = 0;
    guard(m_ctx, [&] { n = pdf_count_pages(m_ctx, m_pdf); });
    return n;
}

QSizeF RawDoc::pageSize(int page) const {
    fz_rect r = fz_empty_rect;
    guard(m_ctx, [&] {
        fz_page* p = fz_load_page(m_ctx, m_doc, page);
        fz_try(m_ctx) r = fz_bound_page(m_ctx, p);
        fz_always(m_ctx) fz_drop_page(m_ctx, p);
        fz_catch(m_ctx) fz_rethrow(m_ctx);
    });
    return QSizeF(r.x1 - r.x0, r.y1 - r.y0);
}

QImage RawDoc::render(int page, double scale) const {
    QImage img;
    fz_pixmap* pix = nullptr;
    guard(m_ctx, [&] {
        fz_page* p = fz_load_page(m_ctx, m_doc, page);
        fz_try(m_ctx) {
            fz_matrix m = fz_scale(float(scale), float(scale));
            fz_rect b = fz_transform_rect(fz_bound_page(m_ctx, p), m);
            fz_irect ib = fz_round_rect(b);
            pix = fz_new_pixmap_with_bbox(m_ctx, fz_device_bgr(m_ctx), ib, nullptr, 1);
            fz_clear_pixmap_with_value(m_ctx, pix, 255);
            fz_device* dev = fz_new_draw_device(m_ctx, m, pix);
            fz_try(m_ctx) fz_run_page(m_ctx, p, dev, fz_identity, nullptr);
            fz_always(m_ctx) { fz_close_device(m_ctx, dev); fz_drop_device(m_ctx, dev); }
            fz_catch(m_ctx) fz_rethrow(m_ctx);
            int w = fz_pixmap_width(m_ctx, pix), h = fz_pixmap_height(m_ctx, pix), stride = fz_pixmap_stride(m_ctx, pix);
            img = QImage(w, h, QImage::Format_RGB32);
            const unsigned char* s = fz_pixmap_samples(m_ctx, pix);
            for (int y = 0; y < h; ++y) memcpy(img.scanLine(y), s + size_t(y) * stride, size_t(w) * 4);
        }
        fz_always(m_ctx) { fz_drop_pixmap(m_ctx, pix); fz_drop_page(m_ctx, p); }
        fz_catch(m_ctx) fz_rethrow(m_ctx);
    });
    return img;
}

QImage RawDoc::thumbnail(int page, int maxSide) const {
    QSizeF s = pageSize(page);
    return render(page, maxSide / std::max(1.0, std::max(s.width(), s.height())));
}

QByteArray RawDoc::toBytes(QString* err, bool compress) const {
    QByteArray out;
    try {
        pdf_write_options w = pdf_default_write_options;
        w.do_compress = compress; w.do_compress_images = compress; w.do_compress_fonts = compress;
        w.do_garbage = 1;
        guard(m_ctx, [&] {
            fz_buffer* buf = fz_new_buffer(m_ctx, 1 << 16);
            fz_output* fo = nullptr;
            fz_try(m_ctx) {
                fo = fz_new_output_with_buffer(m_ctx, buf);
                pdf_write_document(m_ctx, m_pdf, fo, &w);
                fz_close_output(m_ctx, fo);
                unsigned char* data = nullptr;
                size_t n = fz_buffer_storage(m_ctx, buf, &data);
                out = QByteArray(reinterpret_cast<const char*>(data), qsizetype(n));
            }
            fz_always(m_ctx) { fz_drop_output(m_ctx, fo); fz_drop_buffer(m_ctx, buf); }
            fz_catch(m_ctx) fz_rethrow(m_ctx);
        });
    } catch (const PdfError& e) {
        if (err) *err = QString::fromUtf8(e.what());
        return {};
    }
    return out;
}

bool RawDoc::saveTo(const QString& path, QString* err) const {
    QByteArray b = toBytes(err);
    if (b.isEmpty()) return false;
    QString tmp = path + QStringLiteral(".folio-tmp");
    QFile f(tmp);
    if (!f.open(QIODevice::WriteOnly) || f.write(b) != b.size()) {
        if (err) *err = f.errorString();
        f.close(); QFile::remove(tmp);
        return false;
    }
    f.close();
    QFile::remove(path);
    if (!QFile::rename(tmp, path)) {
        if (err) *err = QStringLiteral("Cannot write %1").arg(path);
        QFile::remove(tmp);
        return false;
    }
    return true;
}

Grafter::~Grafter() {
    for (auto& kv : m_src) {
        if (kv.second.map) pdf_drop_graft_map(m_ctx, kv.second.map);
        for (auto& f : kv.second.fields) pdf_drop_obj(m_ctx, f.second);
    }
}

pdf_graft_map* Grafter::mapFor(pdf_document* src) {
    SrcState& st = m_src[src];
    if (!st.map) guard(m_ctx, [&] { st.map = pdf_new_graft_map(m_ctx, m_dst); });
    return st.map;
}

void Grafter::release(pdf_document* src) {
    auto it = m_src.find(src);
    if (it == m_src.end()) return;
    if (it->second.map) pdf_drop_graft_map(m_ctx, it->second.map);
    for (auto& f : it->second.fields) pdf_drop_obj(m_ctx, f.second);
    m_src.erase(it);
}

void Grafter::page(pdf_document* src, int srcPage, int at) {
    pdf_graft_map* map = mapFor(src);
    SrcState& st = m_src[src];
    int dstObj = 0, srcObj = 0;
    guard(m_ctx, [&] {
        pdf_graft_mapped_page(m_ctx, map, at, src, srcPage);
        int idx = at < 0 ? pdf_count_pages(m_ctx, m_dst) - 1 : at;
        dstObj = pdf_to_num(m_ctx, pdf_lookup_page_obj(m_ctx, m_dst, idx));
        srcObj = pdf_to_num(m_ctx, pdf_lookup_page_obj(m_ctx, src, srcPage));
    });
    st.pending.push_back({srcPage, dstObj});
    st.pageObjs.emplace(srcObj, dstObj);
}

void Grafter::ensureNames() {
    if (m_namesInit) return;
    m_namesInit = true;
    guard(m_ctx, [&] {
        pdf_obj* form = pdf_dict_get(m_ctx, pdf_dict_get(m_ctx, pdf_trailer(m_ctx, m_dst), PDF_NAME(Root)), PDF_NAME(AcroForm));
        pdf_obj* fields = pdf_dict_get(m_ctx, form, PDF_NAME(Fields));
        for (int i = 0, n = pdf_array_len(m_ctx, fields); i < n; ++i) {
            pdf_obj* t = pdf_dict_get(m_ctx, pdf_array_get(m_ctx, fields, i), PDF_NAME(T));
            if (t) m_names.insert(QString::fromUtf8(pdf_to_text_string(m_ctx, t)));
        }
    });
}

// Clone of a source field (or widget) into the destination, without page links; parents are cloned recursively and
// the clone is added to its parent's /Kids. Root fields are registered in /AcroForm /Fields (renamed on collision).
pdf_obj* Grafter::cloneField(pdf_document* src, SrcState& st, pdf_obj* f) {
    fz_context* c = m_ctx;
    int num = pdf_to_num(c, f);
    if (num > 0) { auto it = st.fields.find(num); if (it != st.fields.end()) return it->second; }
    pdf_obj* d = pdf_new_dict(c, m_dst, 16);
    pdf_obj* ref = nullptr;
    fz_try(c) {
        for (int i = 0, n = pdf_dict_len(c, f); i < n; ++i) {
            pdf_obj* k = pdf_dict_get_key(c, f, i);
            if (k == PDF_NAME(P) || k == PDF_NAME(Parent) || k == PDF_NAME(Kids) || k == PDF_NAME(Popup) || k == PDF_NAME(IRT)) continue;
            pdf_dict_put_drop(c, d, k, pdf_graft_mapped_object(c, st.map, pdf_dict_get_val(c, f, i)));
        }
        ref = pdf_add_object(c, m_dst, d);
        if (num > 0) st.fields[num] = pdf_keep_obj(c, ref);
        pdf_obj* parent = pdf_dict_get(c, f, PDF_NAME(Parent));
        if (parent) {
            pdf_obj* pc = cloneField(src, st, parent);
            pdf_dict_put(c, ref, PDF_NAME(Parent), pc);
            pdf_obj* kids = pdf_dict_get(c, pc, PDF_NAME(Kids));
            if (!kids) kids = pdf_dict_put_array(c, pc, PDF_NAME(Kids), 4);
            pdf_array_push(c, kids, ref);
        } else {
            // root field: AcroForm
            pdf_obj* root = pdf_dict_get(c, pdf_trailer(c, m_dst), PDF_NAME(Root));
            pdf_obj* form = pdf_dict_get(c, root, PDF_NAME(AcroForm));
            if (!form) {
                form = pdf_dict_put_dict(c, root, PDF_NAME(AcroForm), 4);
                pdf_dict_put_array(c, form, PDF_NAME(Fields), 8);
            }
            if (!st.formInit) {
                st.formInit = true;
                pdf_obj* sform = pdf_dict_get(c, pdf_dict_get(c, pdf_trailer(c, src), PDF_NAME(Root)), PDF_NAME(AcroForm));
                for (pdf_obj* key : {PDF_NAME(DA), PDF_NAME(DR), PDF_NAME(Q)})
                    if (pdf_obj* v = pdf_dict_get(c, sform, key); v && !pdf_dict_get(c, form, key)) pdf_dict_put_drop(c, form, key, pdf_graft_mapped_object(c, st.map, v));
            }
            ensureNames();
            pdf_obj* t = pdf_dict_get(c, ref, PDF_NAME(T));
            if (t) {
                QString q = QString::fromUtf8(pdf_to_text_string(c, t));
                if (m_names.contains(q)) {
                    int k = 2;
                    while (m_names.contains(q + QStringLiteral("_%1").arg(k))) ++k;
                    q += QStringLiteral("_%1").arg(k);
                    QByteArray u = q.toUtf8();
                    pdf_dict_put_text_string(c, ref, PDF_NAME(T), u.constData());
                }
                m_names.insert(q);
            }
            pdf_obj* fields = pdf_dict_get(c, form, PDF_NAME(Fields));
            if (!fields) fields = pdf_dict_put_array(c, form, PDF_NAME(Fields), 8);
            pdf_array_push(c, fields, ref);
        }
    }
    fz_always(c) pdf_drop_obj(c, d);
    fz_catch(c) { pdf_drop_obj(c, ref); fz_rethrow(c); }
    // `ref` is owned by st.fields (kept) when it has an object number; return a borrowed pointer
    if (num > 0) pdf_drop_obj(c, ref);
    return ref;
}

void Grafter::copyAnnots(pdf_document* src, SrcState& st, const Pending& p) {
    fz_context* c = m_ctx;
    pdf_obj* sp = pdf_lookup_page_obj(c, src, p.srcPage);
    pdf_obj* sannots = pdf_dict_get(c, sp, PDF_NAME(Annots));
    int n = pdf_array_len(c, sannots);
    if (n == 0) return;
    pdf_obj* dp = pdf_load_object(c, m_dst, p.dstObj);
    pdf_obj* dstPageRef = pdf_new_indirect(c, m_dst, p.dstObj, 0);
    fz_try(c) {
        pdf_obj* dannots = pdf_dict_get(c, dp, PDF_NAME(Annots));
        if (!dannots) dannots = pdf_dict_put_array(c, dp, PDF_NAME(Annots), n);
        for (int i = 0; i < n; ++i) {
            pdf_obj* a = pdf_array_get(c, sannots, i);
            if (!pdf_is_dict(c, a)) continue;
            pdf_obj* sub = pdf_dict_get(c, a, PDF_NAME(Subtype));
            if (sub == PDF_NAME(Popup)) continue;
            pdf_obj* clone = nullptr;
            if (sub == PDF_NAME(Widget)) {
                clone = cloneField(src, st, a);
                pdf_dict_put(c, clone, PDF_NAME(P), dstPageRef);
                pdf_array_push(c, dannots, clone);
                continue;
            }
            // plain annotation / link: shallow clone, then fix up the page references
            pdf_obj* d = pdf_new_dict(c, m_dst, 16);
            pdf_obj* ref = nullptr;
            fz_try(c) {
                bool drop = false;
                for (int k = 0, kn = pdf_dict_len(c, a); k < kn; ++k) {
                    pdf_obj* key = pdf_dict_get_key(c, a, k);
                    if (key == PDF_NAME(P) || key == PDF_NAME(Parent) || key == PDF_NAME(Popup) || key == PDF_NAME(IRT)) continue;
                    if (sub == PDF_NAME(Link) && (key == PDF_NAME(Dest) || key == PDF_NAME(A))) continue;
                    pdf_dict_put_drop(c, d, key, pdf_graft_mapped_object(c, st.map, pdf_dict_get_val(c, a, k)));
                }
                if (sub == PDF_NAME(Link)) {
                    pdf_obj* dest = pdf_dict_get(c, a, PDF_NAME(Dest));
                    pdf_obj* act = pdf_dict_get(c, a, PDF_NAME(A));
                    bool goTo = act && pdf_dict_get(c, act, PDF_NAME(S)) == PDF_NAME(GoTo);
                    if (goTo) dest = pdf_dict_get(c, act, PDF_NAME(D));
                    if (dest && !goTo && !act) goTo = true;      // plain /Dest
                    if (goTo) {
                        // internal link: keep only when the target page was copied too
                        pdf_obj* first = pdf_is_array(c, dest) ? pdf_array_get(c, dest, 0) : nullptr;
                        auto it = first ? st.pageObjs.find(pdf_to_num(c, first)) : st.pageObjs.end();
                        if (it == st.pageObjs.end() && src == m_dst && first) {
                            // duplicating inside one document: a link to a page that was not copied keeps its original target
                            if (act) pdf_dict_put_drop(c, d, PDF_NAME(A), pdf_copy_dict(c, act));
                            else pdf_dict_put_drop(c, d, PDF_NAME(Dest), pdf_copy_array(c, dest));
                        } else if (it == st.pageObjs.end()) drop = true;
                        else {
                            pdf_obj* nd = pdf_new_array(c, m_dst, pdf_array_len(c, dest));
                            fz_try(c) {
                                pdf_array_push_drop(c, nd, pdf_new_indirect(c, m_dst, it->second, 0));
                                for (int k = 1, kn = pdf_array_len(c, dest); k < kn; ++k) pdf_array_push(c, nd, pdf_array_get(c, dest, k));
                                if (act) {
                                    pdf_obj* na = pdf_new_dict(c, m_dst, 2);
                                    pdf_dict_put(c, na, PDF_NAME(S), PDF_NAME(GoTo));
                                    pdf_dict_put(c, na, PDF_NAME(D), nd);
                                    pdf_dict_put_drop(c, d, PDF_NAME(A), na);
                                } else pdf_dict_put(c, d, PDF_NAME(Dest), nd);
                            }
                            fz_always(c) pdf_drop_obj(c, nd);
                            fz_catch(c) fz_rethrow(c);
                        }
                    } else if (act) {
                        pdf_dict_put_drop(c, d, PDF_NAME(A), pdf_graft_mapped_object(c, st.map, act));
                    }
                }
                if (!drop) {
                    pdf_dict_put(c, d, PDF_NAME(P), dstPageRef);
                    ref = pdf_add_object(c, m_dst, d);
                    pdf_array_push(c, dannots, ref);
                }
            }
            fz_always(c) { pdf_drop_obj(c, d); pdf_drop_obj(c, ref); }
            fz_catch(c) fz_rethrow(c);
        }
    }
    fz_always(c) { pdf_drop_obj(c, dstPageRef); pdf_drop_obj(c, dp); }
    fz_catch(c) fz_rethrow(c);
}

void Grafter::finish(pdf_document* src) {
    auto it = m_src.find(src);
    if (it == m_src.end()) return;
    SrcState& st = it->second;
    guard(m_ctx, [&] { for (const Pending& p : st.pending) copyAnnots(src, st, p); });
    st.pending.clear();
}

void rearrange(RawDoc& doc, const QList<int>& order) {
    QVector<int> o(order.begin(), order.end());
    fz_context* c = doc.ctx();
    guard(c, [&] { pdf_rearrange_pages(c, doc.pdf(), int(o.size()), o.data()); });
}

} // namespace folio::raw

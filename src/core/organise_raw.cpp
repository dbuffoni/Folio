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
    for (auto& kv : m_maps) pdf_drop_graft_map(m_dst.ctx(), kv.second);
}

pdf_graft_map* Grafter::mapFor(pdf_document* src) {
    auto it = m_maps.find(src);
    if (it != m_maps.end()) return it->second;
    fz_context* c = m_dst.ctx();
    pdf_graft_map* m = nullptr;
    guard(c, [&] { m = pdf_new_graft_map(c, m_dst.pdf()); });
    m_maps.emplace(src, m);
    return m;
}

void Grafter::release(pdf_document* src) {
    auto it = m_maps.find(src);
    if (it == m_maps.end()) return;
    pdf_drop_graft_map(m_dst.ctx(), it->second);
    m_maps.erase(it);
}

void Grafter::page(pdf_document* src, int srcPage, int at) {
    fz_context* c = m_dst.ctx();
    pdf_graft_map* map = mapFor(src);
    guard(c, [&] { pdf_graft_mapped_page(c, map, at, src, srcPage); });
}

void rearrange(RawDoc& doc, const QList<int>& order) {
    QVector<int> o(order.begin(), order.end());
    fz_context* c = doc.ctx();
    guard(c, [&] { pdf_rearrange_pages(c, doc.pdf(), int(o.size()), o.data()); });
}

} // namespace folio::raw

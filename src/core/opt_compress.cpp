#include "core/opt_compress.h"
#include "core/edit_content.h"
#include "core/mu.h"
#include <QBuffer>
#include <QHash>
#include <QImage>
#include <QSet>
#include <algorithm>
#include <cmath>

namespace folio::opt {

CompressOptions presetOptions(Preset p) {
    switch (p) {
    case Preset::Light: return {200, 200, 85};
    case Preset::Strong: return {96, 96, 55};
    default: return {150, 150, 75};
    }
}

namespace {
struct Usage { double w = 0, h = 0; bool unknown = false; };
using UsageMap = QHash<int, Usage>;

QByteArray streamBytes(fz_context* c, pdf_obj* s) {
    QByteArray out;
    if (!pdf_is_stream(c, s)) return out;
    fz_buffer* b = pdf_load_stream(c, s);
    unsigned char* d = nullptr; size_t n = fz_buffer_storage(c, b, &d);
    out = QByteArray(reinterpret_cast<const char*>(d), qsizetype(n));
    fz_drop_buffer(c, b);
    return out;
}

QTransform toQ(fz_matrix m) { return QTransform(m.a, m.b, m.c, m.d, m.e, m.f); }

void walk(fz_context* c, const QByteArray& data, pdf_obj* res, QTransform base, UsageMap& usage, bool unknown, int depth) {
    if (depth > 6) return;
    const auto ops = edit::parseContent(data);
    QTransform ctm = base;
    QVector<QTransform> st;
    for (const auto& op : ops) {
        if (op.name == "q") st.push_back(ctm);
        else if (op.name == "Q") { if (!st.isEmpty()) ctm = st.takeLast(); }
        else if (op.name == "cm" && op.args.size() == 6) ctm = QTransform(op.args[0].toDouble(), op.args[1].toDouble(), op.args[2].toDouble(), op.args[3].toDouble(), op.args[4].toDouble(), op.args[5].toDouble()) * ctm;
        else if (op.name == "Do" && op.args.size() == 1) {
            pdf_obj* xo = pdf_dict_gets(c, pdf_dict_get(c, res, PDF_NAME(XObject)), op.args[0].mid(1).constData());
            if (!xo) continue;
            pdf_obj* sub = pdf_dict_get(c, xo, PDF_NAME(Subtype));
            if (pdf_name_eq(c, sub, PDF_NAME(Image))) {
                Usage& u = usage[pdf_to_num(c, xo)];
                u.w = std::max(u.w, std::hypot(ctm.m11(), ctm.m12()));
                u.h = std::max(u.h, std::hypot(ctm.m21(), ctm.m22()));
                if (unknown) u.unknown = true;
            } else if (pdf_name_eq(c, sub, PDF_NAME(Form))) {
                pdf_obj* r = pdf_dict_get(c, xo, PDF_NAME(Resources));
                QTransform m = toQ(pdf_to_matrix(c, pdf_dict_get(c, xo, PDF_NAME(Matrix))));
                walk(c, streamBytes(c, xo), r ? r : res, m * ctm, usage, unknown, depth + 1);
            }
        }
    }
}

void scanUsage(fz_context* c, pdf_document* doc, UsageMap& usage) {
    int n = pdf_count_pages(c, doc);
    for (int i = 0; i < n; ++i) {
        pdf_obj* po = pdf_lookup_page_obj(c, doc, i);
        pdf_obj* res = pdf_dict_get_inheritable(c, po, PDF_NAME(Resources));
        pdf_obj* contents = pdf_dict_get(c, po, PDF_NAME(Contents));
        QByteArray data;
        if (pdf_is_array(c, contents)) for (int k = 0; k < pdf_array_len(c, contents); ++k) data += streamBytes(c, pdf_array_get(c, contents, k)) + '\n';
        else data = streamBytes(c, contents);
        if (res) walk(c, data, res, QTransform(), usage, false, 0);
        // appearance streams of annotations: their scale is not known here, so their images stay as they are
        pdf_obj* an = pdf_dict_get(c, po, PDF_NAME(Annots));
        for (int k = 0; an && k < pdf_array_len(c, an); ++k) {
            pdf_obj* n0 = pdf_dict_getp(c, pdf_array_get(c, an, k), "AP/N");
            auto one = [&](pdf_obj* s) { if (pdf_is_stream(c, s)) { pdf_obj* r = pdf_dict_get(c, s, PDF_NAME(Resources)); if (r) walk(c, streamBytes(c, s), r, QTransform(), usage, true, 1); } };
            if (pdf_is_stream(c, n0)) one(n0);
            else if (pdf_is_dict(c, n0)) for (int j = 0; j < pdf_dict_len(c, n0); ++j) one(pdf_dict_get_val(c, n0, j));
        }
    }
}

struct Cand { int num; qint64 len; Usage u; };

QVector<Cand> candidates(fz_context* c, pdf_document* doc, const UsageMap& usage) {
    QVector<Cand> out;
    int total = pdf_count_objects(c, doc);
    for (int num = 1; num < total; ++num) {
        auto it = usage.find(num);
        if (it == usage.end() || it->unknown) continue;
        pdf_obj* o = pdf_new_indirect(c, doc, num, 0);
        bool ok = false; qint64 len = 0;
        fz_try(c) {
            ok = pdf_is_stream(c, o) && pdf_name_eq(c, pdf_dict_get(c, o, PDF_NAME(Subtype)), PDF_NAME(Image));
            if (ok) len = pdf_to_int(c, pdf_dict_get(c, o, PDF_NAME(Length)));
        }
        fz_always(c) pdf_drop_obj(c, o);
        fz_catch(c) ok = false;
        if (ok) out.push_back({num, len, *it});
    }
    return out;
}

// returns old/new stream sizes when the image was rewritten
bool processImage(fz_context* c, pdf_document* doc, const Cand& cd, const CompressOptions& opt, qint64* oldLen, qint64* newLen) {
    bool done = false;
    pdf_obj* o = pdf_new_indirect(c, doc, cd.num, 0);
    fz_image* img = nullptr; fz_pixmap *pix = nullptr, *scaled = nullptr; fz_buffer* buf = nullptr;
    fz_try(c) {
        pdf_obj* filter = pdf_dict_get(c, o, PDF_NAME(Filter));
        if (pdf_is_array(c, filter)) filter = pdf_array_get(c, filter, pdf_array_len(c, filter) - 1);
        QByteArray fname = pdf_is_name(c, filter) ? QByteArray(pdf_to_name(c, filter)) : QByteArray();
        bool jpeg = fname == "DCTDecode";
        bool simpleFlate = fname.isEmpty() || fname == "FlateDecode" || fname == "LZWDecode";
        pdf_obj* mask = pdf_dict_get(c, o, PDF_NAME(Mask));
        if (pdf_to_bool(c, pdf_dict_get(c, o, PDF_NAME(ImageMask))) || pdf_dict_get(c, o, PDF_NAME(SMask)) || (mask && !pdf_is_null(c, mask)) ||
            pdf_to_int(c, pdf_dict_get(c, o, PDF_NAME(BitsPerComponent))) != 8 || (!jpeg && !simpleFlate)) goto out;
        {
            img = pdf_load_image(c, doc, o);
            fz_colorspace* cs = img->colorspace;
            if (!cs || img->imagemask || img->mask) goto out;
            int type = fz_colorspace_type(c, cs);
            if (type != FZ_COLORSPACE_GRAY && type != FZ_COLORSPACE_RGB) goto out;
            int n = fz_colorspace_n(c, cs);
            if (cd.u.w < 1 || cd.u.h < 1) goto out;
            int target = n == 1 ? opt.greyDpi : opt.colourDpi;
            double eff = std::min(img->w * 72.0 / cd.u.w, img->h * 72.0 / cd.u.h);
            bool down = eff > target * 1.1;
            if (!down && !jpeg) goto out;
            int nw = img->w, nh = img->h;
            if (down) { double k = target / eff; nw = std::max(1, int(std::lround(img->w * k))); nh = std::max(1, int(std::lround(img->h * k))); }
            pix = fz_get_pixmap_from_image(c, img, nullptr, nullptr, nullptr, nullptr);
            if (pix->alpha) goto out;
            fz_pixmap* use = pix;
            if (down) { scaled = fz_scale_pixmap(c, pix, 0, 0, float(nw), float(nh), nullptr); use = scaled; }
            int w = fz_pixmap_width(c, use), h = fz_pixmap_height(c, use), st = int(fz_pixmap_stride(c, use));
            qint64 oldSize = cd.len;
            if (jpeg) {
                QImage qi(fz_pixmap_samples(c, use), w, h, st, n == 1 ? QImage::Format_Grayscale8 : QImage::Format_RGB888);
                QByteArray data; QBuffer qb(&data); qb.open(QIODevice::WriteOnly);
                qi.save(&qb, "JPEG", opt.jpegQuality);
                bool take = down ? data.size() < oldSize : data.size() < oldSize * 0.9;   // re-encode only for a real saving (FR-OPT-09)
                if (!take) goto out;
                buf = fz_new_buffer_from_copied_data(c, reinterpret_cast<const unsigned char*>(data.constData()), size_t(data.size()));
                pdf_dict_put_int(c, o, PDF_NAME(Width), w); pdf_dict_put_int(c, o, PDF_NAME(Height), h);
                pdf_dict_put(c, o, PDF_NAME(Filter), PDF_NAME(DCTDecode));
                pdf_dict_del(c, o, PDF_NAME(DecodeParms)); pdf_dict_del(c, o, PDF_NAME(Decode));
                pdf_update_stream(c, doc, o, buf, 1);
                *newLen = data.size();
            } else {
                if (!down || double(w) * h > 0.7 * double(img->w) * img->h) goto out;
                QByteArray raw; raw.reserve(w * h * n);
                for (int y = 0; y < h; ++y) raw.append(reinterpret_cast<const char*>(fz_pixmap_samples(c, use)) + size_t(y) * st, w * n);
                buf = fz_new_buffer_from_copied_data(c, reinterpret_cast<const unsigned char*>(raw.constData()), size_t(raw.size()));
                pdf_dict_put_int(c, o, PDF_NAME(Width), w); pdf_dict_put_int(c, o, PDF_NAME(Height), h);
                pdf_dict_del(c, o, PDF_NAME(Filter)); pdf_dict_del(c, o, PDF_NAME(DecodeParms)); pdf_dict_del(c, o, PDF_NAME(Decode));
                pdf_update_stream(c, doc, o, buf, 0);
                *newLen = raw.size() / 3;       // rough: Flate on the scaled raster
            }
            *oldLen = oldSize;
            done = true;
        }
        out:;
    }
    fz_always(c) { fz_drop_buffer(c, buf); fz_drop_pixmap(c, scaled); fz_drop_pixmap(c, pix); fz_drop_image(c, img); pdf_drop_obj(c, o); }
    fz_catch(c) { done = false; }
    return done;
}

struct Opened {
    fz_context* c; fz_document* fd = nullptr; pdf_document* doc = nullptr; QByteArray keep;
    Opened(const QByteArray& bytes, const QString& pw, QString* err) : c(threadContext()), keep(bytes) {
        fz_stream* s = nullptr;
        fz_try(c) {
            s = fz_open_memory(c, reinterpret_cast<const unsigned char*>(keep.constData()), size_t(keep.size()));
            fd = fz_open_document_with_stream(c, "application/pdf", s);
            doc = pdf_specifics(c, fd);
            if (!doc) fz_throw(c, FZ_ERROR_GENERIC, "not a PDF");
            if (fz_needs_password(c, fd) && !fz_authenticate_password(c, fd, pw.toUtf8().constData())) fz_throw(c, FZ_ERROR_GENERIC, "password required");
        }
        fz_always(c) fz_drop_stream(c, s);
        fz_catch(c) { if (err) *err = QString::fromUtf8(fz_caught_message(c)); doc = nullptr; }
    }
    ~Opened() { if (fd) fz_drop_document(c, fd); }
};

QByteArray writeDoc(fz_context* c, pdf_document* doc, bool lossless, QString* err) {
    QByteArray out;
    fz_buffer* buf = fz_new_buffer(c, 1 << 20);
    fz_output* fo = nullptr;
    fz_try(c) {
        pdf_write_options w = pdf_default_write_options;
        w.do_garbage = lossless ? 3 : 1;
        w.do_compress = 1; w.do_compress_images = 1; w.do_compress_fonts = 1;
        fo = fz_new_output_with_buffer(c, buf);
        pdf_write_document(c, doc, fo, &w);
        fz_close_output(c, fo);
        unsigned char* p = nullptr; size_t n = fz_buffer_storage(c, buf, &p);
        out = QByteArray(reinterpret_cast<const char*>(p), qsizetype(n));
    }
    fz_always(c) { fz_drop_output(c, fo); fz_drop_buffer(c, buf); }
    fz_catch(c) { if (err) *err = QString::fromUtf8(fz_caught_message(c)); out.clear(); }
    return out;
}
} // namespace

CompressResult compressPdf(const QByteArray& pdf, const QString& pw, const CompressOptions& o, const ProgressFn& progress, const std::atomic<bool>* cancel) {
    CompressResult r; r.before = pdf.size();
    Opened op(pdf, pw, &r.error);
    if (!op.doc) return r;
    fz_context* c = op.c;
    UsageMap usage;
    fz_try(c) scanUsage(c, op.doc, usage);
    fz_catch(c) { r.error = QString::fromUtf8(fz_caught_message(c)); return r; }
    QVector<Cand> cands = candidates(c, op.doc, usage);
    r.imagesSeen = cands.size();
    for (int i = 0; i < cands.size(); ++i) {
        if (cancel && cancel->load()) { r.cancelled = true; return r; }
        if (progress) progress(i, int(cands.size()) + 1);
        qint64 a = 0, b = 0;
        if (processImage(c, op.doc, cands[i], o, &a, &b)) ++r.imagesRewritten;
    }
    if (cancel && cancel->load()) { r.cancelled = true; return r; }
    if (progress) progress(int(cands.size()), int(cands.size()) + 1);
    QByteArray out = writeDoc(c, op.doc, true, &r.error);
    if (out.isEmpty()) return r;
    r.after = out.size();
    if (progress) progress(int(cands.size()) + 1, int(cands.size()) + 1);
    if (r.after >= r.before) { r.notSmaller = true; return r; }
    r.data = out; r.ok = true;
    return r;
}

qint64 estimateSize(const QByteArray& pdf, const QString& pw, const CompressOptions& o, const std::atomic<bool>* cancel) {
    QString err;
    Opened op(pdf, pw, &err);
    if (!op.doc) return pdf.size();
    fz_context* c = op.c;
    UsageMap usage;
    fz_try(c) scanUsage(c, op.doc, usage);
    fz_catch(c) return pdf.size();
    QVector<Cand> cands = candidates(c, op.doc, usage);
    std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.len > b.len; });
    qint64 totalImg = 0; for (const Cand& cd : cands) totalImg += cd.len;
    qint64 sampleOld = 0, sampleNew = 0;
    // measure on the three largest images by really writing the document once
    QVector<Cand> top = cands.mid(0, 3);
    qint64 baseline = pdf.size();
    for (const Cand& cd : top) {
        if (cancel && cancel->load()) return baseline;
        qint64 a = 0, b = 0;
        if (processImage(c, op.doc, cd, o, &a, &b)) { sampleOld += a; sampleNew += b; }
        else sampleOld += cd.len, sampleNew += cd.len;
    }
    if (sampleOld <= 0 || totalImg <= 0) return baseline;
    // flate downsampling reports a rough size; use the real size of the rewritten document for the measured part
    QByteArray out = writeDoc(c, op.doc, false, &err);
    if (!out.isEmpty()) {
        if (top.size() == cands.size()) return std::min<qint64>(baseline, out.size());   // every image was really re-encoded
        qint64 savedMeasured = baseline - out.size();
        qint64 topOld = 0; for (const Cand& cd : top) topOld += cd.len;
        if (topOld > 0 && savedMeasured > 0) {
            double perByte = double(savedMeasured) / double(topOld);
            return std::max<qint64>(baseline - totalImg, baseline - qint64(perByte * double(totalImg)));
        }
        return std::min<qint64>(baseline, out.size());
    }
    return baseline;
}

} // namespace folio::opt

#include "core/pdfdoc.h"
#include "core/view_reading.h"
#include <QFile>
#include <QFileInfo>
#include <QMutexLocker>
#include <QRegularExpression>
#include <cstdio>
#include <cstring>

namespace folio {

QString TextLine::text() const {
    QString s;
    for (const auto& c : chars) s += c.ch;
    return s;
}

static QRectF toQ(fz_rect r) { return QRectF(r.x0, r.y0, r.x1 - r.x0, r.y1 - r.y0); }
static fz_rect toFz(const QRectF& r) { return fz_make_rect(r.left(), r.top(), r.right(), r.bottom()); }

PdfDoc::PdfDoc() = default;

PdfDoc::~PdfDoc() {
    if (!m_ctx) return;
    for (auto& kv : m_lists) fz_drop_display_list(m_ctx, kv.second);
    if (m_doc) fz_drop_document(m_ctx, m_doc);
    fz_drop_context(m_ctx);
}

void PdfDoc::init(const QString& password, QString* error, bool* needPassword) {
    if (needPassword) *needPassword = false;
    try {
        if (!m_doc) throw PdfError("no document");
        m_pdf = pdf_specifics(m_ctx, m_doc);
        if (!m_pdf) throw PdfError("Not a PDF document");
        int needs = 0;
        guard(m_ctx, [&] { needs = fz_needs_password(m_ctx, m_doc); });
        if (needs) {
            bool ok = !password.isEmpty() && authenticate(password);
            if (!ok) {
                if (needPassword) *needPassword = true;
                throw PdfError("Password required", true);
            }
        }
    } catch (const PdfError& e) {
        if (error) *error = QString::fromUtf8(e.what());
        if (m_doc) fz_drop_document(m_ctx, m_doc);
        fz_drop_context(m_ctx);
        m_doc = nullptr; m_pdf = nullptr; m_ctx = nullptr;
    }
}

bool PdfDoc::authenticate(const QString& password) {
    int ok = 0;
    m_password = password;
    QByteArray pw = password.toUtf8();
    guard(m_ctx, [&] { ok = fz_authenticate_password(m_ctx, m_doc, pw.constData()); });
    if (ok) { QMutexLocker l(&m_mutex); invalidate({}); }
    return ok != 0;
}

PdfDoc* PdfDoc::open(const QString& path, const QString& password, QString* error, bool* needPassword, QObject* parent) {
    auto* d = new PdfDoc;
    d->setParent(parent);
    d->m_ctx = fz_clone_context(baseContext());   // one context (error stack) per document: the shared base context is not thread-safe
    try {
        QByteArray p = QFile::encodeName(path);
        guard(d->m_ctx, [&] { d->m_doc = fz_open_document(d->m_ctx, p.constData()); });
    } catch (const PdfError& e) {
        if (error) *error = QString::fromUtf8(e.what());
        delete d;
        return nullptr;
    }
    d->m_path = path;
    d->init(password, error, needPassword);
    if (!d->m_ctx) { delete d; return nullptr; }
    return d;
}

PdfDoc* PdfDoc::openData(const QByteArray& data, const QString& password, QString* error, bool* needPassword, QObject* parent) {
    auto* d = new PdfDoc;
    d->setParent(parent);
    d->m_data = data;
    d->m_ctx = fz_clone_context(baseContext());
    try {
        guard(d->m_ctx, [&] {
            fz_context* c = d->m_ctx;
            fz_stream* s = fz_open_memory(c, reinterpret_cast<const unsigned char*>(d->m_data.constData()), size_t(d->m_data.size()));
            fz_try(c) d->m_doc = fz_open_document_with_stream(c, "application/pdf", s);
            fz_always(c) fz_drop_stream(c, s);
            fz_catch(c) fz_rethrow(c);
        });
    } catch (const PdfError& e) {
        if (error) *error = QString::fromUtf8(e.what());
        delete d;
        return nullptr;
    }
    d->init(password, error, needPassword);
    if (!d->m_ctx) { delete d; return nullptr; }
    return d;
}

PdfDoc* PdfDoc::create(int pages, QSizeF size, QObject* parent) {
    auto* d = new PdfDoc;
    d->setParent(parent);
    d->m_ctx = fz_clone_context(baseContext());
    try {
        guard(d->m_ctx, [&] {
            d->m_pdf = pdf_create_document(d->m_ctx);
            d->m_doc = &d->m_pdf->super;
        });
        for (int i = 0; i < pages; ++i) {
            guard(d->m_ctx, [&] {
                pdf_obj* res = pdf_new_dict(d->m_ctx, d->m_pdf, 1);
                fz_buffer* buf = fz_new_buffer(d->m_ctx, 1);
                pdf_obj* po = nullptr;
                fz_try(d->m_ctx) {
                    po = pdf_add_page(d->m_ctx, d->m_pdf, fz_make_rect(0, 0, float(size.width()), float(size.height())), 0, res, buf);
                    pdf_insert_page(d->m_ctx, d->m_pdf, -1, po);
                }
                fz_always(d->m_ctx) { pdf_drop_obj(d->m_ctx, po); pdf_drop_obj(d->m_ctx, res); fz_drop_buffer(d->m_ctx, buf); }
                fz_catch(d->m_ctx) fz_rethrow(d->m_ctx);
            });
        }
    } catch (const PdfError&) { delete d; return nullptr; }
    d->m_forceDirty = true;
    d->m_wasDirty = true;
    return d;
}

// ---------------------------------------------------------------- structure
int PdfDoc::pageCount() const {
    QMutexLocker l(&m_mutex);
    int n = 0;
    guard(threadContext(), [&] { n = fz_count_pages(threadContext(), m_doc); });
    return n;
}

PdfDoc::PageRef::PageRef(const PdfDoc& d, int index) : ctx(threadContext()) {
    guard(ctx, [&] { page = fz_load_page(ctx, d.m_doc, index); });
}
PdfDoc::PageRef::~PageRef() { if (page) fz_drop_page(ctx, page); }

QSizeF PdfDoc::pageSize(int page) const {
    QMutexLocker l(&m_mutex);
    auto it = m_sizes.find(page);
    if (it != m_sizes.end()) return it->second;
    fz_context* c = threadContext();
    fz_rect r{};
    guard(c, [&] {
        fz_page* p = fz_load_page(c, m_doc, page);
        r = fz_bound_page(c, p);
        fz_drop_page(c, p);
    });
    QSizeF s(r.x1 - r.x0, r.y1 - r.y0);
    m_sizes[page] = s;
    return s;
}

int PdfDoc::pageRotation(int page) const {
    QMutexLocker l(&m_mutex);
    int rot = 0;
    guard(m_ctx, [&] {
        pdf_obj* po = pdf_lookup_page_obj(m_ctx, m_pdf, page);
        pdf_obj* r = pdf_dict_get_inheritable(m_ctx, po, PDF_NAME(Rotate));
        rot = ((pdf_to_int(m_ctx, r) % 360) + 360) % 360;
    });
    return rot;
}

QRectF PdfDoc::pageMediaBox(int page) const {
    QMutexLocker l(&m_mutex);
    fz_rect r{};
    guard(m_ctx, [&] {
        pdf_obj* po = pdf_lookup_page_obj(m_ctx, m_pdf, page);
        r = pdf_to_rect(m_ctx, pdf_dict_get_inheritable(m_ctx, po, PDF_NAME(MediaBox)));
    });
    return toQ(r);
}

QString PdfDoc::pageLabel(int page) const {
    QMutexLocker l(&m_mutex);
    char buf[64] = {0};
    guard(m_ctx, [&] { fz_page* p = fz_load_page(m_ctx, m_doc, page); fz_page_label(m_ctx, p, buf, sizeof buf); fz_drop_page(m_ctx, p); });
    return qs(buf);
}

DocInfo PdfDoc::info() const {
    QMutexLocker l(&m_mutex);
    DocInfo d;
    auto meta = [&](const char* key) {
        char buf[1024] = {0};
        fz_try(m_ctx) { fz_lookup_metadata(m_ctx, m_doc, key, buf, sizeof buf); }
        fz_catch(m_ctx) { buf[0] = 0; }
        return qs(buf);
    };
    d.title = meta("info:Title"); d.author = meta("info:Author"); d.subject = meta("info:Subject");
    d.keywords = meta("info:Keywords"); d.creator = meta("info:Creator"); d.producer = meta("info:Producer");
    d.version = meta("format");
    d.encrypted = fz_needs_password(m_ctx, m_doc) || m_pdf->crypt != nullptr;
    d.hasSignatures = pdf_count_signatures(m_ctx, m_pdf) > 0 ? true : false;
    pdf_obj* af = pdf_dict_getp(m_ctx, pdf_trailer(m_ctx, m_pdf), "Root/AcroForm");
    d.hasForm = af != nullptr;
    d.hasXfa = af && pdf_dict_get(m_ctx, af, PDF_NAME(XFA)) != nullptr;
    return d;
}

Permissions PdfDoc::permissions() const {
    Permissions p;
    if (!m_pdf || !m_pdf->crypt) return p;
    fz_try(m_ctx) {
        p.print = pdf_has_permission(m_ctx, m_pdf, FZ_PERMISSION_PRINT);
        p.copy = pdf_has_permission(m_ctx, m_pdf, FZ_PERMISSION_COPY);
        p.edit = pdf_has_permission(m_ctx, m_pdf, FZ_PERMISSION_EDIT);
        p.annotate = pdf_has_permission(m_ctx, m_pdf, FZ_PERMISSION_ANNOTATE);
    }
    fz_catch(m_ctx) { p = Permissions(); }       // unreadable flags count as allowed
    p.restricted = !(p.print && p.copy && p.edit && p.annotate);
    return p;
}

bool PdfDoc::wasRepaired() const {
    int r = 0;
    fz_try(m_ctx) { r = m_pdf ? pdf_was_repaired(m_ctx, m_pdf) : 0; }
    fz_catch(m_ctx) { r = 0; }
    return r != 0;
}

QTransform PdfDoc::pageToPdf(int page) const { return pdfToPage(page).inverted(); }

QTransform PdfDoc::pdfToPage(int page) const {
    QMutexLocker l(&m_mutex);
    fz_matrix m = fz_identity;
    guard(m_ctx, [&] {
        pdf_obj* po = pdf_lookup_page_obj(m_ctx, m_pdf, page);
        fz_rect mb; pdf_page_obj_transform(m_ctx, po, &mb, &m);
    });
    return QTransform(m.a, m.b, m.c, m.d, m.e, m.f);
}

// ---------------------------------------------------------------- rendering
fz_display_list* PdfDoc::displayList(int page, fz_context* c) const {
    QMutexLocker l(&m_mutex);
    int key = page * 2;
    auto it = m_lists.find(key);
    if (it != m_lists.end()) return fz_keep_display_list(c, it->second);
    fz_display_list* dl = nullptr;
    guard(c, [&] {
        fz_page* p = fz_load_page(c, m_doc, page);
        fz_try(c) dl = fz_new_display_list_from_page(c, p);
        fz_always(c) fz_drop_page(c, p);
        fz_catch(c) fz_rethrow(c);
    });
    m_lists[key] = fz_keep_display_list(c, dl);
    return dl;
}

QImage PdfDoc::render(int page, const RenderOptions& o) const {
    fz_context* c = threadContext();
    fz_display_list* dl = displayList(page, c);
    QImage img;
    fz_pixmap* pix = nullptr;
    char msg[256] = {0};
    int failed = 0;
    fz_try(c) {
        fz_rect b = fz_bound_display_list(c, dl);
        fz_rect clip = o.clip.isEmpty() ? b : fz_intersect_rect(b, toFz(o.clip));
        fz_matrix ctm = fz_scale(float(o.scale), float(o.scale));
        fz_irect ib = fz_round_rect(fz_transform_rect(clip, ctm));
        if (!o.devRect.isNull()) ib = fz_make_irect(o.devRect.left(), o.devRect.top(), o.devRect.right() + 1, o.devRect.bottom() + 1);
        if (fz_is_empty_irect(ib)) { ib.x1 = ib.x0 + 1; ib.y1 = ib.y0 + 1; }
        pix = fz_new_pixmap_with_bbox(c, fz_device_bgr(c), ib, nullptr, 1);
        fz_clear_pixmap_with_value(c, pix, 0xff);
        fz_device* dev = fz_new_draw_device(c, ctm, pix);
        fz_try(c) {
            fz_run_display_list(c, dl, dev, fz_identity, fz_infinite_rect, nullptr);
            fz_close_device(c, dev);
        }
        fz_always(c) fz_drop_device(c, dev);
        fz_catch(c) fz_rethrow(c);
        if (o.invert) fz_invert_pixmap_luminance(c, pix);
        int w = fz_pixmap_width(c, pix), h = fz_pixmap_height(c, pix), st = fz_pixmap_stride(c, pix);
        img = QImage(w, h, QImage::Format_RGB32);
        const unsigned char* s = fz_pixmap_samples(c, pix);
        for (int y = 0; y < h; ++y) memcpy(img.scanLine(y), s + size_t(y) * st, size_t(w) * 4);
        if (o.tone) view::applyTone(img, o.tone);
    }
    fz_always(c) { fz_drop_pixmap(c, pix); fz_drop_display_list(c, dl); }
    fz_catch(c) { failed = 1; fz_strlcpy(msg, fz_caught_message(c), sizeof msg); }
    if (failed) throw PdfError(msg);
    return img;
}

QImage PdfDoc::thumbnail(int page, int maxSide) const {
    QSizeF s = pageSize(page);
    RenderOptions o;
    o.scale = maxSide / std::max(s.width(), s.height());
    return render(page, o);
}

// ---------------------------------------------------------------- text
QVector<TextLine> PdfDoc::textLines(int page) const {
    QMutexLocker l(&m_mutex);
    QVector<TextLine> out;
    fz_stext_page* st = nullptr;
    guard(m_ctx, [&] {
        fz_page* p = fz_load_page(m_ctx, m_doc, page);
        fz_stext_options opts{}; opts.flags = FZ_STEXT_PRESERVE_WHITESPACE | FZ_STEXT_PRESERVE_LIGATURES;
        fz_try(m_ctx) st = fz_new_stext_page_from_page(m_ctx, p, &opts);
        fz_always(m_ctx) fz_drop_page(m_ctx, p);
        fz_catch(m_ctx) fz_rethrow(m_ctx);
    });
    int blockNo = 0;
    for (fz_stext_block* b = st->first_block; b; b = b->next, ++blockNo) {
        if (b->type != FZ_STEXT_BLOCK_TEXT) continue;
        for (fz_stext_line* ln = b->u.t.first_line; ln; ln = ln->next) {
            TextLine tl; tl.box = toQ(ln->bbox); tl.block = blockNo;
            for (fz_stext_char* ch = ln->first_char; ch; ch = ch->next) {
                fz_rect r = fz_rect_from_quad(ch->quad);
                tl.chars.push_back(TextChar{QChar(ch->c <= 0xFFFF ? char16_t(ch->c) : char16_t(0xFFFD)), toQ(r)});
            }
            out.push_back(tl);
        }
    }
    fz_drop_stext_page(m_ctx, st);
    return out;
}

QVector<QRectF> PdfDoc::search(int page, const QString& needle, bool cs, bool whole) const {
    QVector<QRectF> hits;
    if (needle.isEmpty()) return hits;
    const auto lines = textLines(page);
    Qt::CaseSensitivity sens = cs ? Qt::CaseSensitive : Qt::CaseInsensitive;
    for (const auto& ln : lines) {
        QString t = ln.text();
        int from = 0;
        while ((from = t.indexOf(needle, from, sens)) >= 0) {
            int to = from + needle.size();
            bool ok = true;
            if (whole) {
                ok = (from == 0 || !t[from - 1].isLetterOrNumber()) && (to >= t.size() || !t[to].isLetterOrNumber());
            }
            if (ok) {
                QRectF r;
                for (int i = from; i < to && i < ln.chars.size(); ++i) r = r.united(ln.chars[i].box);
                hits.push_back(r);
            }
            from = to;
        }
    }
    return hits;
}

QString PdfDoc::textInRect(int page, const QRectF& r) const {
    QString out;
    for (const auto& ln : textLines(page)) {
        QString s;
        for (const auto& c : ln.chars) if (r.intersects(c.box) && r.contains(c.box.center())) s += c.ch;
        if (!s.isEmpty()) { if (!out.isEmpty()) out += '\n'; out += s; }
    }
    return out;
}

QVector<LinkInfo> PdfDoc::links(int page) const {
    QMutexLocker l(&m_mutex);
    QVector<LinkInfo> out;
    guard(m_ctx, [&] {
        fz_page* p = fz_load_page(m_ctx, m_doc, page);
        fz_link* head = nullptr;
        fz_try(m_ctx) {
            head = fz_load_links(m_ctx, p);
            for (fz_link* k = head; k; k = k->next) {
                LinkInfo li; li.rect = toQ(k->rect); li.uri = qs(k->uri);
                if (!fz_is_external_link(m_ctx, k->uri)) {
                    float x = 0, y = 0;
                    fz_location loc = fz_resolve_link(m_ctx, m_doc, k->uri, &x, &y);
                    li.page = fz_page_number_from_location(m_ctx, m_doc, loc);
                    li.dest = QPointF(x, y);
                }
                out.push_back(li);
            }
        }
        fz_always(m_ctx) { fz_drop_link(m_ctx, head); fz_drop_page(m_ctx, p); }
        fz_catch(m_ctx) fz_rethrow(m_ctx);
    });
    return out;
}

static void walkOutline(fz_context* c, fz_document* d, fz_outline* o, QVector<OutlineItem>& out) {
    for (; o; o = o->next) {
        OutlineItem it; it.title = qs(o->title); it.open = o->is_open;
        if (o->uri) {
            if (fz_is_external_link(c, o->uri)) it.uri = qs(o->uri);
            else it.page = fz_page_number_from_location(c, d, fz_resolve_link(c, d, o->uri, nullptr, nullptr));
        }
        walkOutline(c, d, o->down, it.children);
        out.push_back(it);
    }
}

QVector<OutlineItem> PdfDoc::outline() const {
    QMutexLocker l(&m_mutex);
    QVector<OutlineItem> out;
    guard(m_ctx, [&] {
        fz_outline* o = fz_load_outline(m_ctx, m_doc);
        fz_try(m_ctx) walkOutline(m_ctx, m_doc, o, out);
        fz_always(m_ctx) fz_drop_outline(m_ctx, o);
        fz_catch(m_ctx) fz_rethrow(m_ctx);
    });
    return out;
}

int PdfDoc::resolveLinkPage(const QString& uri) const {
    QMutexLocker l(&m_mutex);
    QByteArray u = uri.toUtf8();
    int n = -1;
    guard(m_ctx, [&] { n = fz_page_number_from_location(m_ctx, m_doc, fz_resolve_link(m_ctx, m_doc, u.constData(), nullptr, nullptr)); });
    return n;
}

// ---------------------------------------------------------------- editing
void PdfDoc::invalidate(const QList<int>& pages) {
    for (auto it = m_lists.begin(); it != m_lists.end();) {
        if (pages.isEmpty() || pages.contains(it->first / 2)) { fz_drop_display_list(m_ctx, it->second); it = m_lists.erase(it); }
        else ++it;
    }
    if (pages.isEmpty()) m_sizes.clear(); else for (int p : pages) m_sizes.erase(p);
    ++m_generation;
}

QByteArray PdfDoc::snapshot() const {
    QMutexLocker l(&m_mutex);
    QByteArray out;
    pdf_write_options w = pdf_default_write_options;
    w.do_compress = 0; w.do_compress_images = 0; w.do_compress_fonts = 0; w.do_decompress = 0; w.do_garbage = 0;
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
    return out;
}

void PdfDoc::restoreFrom(const QByteArray& bytes) {
    QMutexLocker l(&m_mutex);
    QByteArray hold = bytes;
    fz_document* nd = nullptr;
    guard(m_ctx, [&] {
        fz_stream* s = fz_open_memory(m_ctx, reinterpret_cast<const unsigned char*>(hold.constData()), size_t(hold.size()));
        fz_try(m_ctx) nd = fz_open_document_with_stream(m_ctx, "application/pdf", s);
        fz_always(m_ctx) fz_drop_stream(m_ctx, s);
        fz_catch(m_ctx) fz_rethrow(m_ctx);
        if (fz_needs_password(m_ctx, nd)) {
            QByteArray pw = m_password.toUtf8();
            fz_authenticate_password(m_ctx, nd, pw.constData());
        }
    });
    for (auto& kv : m_lists) fz_drop_display_list(m_ctx, kv.second);
    m_lists.clear(); m_sizes.clear();
    fz_drop_document(m_ctx, m_doc);
    m_doc = nd;
    m_pdf = pdf_specifics(m_ctx, nd);
    m_data = hold;
    ++m_generation;
}

void PdfDoc::trimHistory() {
    const qint64 cap = 768ll << 20;
    qint64 total = 0;
    for (auto& s : m_undo) total += s.bytes.size();
    while (m_undo.size() > 1 && total > cap) { total -= m_undo.front().bytes.size(); m_undo.erase(m_undo.begin()); }
}

void PdfDoc::edit(const QString& label, const std::function<void()>& fn, const QList<int>& pages) {
    {
        QMutexLocker l(&m_mutex);
        QByteArray before = snapshot();
        try {
            fn();
        } catch (...) {
            restoreFrom(before);          // the operation fails as a whole
            emit changed({});
            throw;
        }
        m_undo.push_back({label, std::move(before), m_stateId});
        m_redo.clear();
        m_stateId = m_nextId++;
        trimHistory();
        invalidate(pages);
    }
    emit changed(pages);
    bool d = isDirty();
    if (d != m_wasDirty) { m_wasDirty = d; emit dirtyChanged(d); }
}

bool PdfDoc::canUndo() const { return !m_undo.empty(); }
bool PdfDoc::canRedo() const { return !m_redo.empty(); }
int PdfDoc::historyPosition() const { return int(m_undo.size()); }
QStringList PdfDoc::history() const {
    QStringList out;
    for (auto& s : m_undo) out << s.label;
    for (auto it = m_redo.rbegin(); it != m_redo.rend(); ++it) out << it->label;
    return out;
}
QString PdfDoc::undoLabel() const { return m_undo.empty() ? QString() : m_undo.back().label; }
QString PdfDoc::redoLabel() const { return m_redo.empty() ? QString() : m_redo.back().label; }

void PdfDoc::undo() {
    if (m_undo.empty()) return;
    {
        QMutexLocker l(&m_mutex);
        Step st = std::move(m_undo.back()); m_undo.pop_back();
        QByteArray after = snapshot();
        restoreFrom(st.bytes);
        m_redo.push_back({st.label, std::move(after), m_stateId});
        m_stateId = st.id;
    }
    emit changed({});
    bool d = isDirty(); if (d != m_wasDirty) { m_wasDirty = d; emit dirtyChanged(d); }
}
void PdfDoc::redo() {
    if (m_redo.empty()) return;
    {
        QMutexLocker l(&m_mutex);
        Step st = std::move(m_redo.back()); m_redo.pop_back();
        QByteArray before = snapshot();
        restoreFrom(st.bytes);
        m_undo.push_back({st.label, std::move(before), m_stateId});
        m_stateId = st.id;
    }
    emit changed({});
    bool d = isDirty(); if (d != m_wasDirty) { m_wasDirty = d; emit dirtyChanged(d); }
}
bool PdfDoc::isDirty() const { return m_forceDirty || m_stateId != m_savedId; }

// ---------------------------------------------------------------- page structure
void PdfDoc::deletePages(const QList<int>& pagesIn) {
    QList<int> pages = pagesIn;
    std::sort(pages.begin(), pages.end(), std::greater<int>());
    if (pages.size() >= pageCount()) throw PdfError("Cannot delete every page");
    int n = pageCount();
    QVector<int> order;
    for (int i = 0; i < n; ++i) if (!pages.contains(i)) order.push_back(i);
    edit(tr("Delete pages"), [&] { guard(m_ctx, [&] { pdf_rearrange_pages(m_ctx, m_pdf, int(order.size()), order.data()); }); });
}

void PdfDoc::movePages(const QList<int>& pagesIn, int to) {
    QList<int> pages = pagesIn; std::sort(pages.begin(), pages.end());
    int n = pageCount();
    QVector<int> order; QVector<int> moved;
    for (int i = 0; i < n; ++i) if (!pages.contains(i)) order.push_back(i);
    int before = 0; for (int p : pages) if (p < to) ++before;
    int ins = std::clamp(to - before, 0, int(order.size()));
    for (int i = 0; i < pages.size(); ++i) order.insert(ins + i, pages[i]);
    edit(tr("Move pages"), [&] { guard(m_ctx, [&] { pdf_rearrange_pages(m_ctx, m_pdf, int(order.size()), order.data()); }); });
}

void PdfDoc::rotatePages(const QList<int>& pages, int delta) {
    edit(tr("Rotate pages"), [&] {
        for (int p : pages) guard(m_ctx, [&] {
            pdf_obj* po = pdf_lookup_page_obj(m_ctx, m_pdf, p);
            int cur = pdf_to_int(m_ctx, pdf_dict_get_inheritable(m_ctx, po, PDF_NAME(Rotate)));
            pdf_dict_put_int(m_ctx, po, PDF_NAME(Rotate), ((cur + delta) % 360 + 360) % 360);
        });
    }, pages);
}

void PdfDoc::insertBlank(int at, QSizeF size) {
    edit(tr("Insert blank page"), [&] {
        guard(m_ctx, [&] {
            pdf_obj* res = pdf_new_dict(m_ctx, m_pdf, 1);
            fz_buffer* buf = fz_new_buffer(m_ctx, 1);
            pdf_obj* po = nullptr;
            fz_try(m_ctx) {
                po = pdf_add_page(m_ctx, m_pdf, fz_make_rect(0, 0, float(size.width()), float(size.height())), 0, res, buf);
                pdf_insert_page(m_ctx, m_pdf, at, po);
            }
            fz_always(m_ctx) { pdf_drop_obj(m_ctx, po); pdf_drop_obj(m_ctx, res); fz_drop_buffer(m_ctx, buf); }
            fz_catch(m_ctx) fz_rethrow(m_ctx);
        });
    });
}

void PdfDoc::importPages(PdfDoc& src, const QList<int>& srcPages, int at) {
    edit(tr("Insert pages"), [&] {
        guard(m_ctx, [&] {
            pdf_graft_map* map = pdf_new_graft_map(m_ctx, m_pdf);
            fz_try(m_ctx) {
                int pos = at;
                for (int sp : srcPages) pdf_graft_mapped_page(m_ctx, map, pos++, src.m_pdf, sp);
            }
            fz_always(m_ctx) pdf_drop_graft_map(m_ctx, map);
            fz_catch(m_ctx) fz_rethrow(m_ctx);
        });
    });
}

void PdfDoc::duplicatePages(const QList<int>& pagesIn) {
    QList<int> pages = pagesIn; std::sort(pages.begin(), pages.end());
    edit(tr("Duplicate pages"), [&] {
        guard(m_ctx, [&] {
            int shift = 0;
            for (int p : pages) {
                pdf_graft_map* map = pdf_new_graft_map(m_ctx, m_pdf);
                fz_try(m_ctx) pdf_graft_mapped_page(m_ctx, map, p + shift + 1, m_pdf, p + shift);
                fz_always(m_ctx) pdf_drop_graft_map(m_ctx, map);
                fz_catch(m_ctx) fz_rethrow(m_ctx);
                ++shift;
            }
        });
    });
}

void PdfDoc::setCropBox(int page, const QRectF& r) {
    edit(tr("Crop page"), [&] {
        guard(m_ctx, [&] {
            QRectF u = pageToPdf(page).mapRect(r).normalized();
            pdf_obj* po = pdf_lookup_page_obj(m_ctx, m_pdf, page);
            pdf_dict_put_rect(m_ctx, po, PDF_NAME(CropBox), fz_make_rect(float(u.left()), float(u.top()), float(u.right()), float(u.bottom())));
        });
    }, {page});
}

// ---------------------------------------------------------------- I/O
static pdf_write_options writeOpts(const SaveOptions& o, bool canInc) {
    pdf_write_options w = pdf_default_write_options;
    w.do_incremental = o.incremental && canInc;
    w.do_compress = o.compress; w.do_compress_images = o.compress; w.do_compress_fonts = o.compress;
    w.do_garbage = o.garbage ? 1 : 0;
    w.do_linear = o.linearize;
    if (o.removeEncryption) w.do_encrypt = PDF_ENCRYPT_NONE;
    if (!o.userPassword.isEmpty() || !o.ownerPassword.isEmpty()) {
        w.do_encrypt = PDF_ENCRYPT_AES_256;
        w.permissions = ~0;
        QByteArray u = o.userPassword.toUtf8(), ow = (o.ownerPassword.isEmpty() ? o.userPassword : o.ownerPassword).toUtf8();
        fz_strlcpy(w.upwd_utf8, u.constData(), sizeof w.upwd_utf8);
        fz_strlcpy(w.opwd_utf8, ow.constData(), sizeof w.opwd_utf8);
    }
    return w;
}

bool PdfDoc::save(const QString& path, const SaveOptions& o, QString* error) {
    QMutexLocker l(&m_mutex);
    try {
        bool sameFile = QFileInfo(path) == QFileInfo(m_path) && !m_path.isEmpty();
        bool canInc = false;
        guard(m_ctx, [&] { canInc = pdf_can_be_saved_incrementally(m_ctx, m_pdf); });
        pdf_write_options w = writeOpts(o, canInc && sameFile);
        if (w.do_incremental) {
            QByteArray p = QFile::encodeName(path);
            guard(m_ctx, [&] { pdf_save_document(m_ctx, m_pdf, p.constData(), &w); });
        } else {
            QString tmp = path + QStringLiteral(".folio-tmp");
            QByteArray p = QFile::encodeName(tmp);
            guard(m_ctx, [&] { pdf_save_document(m_ctx, m_pdf, p.constData(), &w); });
            QFile::remove(path);
            if (!QFile::rename(tmp, path)) throw PdfError("Cannot replace " + path.toStdString());
        }
    } catch (const PdfError& e) {
        if (error) *error = QString::fromUtf8(e.what());
        return false;
    }
    return true;
}

QByteArray PdfDoc::toBytes(const SaveOptions& o, QString* error) {
    QMutexLocker l(&m_mutex);
    QByteArray out;
    try {
        pdf_write_options w = writeOpts(o, false);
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
    } catch (const PdfError& e) { if (error) *error = QString::fromUtf8(e.what()); return {}; }
    return out;
}

void PdfDoc::markSaved(const QString& newPath) {
    m_path = newPath;
    m_savedId = m_stateId;
    m_forceDirty = false;
    m_wasDirty = false;
    emit dirtyChanged(false);
}

} // namespace folio

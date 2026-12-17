#include "core/organise_ops.h"
#include "core/organise_raw.h"
#include <QCoreApplication>
#include <QFile>
#include <QRegularExpression>
#include <functional>
#include <algorithm>
#include <set>

namespace folio::organise {

static QString tr(const char* s) { return QCoreApplication::translate("organise", s); }

bool parseRanges(const QString& exprIn, int n, QList<int>* out, QString* error) {
    QList<int> res;
    auto fail = [&](const QString& m) { if (error) *error = m; return false; };
    QString expr = exprIn.trimmed();
    if (expr.isEmpty()) {
        for (int i = 0; i < n; ++i) res << i;
        *out = res;
        return n > 0 || fail(tr("The document has no pages"));
    }
    static const QRegularExpression splitter(QStringLiteral("[,;\\s]+"));
    for (const QString& tok : expr.split(splitter, Qt::SkipEmptyParts)) {
        static const QRegularExpression re(QStringLiteral("^(\\d*)\\s*(-?)\\s*(\\d*)$"));
        auto m = re.match(tok);
        if (!m.hasMatch() || (m.captured(1).isEmpty() && m.captured(3).isEmpty()))
            return fail(tr("“%1” is not a page or range").arg(tok));
        bool dash = !m.captured(2).isEmpty();
        int a = m.captured(1).isEmpty() ? 1 : m.captured(1).toInt();
        int b = dash ? (m.captured(3).isEmpty() ? n : m.captured(3).toInt()) : a;
        if (a < 1 || b < 1) return fail(tr("Pages start at 1"));
        if (a > n || b > n) return fail(tr("Page %1 is beyond the last page (%2)").arg(std::max(a, b)).arg(n));
        if (a <= b) for (int p = a; p <= b; ++p) res << p - 1;
        else for (int p = a; p >= b; --p) res << p - 1;
    }
    *out = res;
    if (res.isEmpty()) return fail(tr("No pages selected"));
    return true;
}

QString formatRanges(const QList<int>& pages) {
    QStringList parts;
    for (int i = 0; i < pages.size();) {
        int j = i;
        while (j + 1 < pages.size() && pages[j + 1] == pages[j] + 1) ++j;
        parts << (j > i ? QStringLiteral("%1-%2").arg(pages[i] + 1).arg(pages[j] + 1) : QString::number(pages[i] + 1));
        i = j + 1;
    }
    return parts.join(',');
}

QList<int> oddPages(int n) { QList<int> l; for (int i = 0; i < n; i += 2) l << i; return l; }
QList<int> evenPages(int n) { QList<int> l; for (int i = 1; i < n; i += 2) l << i; return l; }
QList<int> allPages(int n) { QList<int> l; for (int i = 0; i < n; ++i) l << i; return l; }
int afterSelection(const QList<int>& sel, int n) { return sel.isEmpty() ? n : *std::max_element(sel.begin(), sel.end()) + 1; }
int beforeSelection(const QList<int>& sel) { return sel.isEmpty() ? 0 : *std::min_element(sel.begin(), sel.end()); }

QVector<int> movedOrder(int n, const QList<int>& pagesIn, int to) {
    QList<int> pages = pagesIn; std::sort(pages.begin(), pages.end());
    pages.erase(std::unique(pages.begin(), pages.end()), pages.end());
    QVector<int> order;
    for (int i = 0; i < n; ++i) if (!pages.contains(i)) order.push_back(i);
    int before = 0; for (int p : pages) if (p < to) ++before;
    int ins = std::clamp(to - before, 0, int(order.size()));
    for (int i = 0; i < pages.size(); ++i) order.insert(ins + i, pages[i]);
    return order;
}

QSizeF paperPoints(PaperSize p) {
    switch (p) {
    case PaperSize::A4: return {595.276, 841.89};
    case PaperSize::A3: return {841.89, 1190.551};
    case PaperSize::A5: return {419.528, 595.276};
    case PaperSize::Letter: return {612, 792};
    case PaperSize::Legal: return {612, 1008};
    default: return {};
    }
}

QSizeF blankPageSize(PaperSize p, QSizeF neighbour, bool landscape, QSizeF custom) {
    QSizeF s = p == PaperSize::SameAsNeighbour ? neighbour : p == PaperSize::Custom ? custom : paperPoints(p);
    if (!s.isValid() || s.isEmpty()) s = paperPoints(PaperSize::A4);
    if (p != PaperSize::SameAsNeighbour) {
        double lo = std::min(s.width(), s.height()), hi = std::max(s.width(), s.height());
        s = landscape ? QSizeF(hi, lo) : QSizeF(lo, hi);
    }
    return s;
}

void insertBlankPages(PdfDoc& d, int at, int count, QSizeF size) {
    d.edit(QCoreApplication::translate("organise", "Insert blank pages"), [&] {
        fz_context* c = d.ctx();
        for (int i = 0; i < count; ++i) guard(c, [&] {
            pdf_obj* res = pdf_new_dict(c, d.pdf(), 1);
            fz_buffer* buf = fz_new_buffer(c, 1);
            pdf_obj* po = nullptr;
            fz_try(c) {
                po = pdf_add_page(c, d.pdf(), fz_make_rect(0, 0, float(size.width()), float(size.height())), 0, res, buf);
                pdf_insert_page(c, d.pdf(), at + i, po);
            }
            fz_always(c) { pdf_drop_obj(c, po); pdf_drop_obj(c, res); fz_drop_buffer(c, buf); }
            fz_catch(c) fz_rethrow(c);
        });
    });
}

// Serialise a new document (pdf_document owned by the caller's `dst`) after `fill` copied pages into it.
static QByteArray buildBytes(PdfDoc& src, const std::function<void(raw::Grafter&)>& fill, QString* error) {
    try {
        fz_context* c = src.ctx();
        QByteArray out;
        pdf_document* dst = nullptr;
        guard(c, [&] { dst = pdf_create_document(c); });
        try {
            {
                raw::Grafter g(c, dst);
                fill(g);
                g.finish(src.pdf());
            }
            guard(c, [&] {
                fz_buffer* buf = fz_new_buffer(c, 1 << 16);
                fz_output* fo = nullptr;
                fz_try(c) {
                    fo = fz_new_output_with_buffer(c, buf);
                    pdf_write_options w = pdf_default_write_options;
                    w.do_garbage = 1; w.do_compress = 1;
                    pdf_write_document(c, dst, fo, &w);
                    fz_close_output(c, fo);
                    unsigned char* data = nullptr;
                    size_t n = fz_buffer_storage(c, buf, &data);
                    out = QByteArray(reinterpret_cast<const char*>(data), qsizetype(n));
                }
                fz_always(c) { fz_drop_output(c, fo); fz_drop_buffer(c, buf); }
                fz_catch(c) fz_rethrow(c);
            });
        } catch (...) {
            fz_drop_document(c, &dst->super);
            throw;
        }
        fz_drop_document(c, &dst->super);
        return out;
    } catch (const PdfError& e) {
        if (error) *error = QString::fromUtf8(e.what());
        return {};
    }
}

PdfDoc* extractToNewDoc(PdfDoc& src, const QList<int>& pages, QString* error) {
    if (pages.isEmpty()) { if (error) *error = tr("No pages selected"); return nullptr; }
    QList<int> sorted = pages; std::sort(sorted.begin(), sorted.end());
    QByteArray b = buildBytes(src, [&](raw::Grafter& g) { for (int p : sorted) g.page(src.pdf(), p); }, error);
    if (b.isEmpty()) return nullptr;
    PdfDoc* d = PdfDoc::openData(b, {}, error);
    if (!d) return nullptr;
    // Mark as modified (new, unsaved) so closing the tab asks whether to keep it.
    d->edit(QCoreApplication::translate("organise", "Extract pages"), [] {});
    return d;
}

bool extractToFile(PdfDoc& src, const QList<int>& pages, const QString& path, QString* error) {
    if (pages.isEmpty()) { if (error) *error = tr("No pages selected"); return false; }
    QList<int> sorted = pages; std::sort(sorted.begin(), sorted.end());
    QByteArray b = buildBytes(src, [&](raw::Grafter& g) { for (int p : sorted) g.page(src.pdf(), p); }, error);
    if (b.isEmpty()) return false;
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(b) != b.size()) { if (error) *error = f.errorString(); return false; }
    return true;
}

void replacePages(PdfDoc& dst, const QList<int>& targetIn, PdfDoc& src, const QList<int>& srcPages) {
    QList<int> target = targetIn; std::sort(target.begin(), target.end());
    if (target.isEmpty() || srcPages.isEmpty()) throw PdfError("Nothing to replace");
    int n = dst.pageCount();
    dst.edit(QCoreApplication::translate("organise", "Replace pages"), [&] {
        fz_context* c = dst.ctx();
        int at = target.first();
        {
            raw::Grafter g(c, dst.pdf());
            int pos = at;
            for (int sp : srcPages) g.page(src.pdf(), sp, pos++);
            g.finish(src.pdf());
        }
        QVector<int> order;
        std::set<int> gone;
        for (int t : target) gone.insert(t + int(srcPages.size()));
        for (int i = 0; i < n + srcPages.size(); ++i) if (!gone.count(i)) order.push_back(i);
        guard(c, [&] { pdf_rearrange_pages(c, dst.pdf(), int(order.size()), order.data()); });
    });
}

void importPages(PdfDoc& dst, PdfDoc& src, const QList<int>& srcPages, int at) {
    dst.edit(QCoreApplication::translate("organise", "Insert pages"), [&] {
        raw::Grafter g(dst.ctx(), dst.pdf());
        int pos = at;
        for (int sp : srcPages) g.page(src.pdf(), sp, pos++);
        g.finish(src.pdf());
    });
}

void duplicatePages(PdfDoc& d, const QList<int>& pagesIn) {
    QList<int> pages = pagesIn; std::sort(pages.begin(), pages.end());
    d.edit(QCoreApplication::translate("organise", "Duplicate pages"), [&] {
        raw::Grafter g(d.ctx(), d.pdf());
        int shift = 0;
        for (int p : pages) { g.page(d.pdf(), p + shift, p + shift + 1); ++shift; }
        g.finish(d.pdf());
    });
}

void reversePages(PdfDoc& d, const QList<int>& pagesIn) {
    int n = d.pageCount();
    QVector<int> order(n);
    for (int i = 0; i < n; ++i) order[i] = i;
    QList<int> pages = pagesIn; std::sort(pages.begin(), pages.end());
    if (pages.size() >= 2) {
        for (int i = 0; i < pages.size(); ++i) order[pages[i]] = pages[pages.size() - 1 - i];
    } else {
        std::reverse(order.begin(), order.end());
    }
    d.edit(QCoreApplication::translate("organise", "Reverse page order"), [&] {
        guard(d.ctx(), [&] { pdf_rearrange_pages(d.ctx(), d.pdf(), int(order.size()), order.data()); });
    });
}

PdfDoc* interleave(PdfDoc& fronts, PdfDoc& backs, bool reverseBacks, QString* error) {
    int a = fronts.pageCount(), b = backs.pageCount();
    if (a != b) {
        if (error) *error = tr("Both files need the same number of pages (%1 and %2)").arg(a).arg(b);
        return nullptr;
    }
    try {
        QByteArray out;
        fz_context* c = fronts.ctx();
        pdf_document* dst = nullptr;
        guard(c, [&] { dst = pdf_create_document(c); });
        try {
            {
                raw::Grafter g(c, dst);
                for (int i = 0; i < a; ++i) {
                    g.page(fronts.pdf(), i);
                    g.page(backs.pdf(), reverseBacks ? b - 1 - i : i);
                }
                g.finish(fronts.pdf());
                g.finish(backs.pdf());
            }
            guard(c, [&] {
                fz_buffer* buf = fz_new_buffer(c, 1 << 16);
                fz_output* fo = nullptr;
                fz_try(c) {
                    fo = fz_new_output_with_buffer(c, buf);
                    pdf_write_options w = pdf_default_write_options;
                    w.do_garbage = 1; w.do_compress = 1;
                    pdf_write_document(c, dst, fo, &w);
                    fz_close_output(c, fo);
                    unsigned char* data = nullptr;
                    size_t n = fz_buffer_storage(c, buf, &data);
                    out = QByteArray(reinterpret_cast<const char*>(data), qsizetype(n));
                }
                fz_always(c) { fz_drop_output(c, fo); fz_drop_buffer(c, buf); }
                fz_catch(c) fz_rethrow(c);
            });
        } catch (...) { fz_drop_document(c, &dst->super); throw; }
        fz_drop_document(c, &dst->super);
        PdfDoc* d = PdfDoc::openData(out, {}, error);
        if (d) d->edit(QCoreApplication::translate("organise", "Interleave pages"), [] {});
        return d;
    } catch (const PdfError& e) {
        if (error) *error = QString::fromUtf8(e.what());
        return nullptr;
    }
}

QRectF cropRect(const QSizeF& s, const QMarginsF& m) {
    return QRectF(m.left(), m.top(), s.width() - m.left() - m.right(), s.height() - m.top() - m.bottom());
}

void cropPages(PdfDoc& d, const QList<int>& pages, const QMarginsF& margins) {
    // Compute every rectangle before touching anything: the page boxes change as soon as the first CropBox is set.
    QList<QPair<int, QRectF>> todo;
    for (int p : pages) {
        QRectF r = cropRect(d.pageSize(p), margins);
        if (r.width() < 1 || r.height() < 1) throw PdfError(QCoreApplication::translate("organise", "The margins leave nothing of page %1").arg(p + 1).toStdString());
        QRectF u = d.pageToPdf(p).mapRect(r).normalized();
        todo << qMakePair(p, u);
    }
    d.edit(QCoreApplication::translate("organise", "Crop pages"), [&] {
        fz_context* c = d.ctx();
        for (const auto& t : todo) guard(c, [&] {
            pdf_obj* po = pdf_lookup_page_obj(c, d.pdf(), t.first);
            pdf_dict_put_rect(c, po, PDF_NAME(CropBox), fz_make_rect(float(t.second.left()), float(t.second.top()), float(t.second.right()), float(t.second.bottom())));
        });
    }, pages);
}

void resetCrop(PdfDoc& d, const QList<int>& pages) {
    d.edit(QCoreApplication::translate("organise", "Reset crop"), [&] {
        fz_context* c = d.ctx();
        for (int p : pages) guard(c, [&] { pdf_dict_del(c, pdf_lookup_page_obj(c, d.pdf(), p), PDF_NAME(CropBox)); });
    }, pages);
}

} // namespace folio::organise

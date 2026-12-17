// Thread-confined MuPDF helpers for the organise / merge / split / export workers.
//
// PdfDoc uses the shared base context on the GUI thread; background jobs must not touch it. Everything here uses the
// calling thread's cloned context (threadContext()), so a RawDoc must be created, used and destroyed on ONE thread.
#pragma once
#include "core/mu.h"
#include <QByteArray>
#include <QImage>
#include <QList>
#include <QSizeF>
#include <QString>
#include <map>
#include <memory>

namespace folio::raw {

class RawDoc {
public:
    enum class Status { Ok, NeedPassword, WrongPassword, Invalid };
    /// Open a PDF file. On failure returns nullptr and sets `st` / `err`.
    static std::unique_ptr<RawDoc> open(const QString& path, const QString& password, Status* st, QString* err = nullptr);
    static std::unique_ptr<RawDoc> openData(const QByteArray& data, const QString& password, Status* st, QString* err = nullptr);
    /// New empty document (no pages).
    static std::unique_ptr<RawDoc> create();
    ~RawDoc();
    RawDoc(const RawDoc&) = delete;

    fz_context* ctx() const { return m_ctx; }
    pdf_document* pdf() const { return m_pdf; }
    int pageCount() const;
    QSizeF pageSize(int page) const;                       // page space, rotation applied
    QImage render(int page, double scale) const;           // white background, annotations on
    QImage thumbnail(int page, int maxSide) const;
    /// Serialise (garbage collected, compressed). Empty array + `err` on failure.
    QByteArray toBytes(QString* err = nullptr, bool compress = true) const;
    bool saveTo(const QString& path, QString* err = nullptr) const;

private:
    RawDoc() = default;
    fz_context* m_ctx = nullptr;
    fz_document* m_doc = nullptr;
    pdf_document* m_pdf = nullptr;
    QByteArray m_data;
};

/// Copies pages between documents; objects shared by several pages of one source are copied once.
class Grafter {
public:
    explicit Grafter(RawDoc& dst) : m_dst(dst) {}
    ~Grafter();
    /// Insert `srcPage` (0-based) of `src` at index `at` of the destination (-1 = append).
    void page(pdf_document* src, int srcPage, int at = -1);
    void page(const RawDoc& src, int srcPage, int at = -1) { page(src.pdf(), srcPage, at); }
    /// The graft map for `src` (created on demand); needed to copy further objects (e.g. /AcroForm resources).
    pdf_graft_map* mapFor(pdf_document* src);
    /// Forget the map of `src`: call before the source document is destroyed (its address may be reused).
    void release(pdf_document* src);
private:
    RawDoc& m_dst;
    std::map<pdf_document*, pdf_graft_map*> m_maps;
};

/// Reorder / subset the pages of `doc` in place: `order[i]` = old index of the new page i (pages not listed are dropped).
void rearrange(RawDoc& doc, const QList<int>& order);

} // namespace folio::raw

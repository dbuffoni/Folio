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
#include <QSet>
#include <QString>
#include <map>
#include <vector>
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

/// Copies pages between documents. MuPDF's pdf_graft_mapped_page copies only content, resources and boxes: annotations,
/// links and form widgets are dropped. This class copies them as well (page /P and popups stripped, internal links
/// re-targeted to the copied pages, form fields cloned with their hierarchy and renamed on collision).
/// Usage: page(...) for every page, then finish(src) once per source, then release(src) before the source dies.
class Grafter {
public:
    Grafter(fz_context* ctx, pdf_document* dst) : m_ctx(ctx), m_dst(dst) {}
    explicit Grafter(RawDoc& dst) : Grafter(dst.ctx(), dst.pdf()) {}
    ~Grafter();
    /// Insert `srcPage` (0-based) of `src` at index `at` of the destination (-1 = append). `src` may be the destination.
    void page(pdf_document* src, int srcPage, int at = -1);
    void page(const RawDoc& src, int srcPage, int at = -1) { page(src.pdf(), srcPage, at); }
    /// Copy annotations / links / widgets of every page grafted from `src` since the last finish().
    void finish(pdf_document* src);
    /// The graft map for `src` (created on demand).
    pdf_graft_map* mapFor(pdf_document* src);
    /// Forget everything about `src`: call before the source document is destroyed (its address may be reused).
    void release(pdf_document* src);

private:
    struct Pending { int srcPage; int dstObj; };
    struct SrcState {
        pdf_graft_map* map = nullptr;
        std::vector<Pending> pending;
        std::map<int, int> pageObjs;          // src page object number -> dst page object number (first graft wins)
        std::map<int, pdf_obj*> fields;       // src field object number -> dst field (owned reference)
        bool formInit = false;
    };
    void copyAnnots(pdf_document* src, SrcState& st, const Pending& p);
    pdf_obj* cloneField(pdf_document* src, SrcState& st, pdf_obj* f);
    void ensureNames();
    fz_context* m_ctx;
    pdf_document* m_dst;
    std::map<pdf_document*, SrcState> m_src;
    QSet<QString> m_names;
    bool m_namesInit = false;
};

/// Reorder / subset the pages of `doc` in place: `order[i]` = old index of the new page i (pages not listed are dropped).
void rearrange(RawDoc& doc, const QList<int>& order);

} // namespace folio::raw

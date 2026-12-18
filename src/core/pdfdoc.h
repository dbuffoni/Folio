// PdfDoc: one open PDF (MuPDF). The only class that owns a pdf_document.
//
// Coordinates: every public geometry value is in "page space": points (1/72 in), origin TOP-LEFT, y DOWN, after
// the page rotation is applied (this is what MuPDF calls fz_page bounds space). Convert to PDF user space with
// pageToPdf()/pdfToPage() when writing content streams or annotations through the pdf_* API.
//
// Threading: render()/pageSize() are safe from any thread. Everything that changes the document runs on the GUI
// thread through edit(); that bumps generation() and drops cached display lists.
#pragma once
#include "core/mu.h"
#include <QImage>
#include <QMutex>
#include <QTransform>
#include <atomic>
#include <QObject>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QVector>
#include <functional>
#include <map>
#include <memory>

namespace folio {

struct TextChar { QChar ch; QRectF box; };
struct TextLine { QVector<TextChar> chars; QRectF box; int block = 0; QString text() const; };
struct LinkInfo { QRectF rect; QString uri; int page = -1; QPointF dest; bool external() const { return !uri.isEmpty() && page < 0; } };
struct OutlineItem { QString title; int page = -1; QString uri; bool open = false; QVector<OutlineItem> children; };
struct DocInfo {
    QString title, author, subject, keywords, creator, producer, version;
    bool encrypted = false, hasSignatures = false, hasForm = false, hasXfa = false;
};
/// Usage permissions of a password-protected file (FR-SEC-07). Unprotected files allow everything. These are requests to
/// the viewer, not security.
struct Permissions {
    bool restricted = false;     // at least one permission is denied
    bool print = true, copy = true, edit = true, annotate = true;
};
struct RenderOptions {
    double scale = 1.0;               // device px per point
    QRectF clip;                      // page space; empty = whole page
    QRect devRect;                    // if not null: exact device-pixel rectangle at `scale` (overrides clip)
    bool annotations = true;
    bool invert = false;              // reading mode helper (post-process)
    int tone = 0;                     // reading tone applied after render: 0 none, 1 sepia, 2 high contrast (core/view_reading.h)
};
struct SaveOptions { bool incremental = false; bool compress = true; bool garbage = true; bool linearize = false; QString userPassword, ownerPassword; bool removeEncryption = false; };

class PdfDoc : public QObject {
    Q_OBJECT
public:
    ~PdfDoc() override;
    /// Open a file. On failure returns nullptr; *needPassword is set when a password is required (or wrong).
    static PdfDoc* open(const QString& path, const QString& password, QString* error, bool* needPassword = nullptr, QObject* parent = nullptr);
    static PdfDoc* openData(const QByteArray& data, const QString& password, QString* error, bool* needPassword = nullptr, QObject* parent = nullptr);
    /// New empty document with `pages` blank pages of `size` points.
    static PdfDoc* create(int pages = 1, QSizeF size = {595.276, 841.89}, QObject* parent = nullptr);

    QString path() const { return m_path; }
    void setPath(const QString& p) { m_path = p; }
    bool isNew() const { return m_path.isEmpty(); }

    // ---- structure (any thread) ----
    int pageCount() const;
    QSizeF pageSize(int page) const;           // page space, rotation applied
    int pageRotation(int page) const;          // /Rotate in degrees
    QRectF pageMediaBox(int page) const;       // PDF user space
    QString pageLabel(int page) const;
    DocInfo info() const;
    Permissions permissions() const;
    bool wasRepaired() const;                 // the file was damaged and MuPDF rebuilt its structure on open (FR-APP-13)
    /// Document lock (recursive): take it around direct pdf_* reads on the GUI thread; tile workers read the same document.
    QRecursiveMutex& lock() const { return m_mutex; }
    quint64 generation() const { return m_generation.load(); }

    // ---- coordinates ----
    QTransform pageToPdf(int page) const;      // page space -> PDF user space
    QTransform pdfToPage(int page) const;

    // ---- rendering (any thread) ----
    QImage render(int page, const RenderOptions& o) const;
    QImage thumbnail(int page, int maxSide) const;

    // ---- content intelligence (GUI thread) ----
    QVector<TextLine> textLines(int page) const;
    QVector<QRectF> search(int page, const QString& needle, bool caseSensitive = false, bool wholeWord = false) const;
    QString textInRect(int page, const QRectF& r) const;
    QVector<LinkInfo> links(int page) const;
    QVector<OutlineItem> outline() const;
    int resolveLinkPage(const QString& uri) const;

    // ---- editing (GUI thread). Every document change goes through edit(): it opens a journal operation, so each
    // call is one undo step. If fn throws, the operation is abandoned and the document is unchanged. ----
    void edit(const QString& label, const std::function<void()>& fn, const QList<int>& pagesTouched = {});
    bool canUndo() const; bool canRedo() const;
    QString undoLabel() const; QString redoLabel() const;
    QStringList history() const;               // oldest first (undo steps then redo steps)
    int historyPosition() const;               // number of undo steps available
    void undo(); void redo();
    bool isDirty() const;

    // ---- page structure helpers (each one undo step) ----
    void deletePages(const QList<int>& pages);
    void movePages(const QList<int>& pages, int toIndex);   // toIndex = position in the ORIGINAL order, before removal
    void rotatePages(const QList<int>& pages, int deltaDeg);
    void insertBlank(int at, QSizeF size);
    void duplicatePages(const QList<int>& pages);
    void importPages(PdfDoc& src, const QList<int>& srcPages, int at);
    void setCropBox(int page, const QRectF& pageSpaceRect);

    // ---- I/O ----
    bool save(const QString& path, const SaveOptions& o, QString* error);
    bool saveCopyTo(const QString& path, const SaveOptions& o, QString* error) { return save(path, o, error); }
    QByteArray toBytes(const SaveOptions& o = {}, QString* error = nullptr);
    void markSaved(const QString& newPath);
    bool authenticate(const QString& password);
    QString password() const { return m_password; }   // in-memory only; lets workers open a private copy

    // ---- raw access for feature code (GUI thread only) ----
    fz_context* ctx() const { return m_ctx; }
    pdf_document* pdf() const { return m_pdf; }
    fz_document* doc() const { return m_doc; }
    /// RAII page handle for feature code. Loads on the GUI thread; do not keep across edit().
    struct PageRef {
        PageRef(const PdfDoc& d, int index);
        ~PageRef();
        PageRef(const PageRef&) = delete;
        fz_page* page = nullptr;
        pdf_page* pdfPage() const { return pdf_page_from_fz_page(ctx, page); }
        fz_context* ctx;
    };

signals:
    void changed(const QList<int>& pages);     // empty list = structure changed (everything may differ)
    void dirtyChanged(bool dirty);

private:
    PdfDoc();
    void init(const QString& password, QString* error, bool* needPassword);
    fz_display_list* displayList(int page, fz_context* ctx) const;
    void invalidate(const QList<int>& pages);
    int pageIndexFromLoc(fz_location l) const;

    fz_context* m_ctx = nullptr;
    fz_document* m_doc = nullptr;
    pdf_document* m_pdf = nullptr;
    QString m_path;
    QByteArray m_data;                         // when opened from memory
    std::atomic<quint64> m_generation{1};
    mutable QRecursiveMutex m_mutex;
    mutable std::map<int, fz_display_list*> m_lists;
    mutable std::map<int, QSizeF> m_sizes;
    bool m_wasDirty = false;
    struct Step { QString label; QByteArray bytes; quint64 id; };   // bytes = document state before (undo) / after (redo)
    QByteArray snapshot() const;
    void restoreFrom(const QByteArray& bytes);
    void trimHistory();
    std::vector<Step> m_undo, m_redo;
    quint64 m_stateId = 1, m_savedId = 1, m_nextId = 2;
    QString m_password;
    bool m_forceDirty = false;
};

} // namespace folio

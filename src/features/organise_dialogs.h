// Controllers of the small Organise dialogs (QML in qml/organise/): blank pages, insert/replace from a PDF, extract,
// crop, interleave. The dialogs only present; the checks and the page arithmetic live here (FR-ORG-07..12).
#pragma once
#include "core/organise_ops.h"
#include "core/pdfdoc.h"
#include <QMarginsF>
#include <QObject>
#include <QUrl>
#include <QSizeF>
#include <QStringList>
#include <memory>

namespace folio {
class MainWindow;

/// Opens a PDF for reading, asking for the password when needed. nullptr on failure/cancel (error shown unless `quiet`).
PdfDoc* openPdfAsking(MainWindow* w, const QString& path, bool quiet = false);

/// Base of every dialog controller: native file/folder pickers for the QML "Browse…" buttons.
class DialogCtl : public QObject {
    Q_OBJECT
public:
    explicit DialogCtl(MainWindow* w, QObject* parent = nullptr) : QObject(parent), m_win(w) {}
    MainWindow* window() const { return m_win; }
    Q_INVOKABLE QString pickFile(const QString& title, const QString& filter, const QString& current = {});
    Q_INVOKABLE QStringList pickFiles(const QString& title, const QString& filter, const QString& dir = {});
    Q_INVOKABLE QString pickFolder(const QString& title, const QString& current = {});
    Q_INVOKABLE QString pickSave(const QString& title, const QString& suggested, const QString& filter);
protected:
    MainWindow* m_win;
};

// ---- insert blank page(s) (FR-ORG-07): the dialog returns {position, count, paper, landscape, customW, customH} ----
struct BlankPageRequest { int at = 0, count = 1; QSizeF size; };
BlankPageRequest blankPageRequest(PdfDoc* doc, const QList<int>& selection, const QVariantMap& dialogResult);

// ---- insert pages from / replace pages with another PDF (FR-ORG-08, FR-ORG-10) ----
class PagePickController : public DialogCtl {
    Q_OBJECT
    Q_PROPERTY(bool insertMode READ insertMode CONSTANT)
    Q_PROPERTY(int selectedCount READ selectedCount CONSTANT)
    Q_PROPERTY(int targetPages READ targetPages CONSTANT)
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY changed)
    Q_PROPERTY(QString range READ range WRITE setRange NOTIFY changed)
    Q_PROPERTY(QString info READ info NOTIFY changed)
    Q_PROPERTY(bool valid READ valid NOTIFY changed)
    Q_PROPERTY(int position READ position WRITE setPosition NOTIFY changed)
    Q_PROPERTY(int beforePage READ beforePage WRITE setBeforePage NOTIFY changed)
public:
    enum class Kind { Insert, Replace };
    PagePickController(Kind kind, MainWindow* w, PdfDoc* target, const QList<int>& selection);
    bool insertMode() const { return m_kind == Kind::Insert; }
    int selectedCount() const { return int(m_sel.size()); }
    int targetPages() const { return m_target->pageCount(); }
    QString path() const { return m_path; }
    void setPath(const QString& p);
    QString range() const { return m_range; }
    void setRange(const QString& r) { if (r != m_range) { m_range = r; validate(); } }
    QString info() const { return m_info; }
    bool valid() const { return m_valid; }
    int position() const { return m_pos; }
    void setPosition(int p) { m_pos = p; emit changed(); }
    int beforePage() const { return m_before; }
    void setBeforePage(int b) { m_before = b; emit changed(); }
    PdfDoc* source() const { return m_src.get(); }
    QList<int> pages() const { return m_pages; }
    int insertAt() const;                  // positions: 0 after selection, 1 before, 2 start, 3 end, 4 before page number
signals:
    void changed();
private:
    void validate();
    Kind m_kind;
    PdfDoc* m_target;
    QList<int> m_sel;
    QString m_path, m_range, m_info;
    bool m_valid = false;
    int m_pos = 0, m_before = 1;
    std::unique_ptr<PdfDoc> m_src;
    QList<int> m_pages;
};

// ---- crop (FR-ORG-11) ----
class CropController : public DialogCtl {
    Q_OBJECT
    Q_PROPERTY(QString previewUrl READ previewUrl CONSTANT)
    Q_PROPERTY(QSizeF pageSize READ pageSize CONSTANT)
    Q_PROPERTY(QRectF cropRect READ cropRect NOTIFY changed)
    Q_PROPERTY(int unit READ unit WRITE setUnit NOTIFY changed)
    Q_PROPERTY(QStringList unitNames READ unitNames CONSTANT)
    Q_PROPERTY(QStringList scopeNames READ scopeNames CONSTANT)
    Q_PROPERTY(int scope READ scope WRITE setScope NOTIFY changed)
    Q_PROPERTY(int pageCountInScope READ pageCountInScope NOTIFY changed)
public:
    enum class Scope { Selection, All, Odd, Even };
    CropController(MainWindow* w, PdfDoc* doc, int docId, const QList<int>& selection);
    QString previewUrl() const { return m_preview; }
    QSizeF pageSize() const { return m_size; }
    QRectF cropRect() const { return organise::cropRect(m_size, m_margins); }
    int unit() const { return m_unit; }
    void setUnit(int u) { m_unit = u; emit changed(); }
    QStringList unitNames() const;
    QStringList scopeNames() const;
    int scope() const { return m_scopeIdx; }
    void setScope(int s) { m_scopeIdx = s; emit changed(); }
    int pageCountInScope() const { return int(pages().size()); }
    QMarginsF margins() const { return m_margins; }          // points, page space
    void setMargins(const QMarginsF& m) { m_margins = m; emit changed(); }
    QList<int> pages() const;
    Q_INVOKABLE double display(int side) const;               // 0 left 1 top 2 right 3 bottom, in the current unit
    Q_INVOKABLE void setDisplay(int side, const QString& text);
    Q_INVOKABLE void drawRect(double x0, double y0, double x1, double y1);   // page space
    Q_INVOKABLE void reset() { m_margins = {}; emit changed(); }
signals:
    void changed();
private:
    double factor() const;
    PdfDoc* m_doc;
    QList<int> m_sel;
    QSizeF m_size;
    QString m_preview;
    QMarginsF m_margins;
    int m_unit = 0, m_scopeIdx = 0;
    bool m_hasSel;
};

} // namespace folio

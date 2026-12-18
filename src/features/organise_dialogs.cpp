#include "features/organise_dialogs.h"
#include <QLocale>
#include <cmath>
#include "ui/mainwindow.h"
#include <QFileInfo>
#include <QVariantMap>
#include <algorithm>

namespace folio {

PdfDoc* openPdfAsking(MainWindow* w, const QString& path, bool quiet) {
    QString err, pw;
    bool need = false;
    for (int attempt = 0; attempt < 4; ++attempt) {
        PdfDoc* d = PdfDoc::open(path, pw, &err, &need);
        if (d) return d;
        if (!need) break;
        if (quiet || !w || qEnvironmentVariableIsSet("FOLIO_NO_DIALOGS")) return nullptr;
        bool ok = false;
        pw = w->inputText(QObject::tr("Password required"),
                          attempt ? QObject::tr("Wrong password. Enter the password for %1").arg(QFileInfo(path).fileName())
                                  : QObject::tr("Enter the password for %1").arg(QFileInfo(path).fileName()),
                          {}, true, &ok);
        if (!ok) return nullptr;
    }
    if (!quiet && w && !qEnvironmentVariableIsSet("FOLIO_NO_DIALOGS"))
        w->error(QObject::tr("Folio could not open “%1”.").arg(QFileInfo(path).fileName()));
    return nullptr;
}

// ------------------------------------------------------------------ pickers
QString DialogCtl::pickFile(const QString& title, const QString& filter, const QString& current) { return m_win->openFileName(title, filter, current); }
QStringList DialogCtl::pickFiles(const QString& title, const QString& filter, const QString& dir) { return m_win->openFileNames(title, filter, dir); }
QString DialogCtl::pickFolder(const QString& title, const QString& current) { return m_win->directoryName(title, current); }
QString DialogCtl::pickSave(const QString& title, const QString& suggested, const QString& filter) { return m_win->saveFileName(title, suggested, filter); }

// ------------------------------------------------------------------ blank pages
BlankPageRequest blankPageRequest(PdfDoc* doc, const QList<int>& sel, const QVariantMap& r) {
    BlankPageRequest out;
    const int n = doc->pageCount();
    switch (r.value("position").toInt()) {
    case 0: out.at = organise::afterSelection(sel, n); break;
    case 1: out.at = organise::beforeSelection(sel); break;
    case 2: out.at = 0; break;
    default: out.at = n; break;
    }
    out.count = std::clamp(r.value("count", 1).toInt(), 1, 500);
    const int nb = std::clamp(out.at > 0 ? out.at - 1 : 0, 0, n - 1);        // neighbour = the page before the insertion point
    out.size = organise::blankPageSize(organise::PaperSize(r.value("paper").toInt()), doc->pageSize(nb), r.value("landscape").toBool(),
                                       QSizeF(r.value("customW", 210).toDouble() * 72 / 25.4, r.value("customH", 297).toDouble() * 72 / 25.4));
    return out;
}

// ------------------------------------------------------------------ insert / replace from another PDF
PagePickController::PagePickController(Kind kind, MainWindow* w, PdfDoc* target, const QList<int>& sel)
    : DialogCtl(w), m_kind(kind), m_target(target), m_sel(sel) {
    validate();
}
void PagePickController::setPath(const QString& p) {
    if (p == m_path && (m_src || p.isEmpty())) return;
    m_path = p;
    m_src.reset();
    if (!p.isEmpty()) m_src.reset(openPdfAsking(m_win, p));
    validate();
}
void PagePickController::validate() {
    m_valid = false;
    if (!m_src) m_info = m_path.isEmpty() ? tr("Choose a PDF file.") : tr("This file cannot be opened.");
    else {
        QString err;
        m_valid = organise::parseRanges(m_range, m_src->pageCount(), &m_pages, &err);
        m_info = m_valid ? tr("%n page(s) will be used (the file has %1).", nullptr, int(m_pages.size())).arg(m_src->pageCount()) : err;
        if (m_valid && m_pages.isEmpty()) { m_valid = false; m_info = tr("No pages selected."); }
    }
    emit changed();
}
int PagePickController::insertAt() const {
    const int n = m_target->pageCount();
    if (m_kind == Kind::Replace) return n;
    switch (m_pos) {
    case 0: return organise::afterSelection(m_sel, n);
    case 1: return organise::beforeSelection(m_sel);
    case 2: return 0;
    case 3: return n;
    default: return std::clamp(m_before - 1, 0, n);
    }
}

// ------------------------------------------------------------------ crop
CropController::CropController(MainWindow* w, PdfDoc* doc, int docId, const QList<int>& sel)
    : DialogCtl(w), m_doc(doc), m_sel(sel), m_hasSel(!sel.isEmpty()) {
    const int page = sel.isEmpty() ? 0 : sel.first();
    m_size = doc->pageSize(page);
    m_preview = QStringLiteral("image://orgthumb/%1/%2/crop%3").arg(docId).arg(page).arg(quint64(doc->generation()));
}
QStringList CropController::unitNames() const { return {tr("Millimetres"), tr("Points"), tr("Inches"), tr("Centimetres")}; }
QStringList CropController::scopeNames() const {
    QStringList l;
    if (m_hasSel) l << tr("Selected pages (%1)").arg(m_sel.size());
    l << tr("All pages") << tr("Odd pages") << tr("Even pages");
    return l;
}
double CropController::factor() const {
    static const double f[] = {25.4 / 72.0, 1.0, 1.0 / 72.0, 2.54 / 72.0};
    return f[std::clamp(m_unit, 0, 3)];
}
QList<int> CropController::pages() const {
    const int n = m_doc->pageCount();
    int s = m_scopeIdx + (m_hasSel ? 0 : 1);          // without a selection the list starts at "All pages"
    switch (Scope(s)) {
    case Scope::Selection: return m_sel;
    case Scope::All: return organise::allPages(n);
    case Scope::Odd: return organise::oddPages(n);
    default: return organise::evenPages(n);
    }
}
double CropController::display(int side) const {
    const double v[4] = {m_margins.left(), m_margins.top(), m_margins.right(), m_margins.bottom()};
    return std::round(v[std::clamp(side, 0, 3)] * factor() * 100) / 100;
}
void CropController::setDisplay(int side, const QString& text) {
    bool ok = false;
    double v = QLocale().toDouble(text, &ok);
    if (!ok) v = text.toDouble(&ok);
    if (!ok) { emit changed(); return; }
    v = std::clamp(v, 0.0, 5000.0) / factor();
    switch (side) {
    case 0: m_margins.setLeft(v); break;
    case 1: m_margins.setTop(v); break;
    case 2: m_margins.setRight(v); break;
    default: m_margins.setBottom(v); break;
    }
    emit changed();
}
void CropController::drawRect(double x0, double y0, double x1, double y1) {
    QRectF r = QRectF(QPointF(x0, y0), QPointF(x1, y1)).normalized().intersected(QRectF(QPointF(0, 0), m_size));
    m_margins = QMarginsF(r.left(), r.top(), m_size.width() - r.right(), m_size.height() - r.bottom());
    emit changed();
}

} // namespace folio

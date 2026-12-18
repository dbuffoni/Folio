// Find & replace (FR-EDT-09), watermark and header/footer (FR-EDT-10) dialogs (QML dialogs, C++ controllers).
#include "features/edit_dialogs.h"
#include "features/edit_ui.h"
#include "core/edit_text.h"
#include <QFileInfo>
#include <QPointer>
#include <QThread>
#include <memory>

namespace folio::edit {

QList<int> parsePages(const QString& s, int count) {
    QList<int> out;
    for (const QString& part : s.split(',', Qt::SkipEmptyParts)) {
        const QStringList ab = part.trimmed().split('-');
        bool ok1 = false, ok2 = true;
        int a = ab[0].trimmed().toInt(&ok1), b = a;
        if (ab.size() == 2) b = ab[1].trimmed().toInt(&ok2);
        if (!ok1 || !ok2) continue;
        for (int i = qMax(1, a); i <= qMin(count, b); ++i) if (!out.contains(i - 1)) out << i - 1;
    }
    return out;
}
namespace {
FontSpec fontFromIndex(int i, bool bold, bool italic) {
    FontSpec f; f.family = i == 1 ? Family::Serif : i == 2 ? Family::Mono : Family::Sans; f.bold = bold; f.italic = italic; return f;
}
} // namespace

QString EditDialogHelper::pickImage() { return m_win->openFileName(tr("Watermark image"), tr("Images (*.png *.jpg *.jpeg)")); }

// ------------------------------------------------------------------ find & replace
ReplaceModel::ReplaceModel(PdfDoc* doc, QObject* parent) : QAbstractListModel(parent), m_doc(doc) {
    m_status = tr("Enter text to find, then preview the replacements.");
}
QHash<int, QByteArray> ReplaceModel::roleNames() const {
    return {{PageRole, "page"}, {BeforeRole, "before"}, {AfterRole, "after"}, {FontRole, "font"}, {CheckedRole, "checked"}};
}
QVariant ReplaceModel::data(const QModelIndex& idx, int role) const {
    if (!idx.isValid() || idx.row() >= m_hits.size()) return {};
    const ReplaceHit& h = m_hits[idx.row()];
    switch (role) {
    case PageRole: return h.page + 1;
    case BeforeRole: return h.before;
    case AfterRole: return h.after;
    case FontRole: return h.needsFontChange ? tr("substituted") : tr("original");
    case CheckedRole: return m_checked[idx.row()];
    }
    return {};
}
int ReplaceModel::checkedCount() const { int n = 0; for (bool b : m_checked) n += b; return n; }
void ReplaceModel::reset() {
    ++m_serial;
    m_busy = false; m_valid = false;
    beginResetModel(); m_hits.clear(); m_checked.clear(); endResetModel();
    m_status = tr("Enter text to find, then preview the replacements.");
    emit changed();
}
void ReplaceModel::setChecked(int row, bool on) {
    if (row < 0 || row >= m_checked.size() || m_checked[row] == on) return;
    m_checked[row] = on;
    emit dataChanged(index(row), index(row), {CheckedRole});
    emit changed();
}
void ReplaceModel::setAllChecked(bool on) {
    for (int i = 0; i < m_checked.size(); ++i) m_checked[i] = on;
    if (!m_checked.isEmpty()) emit dataChanged(index(0), index(m_checked.size() - 1), {CheckedRole});
    emit changed();
}
void ReplaceModel::preview(const QString& find, const QString& with, bool matchCase, bool wholeWords) {
    if (find.isEmpty()) return;
    const int my = ++m_serial;
    beginResetModel(); m_hits.clear(); m_checked.clear(); endResetModel();
    m_valid = false; m_busy = true;
    m_status = tr("Searching…");
    emit changed();
    QString err;
    const QByteArray bytes = m_doc->toBytes({}, &err);
    auto result = std::make_shared<QVector<ReplaceHit>>();
    QThread* th = QThread::create([=] {
        QString e; std::unique_ptr<PdfDoc> d(PdfDoc::openData(bytes, {}, &e));
        if (d) *result = findReplacePreview(*d, find, with, matchCase, wholeWords);
    });
    QPointer<ReplaceModel> self(this);
    connect(th, &QThread::finished, this, [=] {
        th->deleteLater();
        if (!self || my != m_serial) return;
        beginResetModel();
        m_hits = *result; m_checked = QVector<bool>(m_hits.size(), true);
        endResetModel();
        m_busy = false; m_valid = true;
        m_qFind = find; m_qWith = with; m_qCase = matchCase; m_qWhole = wholeWords;
        m_status = m_hits.isEmpty() ? tr("No matches.") : tr("%n line(s) will change.", nullptr, m_hits.size());
        emit changed();
    });
    th->start();
}
int ReplaceModel::apply(const QString& find, const QString& with, bool matchCase, bool wholeWords) {
    QVector<ReplaceHit> acc;
    const bool same = m_valid && find == m_qFind && with == m_qWith && matchCase == m_qCase && wholeWords == m_qWhole;
    if (same) { for (int i = 0; i < m_hits.size(); ++i) if (m_checked[i]) acc << m_hits[i]; }
    else acc = findReplacePreview(*m_doc, find, with, matchCase, wholeWords);
    return applyReplace(*m_doc, find, with, matchCase, wholeWords, acc);
}

void showFindReplace(MainWindow& w) {
    DocumentPage* page = w.current();
    if (!page) return;
    PdfDoc* doc = page->doc();
    ReplaceModel model(doc);
    const QVariantMap r = w.execDialog("edit/EditFindReplaceDialog", {}, &model);
    if (!r.value("accepted").toBool()) return;
    try {
        const int n = model.apply(r.value("find").toString(), r.value("with").toString(), r.value("matchCase").toBool(), r.value("wholeWords").toBool());
        w.toast(QObject::tr("%n line(s) replaced", nullptr, n), [doc] { doc->undo(); });
    } catch (const std::exception& e) { w.error(QObject::tr("Replace failed."), QString::fromUtf8(e.what())); }
}

// ------------------------------------------------------------------ watermark
void showWatermark(MainWindow& w) {
    DocumentPage* page = w.current();
    if (!page) return;
    PdfDoc* doc = page->doc();
    EditDialogHelper helper(&w);
    const QVariantMap r = w.execDialog("edit/EditWatermarkDialog", {{"defaultText", QObject::tr("CONFIDENTIAL")}}, &helper);
    if (!r.value("accepted").toBool()) return;
    WatermarkOpts o;
    const QString img = r.value("image").toString();
    o.text = img.isEmpty() ? r.value("text").toString() : QString();
    o.imageFile = img;
    o.font = fontFromIndex(r.value("font").toInt(), r.value("bold").toBool(), false);
    o.size = r.value("size", 64).toDouble();
    o.color = r.value("color", QColor(128, 128, 128)).value<QColor>();
    o.opacity = r.value("opacity", 30).toDouble() / 100.0;
    o.rotation = r.value("rotation", 45).toDouble();
    o.pos = WatermarkOpts::Pos(r.value("position").toInt());
    o.pages = parsePages(r.value("pages").toString(), doc->pageCount());
    try { addWatermark(*doc, o); w.toast(QObject::tr("Watermark added"), [doc] { doc->undo(); }); }
    catch (const std::exception& e) { w.error(QObject::tr("The watermark could not be added."), QString::fromUtf8(e.what())); }
}

// ------------------------------------------------------------------ header / footer
void showHeaderFooter(MainWindow& w) {
    DocumentPage* page = w.current();
    if (!page) return;
    PdfDoc* doc = page->doc();
    const QVariantMap r = w.execDialog("edit/EditHeaderFooterDialog", {});
    if (!r.value("accepted").toBool()) return;
    HeaderFooterOpts o;
    o.headerLeft = r.value("headerLeft").toString(); o.headerCenter = r.value("headerCenter").toString(); o.headerRight = r.value("headerRight").toString();
    o.footerLeft = r.value("footerLeft").toString(); o.footerCenter = r.value("footerCenter").toString(); o.footerRight = r.value("footerRight").toString();
    o.font = fontFromIndex(r.value("font").toInt(), false, false);
    o.size = r.value("size", 10).toDouble();
    o.color = r.value("color", QColor(Qt::black)).value<QColor>();
    o.margin = r.value("margin", 36).toDouble();
    o.pages = parsePages(r.value("pages").toString(), doc->pageCount());
    o.firstNumber = r.value("firstNumber", 1).toInt();
    o.fileName = QFileInfo(doc->path()).completeBaseName(); o.date = QDate::currentDate();
    try { addHeaderFooter(*doc, o); w.toast(QObject::tr("Header and footer added"), [doc] { doc->undo(); }); }
    catch (const std::exception& e) { w.error(QObject::tr("The header and footer could not be added."), QString::fromUtf8(e.what())); }
}

} // namespace folio::edit

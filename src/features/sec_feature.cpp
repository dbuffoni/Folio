// Security: properties editor, hidden data, passwords, redaction (FR-SEC-01..04, 12).
#include "features/sec_feature.h"
#include "core/sec_ops.h"
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include <QDir>
#include <QFileInfo>

namespace folio::sec {

void showMetadata(MainWindow& w) {
    DocumentPage* p = w.current();
    if (!p) return;
    PdfDoc* d = p->doc();
    const Metadata m = readMetadata(*d);
    const QVariantMap res = w.execDialog("app/AppMetadataDialog", {{"docTitle", m.title}, {"author", m.author}, {"subject", m.subject},
                                                                  {"keywords", m.keywords}, {"creator", m.creator}, {"producer", m.producer}});
    if (!res.value("accepted").toBool()) return;
    const Metadata n{res.value("docTitle").toString(), res.value("author").toString(), res.value("subject").toString(),
                     res.value("keywords").toString(), res.value("creator").toString(), res.value("producer").toString()};
    try { setMetadata(*d, n); w.toast(QObject::tr("Properties updated"), [d] { d->undo(); }); }
    catch (const std::exception& e) { w.error(QObject::tr("The properties could not be changed."), QString::fromUtf8(e.what())); }
}

void removeMetadata(MainWindow& w) {
    DocumentPage* p = w.current();
    if (!p) return;
    PdfDoc* d = p->doc();
    if (!w.confirm(QObject::tr("Remove all metadata"), QObject::tr("Remove the title, author, keywords, XMP data and other metadata from this document? You can undo this."), QObject::tr("Remove"))) return;
    try { removeAllMetadata(*d); w.toast(QObject::tr("Metadata removed"), [d] { d->undo(); }); }
    catch (const std::exception& e) { w.error(QObject::tr("The metadata could not be removed."), QString::fromUtf8(e.what())); }
}

void showHidden(MainWindow& w) {
    DocumentPage* p = w.current();
    if (!p) return;
    PdfDoc* d = p->doc();
    const HiddenReport r = scanHidden(*d);
    QVariantList items;
    auto add = [&](bool present, const QString& text, int flag) { if (present) items << QVariantMap{{"flag", flag}, {"text", text}, {"checked", true}}; };
    add(!r.attachments.isEmpty(), QObject::tr("Attachments (%1)").arg(r.attachments.join(", ")), Attachments);
    add(r.info, QObject::tr("Document information (title, author, ...)"), InfoDict);
    add(r.xmp, QObject::tr("XMP metadata"), Xmp);
    add(r.thumbnails > 0, QObject::tr("Page thumbnails (%1)").arg(r.thumbnails), Thumbnails);
    add(r.scripts > 0, QObject::tr("Scripts and actions (%1)").arg(r.scripts), Scripts);
    add(r.commentAuthors > 0, QObject::tr("Comment author names (%1)").arg(r.commentAuthors), CommentAuthors);
    const QVariantMap res = w.execDialog("app/AppHiddenDialog", {{"items", items}, {"any", r.any()}});
    if (!res.value("accepted").toBool()) return;
    const int flags = res.value("flags").toInt();
    if (!flags) return;
    try {
        const HiddenReport left = removeHidden(*d, flags);
        w.toast(left.any() ? QObject::tr("Hidden data removed; some items remain that were not selected") : QObject::tr("All selected hidden data removed"), [d] { d->undo(); });
    } catch (const std::exception& e) { w.error(QObject::tr("Hidden data could not be removed."), QString::fromUtf8(e.what())); }
}

void showPassword(MainWindow& w, bool remove) {
    DocumentPage* p = w.current();
    if (!p) return;
    PdfDoc* d = p->doc();
    QString base = QFileInfo(d->path()).completeBaseName();
    if (base.isEmpty()) base = QObject::tr("document");
    const QDir dir = QFileInfo(d->path()).dir();
    QString out, err;
    bool ok = false;
    if (remove) {
        if (!w.confirm(QObject::tr("Remove password"), QObject::tr("Save a copy of this document without a password?"), QObject::tr("Continue"))) return;
        out = w.saveFileName(QObject::tr("Save unprotected copy"), dir.filePath(base + QObject::tr("-unprotected") + ".pdf"), QObject::tr("PDF documents (*.pdf)"));
        if (out.isEmpty()) return;
        ok = saveUnprotectedCopy(*d, out, &err);
    } else {
        const QVariantMap res = w.execDialog("app/AppPasswordDialog");
        if (!res.value("accepted").toBool()) return;
        const QString user = res.value("user").toString();
        if (user.isEmpty()) return;
        out = w.saveFileName(QObject::tr("Save protected copy"), dir.filePath(base + QObject::tr("-protected") + ".pdf"), QObject::tr("PDF documents (*.pdf)"));
        if (out.isEmpty()) return;
        ok = saveProtectedCopy(*d, out, user, res.value("owner").toString(), &err);
    }
    if (ok) w.toast(QObject::tr("Saved %1").arg(QFileInfo(out).fileName()));
    else w.error(QObject::tr("The copy could not be saved."), err);
}

void showRedactApply(MainWindow& w) {
    DocumentPage* p = w.current();
    if (!p) return;
    PdfDoc* d = p->doc();
    int marks = 0;
    for (int i = 0; i < d->pageCount(); ++i) marks += redactMarks(*d, i).size();
    if (!marks) { w.message(QObject::tr("Apply redactions"), QObject::tr("No areas are marked. Use the Redact tool to mark areas first."), QMessageBox::Ok, QMessageBox::Ok, "info"); return; }
    const QVariantMap res = w.execDialog("app/AppRedactDialog", {{"marks", marks}, {"summary", QObject::tr("%n area(s) marked. Applying removes the covered content permanently (undo is available until you save).", nullptr, marks)}});
    if (!res.value("accepted").toBool()) return;
    RedactOptions o; o.rasterise = res.value("method", 0).toInt() == 0; o.dpi = res.value("dpi", 200).toInt(); o.scrubMetadata = res.value("scrub").toBool();
    try { const QList<int> pages = applyRedactions(*d, o); w.toast(QObject::tr("Redactions applied on %n page(s)", nullptr, pages.size()), [d] { d->undo(); }); }
    catch (const std::exception& e) { w.error(QObject::tr("Redactions could not be applied."), QString::fromUtf8(e.what())); }
}

class SecFeature : public Feature {
public:
    const char* id() const override { return "sec"; }
    void install(MainWindow& w) override {
        ActionList* t = w.menu("tools");
        auto cmd = [&](const QString& id, const QString& text, const QString& icon, std::function<void()> fn) {
            QAction* a = w.addCommand(id, text, icon, QKeySequence(), t);
            QObject::connect(a, &QAction::triggered, &w, [fn] { fn(); });
        };
        cmd("sec.metadata", QObject::tr("Document &properties…"), "tags", [&w] { showMetadata(w); });
        cmd("sec.removemetadata", QObject::tr("Remove all &metadata…"), "eraser", [&w] { removeMetadata(w); });
        cmd("sec.hidden", QObject::tr("Remove &hidden data…"), "eye-off", [&w] { showHidden(w); });
        cmd("sec.password", QObject::tr("Protect with &password…"), "key-round", [&w] { showPassword(w, false); });
        cmd("sec.removepassword", QObject::tr("Save copy without pass&word…"), "lock-open", [&w] { showPassword(w, true); });
        cmd("sec.applyredactions", QObject::tr("&Apply redactions…"), "shield-alert", [&w] { showRedactApply(w); });
        QAction* clr = w.addCommand("sec.clearredactions", QObject::tr("Clear redaction marks on page"), "", QKeySequence(), t);
        QObject::connect(clr, &QAction::triggered, &w, [&w] { if (auto* p = w.current()) { try { clearRedactMarks(*p->doc(), p->view()->currentPage()); } catch (...) {} } });
    }
};
FOLIO_FEATURE(SecFeature)

} // namespace folio::sec

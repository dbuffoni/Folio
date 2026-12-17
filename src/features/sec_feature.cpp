// Security: properties editor, hidden data, passwords, redaction (FR-SEC-01..04, 12).
#include "core/sec_ops.h"
#include "features/edit_ui.h"
#include "ui/feature.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

namespace folio::sec {

void showMetadata(MainWindow& w) {
    DocumentPage* p = w.current();
    if (!p) return;
    PdfDoc* d = p->doc();
    Metadata m = readMetadata(*d);
    QDialog dlg(&w);
    dlg.setObjectName("sec-metadata");
    dlg.setWindowTitle(QObject::tr("Document properties"));
    auto* form = new QFormLayout(&dlg);
    auto field = [&](const QString& label, const QString& v, bool ro = false) { auto* e = new QLineEdit(v); e->setReadOnly(ro); e->setAccessibleName(QString(label).remove('&')); form->addRow(label, e); return e; };
    auto* title = field(QObject::tr("&Title"), m.title); auto* author = field(QObject::tr("&Author"), m.author);
    auto* subject = field(QObject::tr("&Subject"), m.subject); auto* kw = field(QObject::tr("&Keywords"), m.keywords);
    auto* creator = field(QObject::tr("Creator"), m.creator); auto* producer = field(QObject::tr("Producer"), m.producer);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(bb);
    QObject::connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;
    Metadata n{title->text(), author->text(), subject->text(), kw->text(), creator->text(), producer->text()};
    try { setMetadata(*d, n); w.toast(QObject::tr("Properties updated"), [d] { d->undo(); }); }
    catch (const std::exception& e) { w.error(QObject::tr("The properties could not be changed."), QString::fromUtf8(e.what())); }
}

void removeMetadata(MainWindow& w) {
    DocumentPage* p = w.current();
    if (!p) return;
    PdfDoc* d = p->doc();
    if (QMessageBox::question(&w, QObject::tr("Remove all metadata"), QObject::tr("Remove the title, author, keywords, XMP data and other metadata from this document? You can undo this.")) != QMessageBox::Yes) return;
    try { removeAllMetadata(*d); w.toast(QObject::tr("Metadata removed"), [d] { d->undo(); }); }
    catch (const std::exception& e) { w.error(QObject::tr("The metadata could not be removed."), QString::fromUtf8(e.what())); }
}

void showHidden(MainWindow& w) {
    DocumentPage* p = w.current();
    if (!p) return;
    PdfDoc* d = p->doc();
    HiddenReport r = scanHidden(*d);
    QDialog dlg(&w);
    dlg.setObjectName("sec-hidden");
    dlg.setWindowTitle(QObject::tr("Remove hidden data"));
    auto* lay = new QVBoxLayout(&dlg);
    lay->addWidget(new QLabel(r.any() ? QObject::tr("This document contains the following hidden data. Tick what to remove.") : QObject::tr("No hidden data was found.")));
    struct Row { QCheckBox* box; int flag; };
    QList<Row> rows;
    auto add = [&](bool present, const QString& text, int flag) {
        if (!present) return;
        auto* c = new QCheckBox(text); c->setChecked(true); lay->addWidget(c); rows << Row{c, flag};
    };
    add(!r.attachments.isEmpty(), QObject::tr("Attachments (%1)").arg(r.attachments.join(", ")), Attachments);
    add(r.info, QObject::tr("Document information (title, author, ...)"), InfoDict);
    add(r.xmp, QObject::tr("XMP metadata"), Xmp);
    add(r.thumbnails > 0, QObject::tr("Page thumbnails (%1)").arg(r.thumbnails), Thumbnails);
    add(r.scripts > 0, QObject::tr("Scripts and actions (%1)").arg(r.scripts), Scripts);
    add(r.commentAuthors > 0, QObject::tr("Comment author names (%1)").arg(r.commentAuthors), CommentAuthors);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto* ok = bb->addButton(QObject::tr("&Remove"), QDialogButtonBox::AcceptRole);
    ok->setEnabled(r.any());
    lay->addWidget(bb);
    QObject::connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;
    int flags = 0;
    for (const Row& r2 : rows) if (r2.box->isChecked()) flags |= r2.flag;
    if (!flags) return;
    try {
        HiddenReport left = removeHidden(*d, flags);
        w.toast(left.any() ? QObject::tr("Hidden data removed; some items remain that were not selected") : QObject::tr("All selected hidden data removed"), [d] { d->undo(); });
    } catch (const std::exception& e) { w.error(QObject::tr("Hidden data could not be removed."), QString::fromUtf8(e.what())); }
}

void showPassword(MainWindow& w, bool remove) {
    DocumentPage* p = w.current();
    if (!p) return;
    PdfDoc* d = p->doc();
    QString base = QFileInfo(d->path()).completeBaseName();
    if (base.isEmpty()) base = QObject::tr("document");
    QString out; QString err; bool ok = false;
    if (remove) {
        if (QMessageBox::question(&w, QObject::tr("Remove password"), QObject::tr("Save a copy of this document without a password?")) != QMessageBox::Yes) return;
        out = QFileDialog::getSaveFileName(&w, QObject::tr("Save unprotected copy"), QFileInfo(d->path()).dir().filePath(base + QObject::tr("-unprotected") + ".pdf"), QObject::tr("PDF documents (*.pdf)"));
        if (out.isEmpty()) return;
        ok = saveUnprotectedCopy(*d, out, &err);
    } else {
        QDialog dlg(&w);
        dlg.setObjectName("sec-password");
        dlg.setWindowTitle(QObject::tr("Protect with a password"));
        auto* form = new QFormLayout(&dlg);
        auto pw = [&](const QString& l) { auto* e = new QLineEdit; e->setEchoMode(QLineEdit::Password); e->setAccessibleName(l); form->addRow(l, e); return e; };
        auto* user = pw(QObject::tr("Password to open")); auto* again = pw(QObject::tr("Repeat password")); auto* owner = pw(QObject::tr("Owner password (optional)"));
        form->addRow(new QLabel(QObject::tr("The copy is encrypted with AES-256.")));
        auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        form->addRow(bb);
        QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
        QObject::connect(bb, &QDialogButtonBox::accepted, &dlg, [&] {
            if (user->text().isEmpty()) { QMessageBox::warning(&dlg, QObject::tr("Password"), QObject::tr("Enter a password.")); return; }
            if (user->text() != again->text()) { QMessageBox::warning(&dlg, QObject::tr("Password"), QObject::tr("The passwords do not match.")); return; }
            dlg.accept();
        });
        if (dlg.exec() != QDialog::Accepted) return;
        out = QFileDialog::getSaveFileName(&w, QObject::tr("Save protected copy"), QFileInfo(d->path()).dir().filePath(base + QObject::tr("-protected") + ".pdf"), QObject::tr("PDF documents (*.pdf)"));
        if (out.isEmpty()) return;
        ok = saveProtectedCopy(*d, out, user->text(), owner->text(), &err);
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
    if (!marks) { QMessageBox::information(&w, QObject::tr("Apply redactions"), QObject::tr("No areas are marked. Use the Redact tool to mark areas first.")); return; }
    QDialog dlg(&w);
    dlg.setObjectName("sec-redact");
    dlg.setWindowTitle(QObject::tr("Apply redactions"));
    auto* form = new QFormLayout(&dlg);
    form->addRow(new QLabel(QObject::tr("%n area(s) marked. Applying removes the covered content permanently (undo is available until you save).", nullptr, marks)));
    auto* mode = new QComboBox; mode->setAccessibleName(QObject::tr("Method"));
    mode->addItem(QObject::tr("Rasterise affected pages (safest)"));
    mode->addItem(QObject::tr("Remove covered content, keep the rest as vector"));
    auto* dpi = new QSpinBox; dpi->setRange(72, 600); dpi->setValue(200); dpi->setSuffix(QObject::tr(" dpi")); dpi->setAccessibleName(QObject::tr("Resolution"));
    auto* scrub = new QCheckBox(QObject::tr("Also remove document metadata"));
    form->addRow(QObject::tr("Method"), mode); form->addRow(QObject::tr("Resolution"), dpi); form->addRow(scrub);
    QObject::connect(mode, &QComboBox::currentIndexChanged, dpi, [dpi](int i) { dpi->setEnabled(i == 0); });
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Cancel);
    bb->addButton(QObject::tr("&Apply redactions"), QDialogButtonBox::AcceptRole);
    form->addRow(bb);
    QObject::connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;
    RedactOptions o; o.rasterise = mode->currentIndex() == 0; o.dpi = dpi->value(); o.scrubMetadata = scrub->isChecked();
    try { QList<int> pages = applyRedactions(*d, o); w.toast(QObject::tr("Redactions applied on %n page(s)", nullptr, pages.size()), [d] { d->undo(); }); }
    catch (const std::exception& e) { w.error(QObject::tr("Redactions could not be applied."), QString::fromUtf8(e.what())); }
}

class SecFeature : public Feature {
public:
    const char* id() const override { return "sec"; }
    void install(MainWindow& w) override {
        QMenu* t = w.menu("tools");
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

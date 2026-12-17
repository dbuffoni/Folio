// Find & replace (FR-EDT-09), watermark and header/footer (FR-EDT-10) dialogs.
#include "features/edit_ui.h"
#include "core/edit_text.h"
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QThread>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <memory>

namespace folio::edit {

namespace {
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
FontSpec fontFromIndex(int i, bool bold, bool italic) {
    FontSpec f; f.family = i == 1 ? Family::Serif : i == 2 ? Family::Mono : Family::Sans; f.bold = bold; f.italic = italic; return f;
}
QComboBox* fontCombo(QWidget* p) {
    auto* c = new QComboBox(p); c->setAccessibleName(QObject::tr("Font"));
    c->addItems({QObject::tr("Sans"), QObject::tr("Serif"), QObject::tr("Monospace")});
    return c;
}
void colourButton(QPushButton* b, QColor* c) {
    b->setText(c->name());
    QObject::connect(b, &QPushButton::clicked, b, [b, c] { QColor n = QColorDialog::getColor(*c, b, QObject::tr("Colour")); if (n.isValid()) { *c = n; b->setText(n.name()); } });
}
} // namespace

// ------------------------------------------------------------------ find & replace
void showFindReplace(MainWindow& w) {
    DocumentPage* page = w.current();
    if (!page) return;
    PdfDoc* doc = page->doc();
    QDialog dlg(&w);
    dlg.setObjectName("edit-findreplace");
    dlg.setWindowTitle(QObject::tr("Find and replace"));
    dlg.resize(640, 480);
    auto* lay = new QVBoxLayout(&dlg);
    auto* form = new QFormLayout;
    auto* find = new QLineEdit; find->setAccessibleName(QObject::tr("Find"));
    auto* with = new QLineEdit; with->setAccessibleName(QObject::tr("Replace with"));
    form->addRow(QObject::tr("&Find"), find);
    form->addRow(QObject::tr("Replace &with"), with);
    lay->addLayout(form);
    auto* cs = new QCheckBox(QObject::tr("&Match case")); auto* whole = new QCheckBox(QObject::tr("Whole &words"));
    lay->addWidget(cs); lay->addWidget(whole);
    auto* preview = new QPushButton(QObject::tr("&Preview")); preview->setDefault(true);
    lay->addWidget(preview);
    auto* tree = new QTreeWidget;
    tree->setHeaderLabels({QObject::tr("Page"), QObject::tr("Before"), QObject::tr("After"), QObject::tr("Font")});
    tree->setRootIsDecorated(false);
    tree->setAccessibleName(QObject::tr("Replacements preview"));
    tree->header()->setSectionResizeMode(QHeaderView::Interactive);
    lay->addWidget(tree, 1);
    auto* status = new QLabel(QObject::tr("Enter text to find, then preview the replacements."));
    lay->addWidget(status);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Close);
    auto* apply = bb->addButton(QObject::tr("&Replace selected"), QDialogButtonBox::AcceptRole);
    apply->setEnabled(false);
    lay->addWidget(bb);
    QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    auto hits = std::make_shared<QVector<ReplaceHit>>();
    auto serial = std::make_shared<int>(0);
    QObject::connect(preview, &QPushButton::clicked, &dlg, [&, hits, serial] {
        if (find->text().isEmpty()) return;
        const int my = ++*serial;
        tree->clear(); apply->setEnabled(false);
        status->setText(QObject::tr("Searching…"));
        QString err;
        QByteArray bytes = doc->toBytes({}, &err);
        QString f = find->text(), r = with->text(); bool c = cs->isChecked(), wh = whole->isChecked();
        auto result = std::make_shared<QVector<ReplaceHit>>();
        QThread* th = QThread::create([=] {
            QString e; std::unique_ptr<PdfDoc> d(PdfDoc::openData(bytes, {}, &e));
            if (d) *result = findReplacePreview(*d, f, r, c, wh);
        });
        QObject::connect(th, &QThread::finished, &dlg, [=, &dlg, &tree, &status, &apply] {
            th->deleteLater();
            if (my != *serial) return;
            *hits = *result;
            tree->clear();
            for (const ReplaceHit& h : *hits) {
                auto* it = new QTreeWidgetItem(tree, {QString::number(h.page + 1), h.before, h.after, h.needsFontChange ? QObject::tr("substituted") : QObject::tr("original")});
                it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
                it->setCheckState(0, Qt::Checked);
            }
            status->setText(hits->isEmpty() ? QObject::tr("No matches.") : QObject::tr("%n line(s) will change.", nullptr, hits->size()));
            apply->setEnabled(!hits->isEmpty());
            Q_UNUSED(dlg)
        });
        th->start();
    });
    QObject::connect(apply, &QPushButton::clicked, &dlg, [&, hits] {
        QVector<ReplaceHit> acc;
        for (int i = 0; i < tree->topLevelItemCount(); ++i)
            if (tree->topLevelItem(i)->checkState(0) == Qt::Checked && i < hits->size()) acc << (*hits)[i];
        try {
            int n = applyReplace(*doc, find->text(), with->text(), cs->isChecked(), whole->isChecked(), acc);
            w.toast(QObject::tr("%n line(s) replaced", nullptr, n), [doc] { doc->undo(); });
            dlg.accept();
        } catch (const std::exception& e) { w.error(QObject::tr("Replace failed."), QString::fromUtf8(e.what())); }
    });
    dlg.exec();
}

// ------------------------------------------------------------------ watermark
void showWatermark(MainWindow& w) {
    DocumentPage* page = w.current();
    if (!page) return;
    PdfDoc* doc = page->doc();
    QDialog dlg(&w);
    dlg.setObjectName("edit-watermark");
    dlg.setWindowTitle(QObject::tr("Add watermark"));
    auto* form = new QFormLayout(&dlg);
    auto* text = new QLineEdit(QObject::tr("CONFIDENTIAL")); text->setAccessibleName(QObject::tr("Watermark text"));
    auto* img = new QLineEdit; img->setAccessibleName(QObject::tr("Watermark image"));
    auto* browse = new QPushButton(QObject::tr("Browse…"));
    QObject::connect(browse, &QPushButton::clicked, &dlg, [&] { QString f = QFileDialog::getOpenFileName(&dlg, QObject::tr("Watermark image"), {}, QObject::tr("Images (*.png *.jpg *.jpeg)")); if (!f.isEmpty()) img->setText(f); });
    auto* imgRow = new QHBoxLayout; imgRow->addWidget(img); imgRow->addWidget(browse);
    auto* font = fontCombo(&dlg);
    auto* bold = new QCheckBox(QObject::tr("Bold"));
    auto* size = new QDoubleSpinBox; size->setRange(6, 400); size->setValue(64); size->setAccessibleName(QObject::tr("Size"));
    QColor col(128, 128, 128);
    auto* colBtn = new QPushButton; colourButton(colBtn, &col); colBtn->setAccessibleName(QObject::tr("Colour"));
    auto* opacity = new QDoubleSpinBox; opacity->setRange(1, 100); opacity->setValue(30); opacity->setSuffix(" %"); opacity->setAccessibleName(QObject::tr("Opacity"));
    auto* rot = new QDoubleSpinBox; rot->setRange(-180, 180); rot->setValue(45); rot->setSuffix("°"); rot->setAccessibleName(QObject::tr("Rotation"));
    auto* pos = new QComboBox; pos->setAccessibleName(QObject::tr("Position"));
    pos->addItems({QObject::tr("Centre"), QObject::tr("Top left"), QObject::tr("Top centre"), QObject::tr("Top right"), QObject::tr("Bottom left"), QObject::tr("Bottom centre"), QObject::tr("Bottom right")});
    auto* pages = new QLineEdit; pages->setPlaceholderText(QObject::tr("All pages (or e.g. 1-3, 5)")); pages->setAccessibleName(QObject::tr("Pages"));
    form->addRow(QObject::tr("&Text"), text);
    form->addRow(QObject::tr("&Image"), imgRow);
    form->addRow(QObject::tr("Font"), font);
    form->addRow(QString(), bold);
    form->addRow(QObject::tr("Size"), size);
    form->addRow(QObject::tr("Colour"), colBtn);
    form->addRow(QObject::tr("Opacity"), opacity);
    form->addRow(QObject::tr("Rotation"), rot);
    form->addRow(QObject::tr("Position"), pos);
    form->addRow(QObject::tr("Pages"), pages);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(bb);
    QObject::connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;
    WatermarkOpts o;
    o.text = img->text().isEmpty() ? text->text() : QString();
    o.imageFile = img->text();
    o.font = fontFromIndex(font->currentIndex(), bold->isChecked(), false);
    o.size = size->value(); o.color = col; o.opacity = opacity->value() / 100.0; o.rotation = rot->value();
    o.pos = WatermarkOpts::Pos(pos->currentIndex());
    o.pages = parsePages(pages->text(), doc->pageCount());
    try { addWatermark(*doc, o); w.toast(QObject::tr("Watermark added"), [doc] { doc->undo(); }); }
    catch (const std::exception& e) { w.error(QObject::tr("The watermark could not be added."), QString::fromUtf8(e.what())); }
}

// ------------------------------------------------------------------ header / footer
void showHeaderFooter(MainWindow& w) {
    DocumentPage* page = w.current();
    if (!page) return;
    PdfDoc* doc = page->doc();
    QDialog dlg(&w);
    dlg.setObjectName("edit-headerfooter");
    dlg.setWindowTitle(QObject::tr("Header, footer and page numbers"));
    auto* form = new QFormLayout(&dlg);
    form->addRow(new QLabel(QObject::tr("Tokens: {page} {pages} {date} {name}")));
    auto field = [&](const QString& label, const QString& def = {}) { auto* e = new QLineEdit(def); e->setAccessibleName(label); form->addRow(label, e); return e; };
    auto* hl = field(QObject::tr("Header left")); auto* hc = field(QObject::tr("Header centre")); auto* hr = field(QObject::tr("Header right"));
    auto* fl = field(QObject::tr("Footer left")); auto* fc = field(QObject::tr("Footer centre"), QStringLiteral("{page} / {pages}")); auto* fr = field(QObject::tr("Footer right"));
    auto* font = fontCombo(&dlg);
    auto* size = new QDoubleSpinBox; size->setRange(5, 72); size->setValue(10); size->setAccessibleName(QObject::tr("Size"));
    QColor col(Qt::black);
    auto* colBtn = new QPushButton; colourButton(colBtn, &col); colBtn->setAccessibleName(QObject::tr("Colour"));
    auto* margin = new QDoubleSpinBox; margin->setRange(0, 200); margin->setValue(36); margin->setAccessibleName(QObject::tr("Margin"));
    auto* first = new QDoubleSpinBox; first->setDecimals(0); first->setRange(0, 9999); first->setValue(1); first->setAccessibleName(QObject::tr("First page number"));
    auto* pages = new QLineEdit; pages->setPlaceholderText(QObject::tr("All pages (or e.g. 2-10)")); pages->setAccessibleName(QObject::tr("Pages"));
    form->addRow(QObject::tr("Font"), font); form->addRow(QObject::tr("Size"), size); form->addRow(QObject::tr("Colour"), colBtn);
    form->addRow(QObject::tr("Margin"), margin); form->addRow(QObject::tr("First page number"), first); form->addRow(QObject::tr("Pages"), pages);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(bb);
    QObject::connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    if (dlg.exec() != QDialog::Accepted) return;
    HeaderFooterOpts o;
    o.headerLeft = hl->text(); o.headerCenter = hc->text(); o.headerRight = hr->text();
    o.footerLeft = fl->text(); o.footerCenter = fc->text(); o.footerRight = fr->text();
    o.font = fontFromIndex(font->currentIndex(), false, false); o.size = size->value(); o.color = col; o.margin = margin->value();
    o.pages = parsePages(pages->text(), doc->pageCount()); o.firstNumber = int(first->value());
    o.fileName = QFileInfo(doc->path()).completeBaseName(); o.date = QDate::currentDate();
    try { addHeaderFooter(*doc, o); w.toast(QObject::tr("Header and footer added"), [doc] { doc->undo(); }); }
    catch (const std::exception& e) { w.error(QObject::tr("The header and footer could not be added."), QString::fromUtf8(e.what())); }
}

} // namespace folio::edit

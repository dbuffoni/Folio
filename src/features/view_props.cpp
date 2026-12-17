#include "features/view_props.h"
#include "core/view_async.h"
#include "features/app_prefs.h"
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPointer>
#include <QRegularExpression>
#include <QTabWidget>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace folio {
QLabel* PropertiesDialog::row(const QString& key, const QString& label) {
    auto* l = new QLabel(QStringLiteral("…"));
    l->setObjectName("prop-" + key);
    l->setTextInteractionFlags(Qt::TextSelectableByMouse);
    l->setWordWrap(true);
    m_form->addRow(label, l);
    m_rows[key] = l;
    return l;
}

QString PropertiesDialog::value(const QString& f) const { auto* l = m_rows.value(f); return l ? l->text() : QString(); }

PropertiesDialog::PropertiesDialog(DocumentPage* page, QWidget* parent) : QDialog(parent), m_page(page) {
    qRegisterMetaType<folio::view::DocProps>();
    setObjectName("properties-dialog");
    setWindowTitle(tr("Document properties"));
    resize(520, 560);
    auto* lay = new QVBoxLayout(this);
    auto* tabs = new QTabWidget;
    auto* gen = new QWidget;
    m_form = new QFormLayout(gen);
    m_form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    PdfDoc* d = page->doc();
    const DocInfo in = d->info();
    auto set = [](QLabel* l, const QString& s) { l->setText(s.isEmpty() ? QObject::tr("—") : s); };
    set(row("file", tr("File name:")), d->path().isEmpty() ? tr("(not saved yet)") : QFileInfo(d->path()).fileName());
    set(row("location", tr("Location:")), d->path().isEmpty() ? QString() : QFileInfo(d->path()).absolutePath());
    set(row("title", tr("Title:")), in.title);
    set(row("author", tr("Author:")), in.author);
    set(row("subject", tr("Subject:")), in.subject);
    set(row("keywords", tr("Keywords:")), in.keywords);
    set(row("creator", tr("Created with:")), in.creator);
    set(row("producer", tr("PDF producer:")), in.producer);
    set(row("version", tr("PDF version:")), in.version);
    set(row("pages", tr("Pages:")), QString::number(d->pageCount()));
    row("size", tr("Page size:"));
    row("filesize", tr("File size:"));
    row("created", tr("Created:"));
    row("modified", tr("Modified:"));
    row("encryption", tr("Encryption:"));
    set(row("features", tr("Contents:")), QStringList{in.hasForm ? tr("form fields") : QString(), in.hasSignatures ? tr("digital signatures") : QString(), in.hasXfa ? tr("XFA form (not supported)") : QString()}.join(QStringLiteral(", ")).replace(QRegularExpression("^(, )+|(, )+$"), ""));
    tabs->addTab(gen, tr("General"));
    m_fonts = new QTreeWidget;
    m_fonts->setObjectName("prop-fonts");
    m_fonts->setRootIsDecorated(false);
    m_fonts->setHeaderLabels({tr("Font"), tr("Type"), tr("Embedded")});
    m_fonts->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_fonts->setAlternatingRowColors(true);
    tabs->addTab(m_fonts, tr("Fonts"));
    lay->addWidget(tabs, 1);
    auto* bb = new QDialogButtonBox(QDialogButtonBox::Close);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::accept);
    lay->addWidget(bb);

    const view::DocSource src = view::sourceFor(*d);
    const QString path = d->path();
    QPointer<PropertiesDialog> self(this);
    view::runAsync([self, src, path] {
        view::DocProps props;
        std::unique_ptr<PdfDoc> pd(src.open());
        if (pd) { try { props = view::gatherProps(*pd, path); } catch (const std::exception&) {} }
        QObject* o = self.data();
        if (o) QMetaObject::invokeMethod(o, [self, props] { if (self) self->onProps(props); }, Qt::QueuedConnection);
    });
}

void PropertiesDialog::onProps(const view::DocProps& p) {
    const QString unit = prefs::units();
    QStringList sizes;
    for (const auto& g : p.sizes) sizes << (p.sizes.size() > 1 ? tr("%1 (%n page(s))", nullptr, g.count).arg(view::formatSize(g.size, unit)) : view::formatSize(g.size, unit));
    m_rows["size"]->setText(sizes.isEmpty() ? tr("—") : sizes.join('\n'));
    m_rows["filesize"]->setText(p.fileSize >= 0 ? tr("%1 (%2 bytes)").arg(QLocale().formattedDataSize(p.fileSize), QLocale().toString(p.fileSize)) : tr("Not saved yet"));
    m_rows["created"]->setText(p.created.isEmpty() ? tr("—") : p.created);
    m_rows["modified"]->setText(p.modified.isEmpty() ? tr("—") : p.modified);
    QString enc = p.encryption.isEmpty() ? (p.info.encrypted ? tr("Encrypted") : tr("Not encrypted")) : tr("Encrypted (%1)").arg(p.encryption);
    if (p.info.encrypted) {
        QStringList perms;
        perms << (p.printAllowed ? tr("printing allowed") : tr("printing not allowed")) << (p.copyAllowed ? tr("copying allowed") : tr("copying not allowed")) << (p.editAllowed ? tr("editing allowed") : tr("editing not allowed"));
        enc += "\n" + perms.join(", ");
    }
    m_rows["encryption"]->setText(enc);
    m_fonts->clear();
    for (const auto& f : p.fonts) {
        auto* it = new QTreeWidgetItem({f.name, f.type, f.embedded ? (f.subset ? tr("Yes (subset)") : tr("Yes")) : tr("No")});
        m_fonts->addTopLevelItem(it);
    }
    if (p.fonts.isEmpty()) m_fonts->addTopLevelItem(new QTreeWidgetItem({tr("This document uses no fonts."), QString(), QString()}));
    m_ready = true;
    emit scanned();
}

class ViewProps : public Feature {
public:
    const char* id() const override { return "view-props"; }
    void install(MainWindow& w) override {
        auto* a = w.addCommand("file.properties", QObject::tr("Document &properties…"), "info", QKeySequence(Qt::ALT | Qt::Key_Return), w.menu("file"));
        QObject::connect(a, &QAction::triggered, &w, [&w] {
            if (auto* p = w.current()) { auto* d = new PropertiesDialog(p, &w); d->setAttribute(Qt::WA_DeleteOnClose); d->open(); }
        });
    }
};
FOLIO_FEATURE(ViewProps)
} // namespace folio

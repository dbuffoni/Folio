#include "features/view_props.h"
#include "core/view_async.h"
#include "features/app_prefs.h"
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include <QFileInfo>
#include <QLocale>
#include <QPointer>
#include <QRegularExpression>
#include <QTimer>

namespace folio {
void PropertiesController::set(const QString& key, const QString& value) {
    for (int i = 0; i < m_rows.size(); ++i) {
        QVariantMap r = m_rows[i].toMap();
        if (r.value("key").toString() == key) { r["value"] = value; m_rows[i] = r; return; }
    }
}

QString PropertiesController::value(const QString& key) const {
    for (const auto& v : m_rows) { const QVariantMap r = v.toMap(); if (r.value("key").toString() == key) return r.value("value").toString(); }
    return {};
}

PropertiesController::PropertiesController(DocumentPage* page, QObject* parent) : QObject(parent), m_page(page) {
    qRegisterMetaType<folio::view::DocProps>();
    PdfDoc* d = page->doc();
    const DocInfo in = d->info();
    auto dash = [](const QString& s) { return s.isEmpty() ? QObject::tr("—") : s; };
    auto row = [this](const QString& key, const QString& label, const QString& value) { m_rows << QVariantMap{{"key", key}, {"label", label}, {"value", value}}; };
    const QString wait = QStringLiteral("…");
    row("file", tr("File name:"), d->path().isEmpty() ? tr("(not saved yet)") : QFileInfo(d->path()).fileName());
    row("location", tr("Location:"), dash(d->path().isEmpty() ? QString() : QFileInfo(d->path()).absolutePath()));
    row("title", tr("Title:"), dash(in.title));
    row("author", tr("Author:"), dash(in.author));
    row("subject", tr("Subject:"), dash(in.subject));
    row("keywords", tr("Keywords:"), dash(in.keywords));
    row("creator", tr("Created with:"), dash(in.creator));
    row("producer", tr("PDF producer:"), dash(in.producer));
    row("version", tr("PDF version:"), dash(in.version));
    row("pages", tr("Pages:"), QString::number(d->pageCount()));
    row("size", tr("Page size:"), wait);
    row("filesize", tr("File size:"), wait);
    row("created", tr("Created:"), wait);
    row("modified", tr("Modified:"), wait);
    row("encryption", tr("Encryption:"), wait);
    row("features", tr("Contents:"), dash(QStringList{in.hasForm ? tr("form fields") : QString(), in.hasSignatures ? tr("digital signatures") : QString(), in.hasXfa ? tr("XFA form (not supported)") : QString()}.join(QStringLiteral(", ")).replace(QRegularExpression("^(, )+|(, )+$"), "")));

    const view::DocSource src = view::sourceFor(*d);
    const QString path = d->path();
    QPointer<PropertiesController> self(this);
    view::runAsync([self, src, path] {
        view::DocProps props;
        std::unique_ptr<PdfDoc> pd(src.open());
        if (pd) { try { props = view::gatherProps(*pd, path); } catch (const std::exception&) {} }
        QObject* o = self.data();
        if (o) QMetaObject::invokeMethod(o, [self, props] { if (self) self->onProps(props); }, Qt::QueuedConnection);
    });
}

void PropertiesController::onProps(const view::DocProps& p) {
    const QString unit = prefs::units();
    QStringList sizes;
    for (const auto& g : p.sizes) sizes << (p.sizes.size() > 1 ? tr("%1 (%n page(s))", nullptr, g.count).arg(view::formatSize(g.size, unit)) : view::formatSize(g.size, unit));
    set("size", sizes.isEmpty() ? tr("—") : sizes.join('\n'));
    set("filesize", p.fileSize >= 0 ? tr("%1 (%2 bytes)").arg(QLocale().formattedDataSize(p.fileSize), QLocale().toString(p.fileSize)) : tr("Not saved yet"));
    set("created", p.created.isEmpty() ? tr("—") : p.created);
    set("modified", p.modified.isEmpty() ? tr("—") : p.modified);
    QString enc = p.encryption.isEmpty() ? (p.info.encrypted ? tr("Encrypted") : tr("Not encrypted")) : tr("Encrypted (%1)").arg(p.encryption);
    if (p.info.encrypted) {
        QStringList perms;
        perms << (p.printAllowed ? tr("printing allowed") : tr("printing not allowed")) << (p.copyAllowed ? tr("copying allowed") : tr("copying not allowed")) << (p.editAllowed ? tr("editing allowed") : tr("editing not allowed"));
        enc += "\n" + perms.join(", ");
    }
    set("encryption", enc);
    m_fonts.clear();
    for (const auto& f : p.fonts)
        m_fonts << QVariantMap{{"name", f.name}, {"type", f.type}, {"embedded", f.embedded ? (f.subset ? tr("Yes (subset)") : tr("Yes")) : tr("No")}};
    m_ready = true;
    emit changed();
    emit scanned();
}

class ViewProps : public Feature {
public:
    const char* id() const override { return "view-props"; }
    void install(MainWindow& w) override {
        auto* a = w.addCommand("file.properties", QObject::tr("Document &properties…"), "info", QKeySequence(Qt::ALT | Qt::Key_Return), w.menu("file"));
        QObject::connect(a, &QAction::triggered, &w, [&w] {
            auto* p = w.current();
            if (!p) return;
            auto* ctl = new PropertiesController(p, p);
            w.execDialog("view/ViewPropertiesDialog", {}, ctl);
            QTimer::singleShot(1000, ctl, &QObject::deleteLater);       // the dialog fades out first
        });
    }
};
FOLIO_FEATURE(ViewProps)
} // namespace folio

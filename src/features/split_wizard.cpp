#include "features/split_wizard.h"
#include "core/organise_ops.h"
#include "features/organise_job.h"
#include "ui/mainwindow.h"
#include "ui/settings.h"
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>

namespace folio {

SplitController::SplitController(MainWindow* win, DocumentPage* source) : DialogCtl(win), m_page(source) {
    m_cancel = std::make_shared<std::atomic<bool>>(false);
    // default source: the current document
    if (source && !source->path().isEmpty()) {
        m_folder = QFileInfo(source->path()).absolutePath();
        setSourceFile(source->path());
    } else {
        m_folder = settings::store().value("split/dir", QDir::homePath()).toString();
        if (source) { m_useDocBytes = true; m_pages = source->doc()->pageCount(); }
    }
    replan();
}
SplitController::~SplitController() { if (m_cancel) *m_cancel = true; }

bool SplitController::setSourceFile(const QString& path) {
    if (path.isEmpty()) { m_doc.reset(); m_pages = 0; m_srcPath.clear(); replan(); return false; }
    m_doc.reset(openPdfAsking(m_win, path));
    m_useDocBytes = false;
    if (!m_doc) { m_pages = 0; m_srcPath = path; m_error = tr("This file cannot be opened."); replan(); return false; }
    m_srcPath = QFileInfo(path).absoluteFilePath();
    m_pages = m_doc->pageCount();
    replan();
    return true;
}

void SplitController::replan() {
    m_plan.clear();
    m_error.clear();
    if (m_pages > 0 && !(m_srcPath.size() && !m_doc && !m_useDocBytes)) {
        QList<split::Part> parts;
        QString base = m_srcPath.isEmpty() ? (m_page ? QFileInfo(m_page->title()).completeBaseName() : QStringLiteral("document")) : QFileInfo(m_srcPath).completeBaseName();
        if (split::planParts(m_pages, m_mode, m_ranges, m_every, &parts, &m_error))
            split::planFiles(parts, m_template, base, QDir(m_folder), m_conflict, &m_plan, &m_error);
    } else if (m_error.isEmpty()) {
        m_error = m_srcPath.isEmpty() ? tr("Choose the PDF to split.") : tr("This file cannot be opened.");
    }
    emit changed();
}

QVariantList SplitController::preview() const {
    QVariantList l;
    for (const auto& f : m_plan)
        l << QVariantMap{{"n", f.part.n}, {"name", f.name},
                         {"pages", f.part.from == f.part.to ? tr("page %1").arg(f.part.from) : tr("%1 (%n page(s))", nullptr, int(f.part.pages.size())).arg(organise::formatRanges(f.part.pages))},
                         {"note", f.conflict ? tr("exists") : QString()}};
    return l;
}
QString SplitController::info() const {
    if (m_plan.isEmpty()) return {};
    int conflicts = 0;
    for (const auto& f : m_plan) conflicts += f.conflict ? 1 : 0;
    return tr("%n file(s) will be created from %1 pages", nullptr, int(m_plan.size())).arg(m_pages) + (conflicts ? QStringLiteral(" — ") + tr("%n already exist(s)", nullptr, conflicts) : QString());
}

void SplitController::cancel() { if (m_cancel) *m_cancel = true; }

void SplitController::start(ProgressTask* task) {
    if (!canStart()) return;
    bool overwrite = false;
    int conflicts = 0;
    for (const auto& f : m_plan) conflicts += f.conflict ? 1 : 0;
    if (conflicts && m_conflict == split::Conflict::Ask && !qEnvironmentVariableIsSet("FOLIO_NO_DIALOGS")) {
        const QVariantMap res = m_win->execDialog("MessageDialog", {{"title", tr("Files already exist")}, {"text", tr("%n file(s) already exist in the output folder.", nullptr, conflicts)}, {"icon", "help"},
            {"buttons", QVariantList{QVariantMap{{"id", 1}, {"text", tr("Overwrite")}, {"role", "destructive"}},
                                     QVariantMap{{"id", 2}, {"text", tr("Keep both")}, {"role", "accept"}, {"default", true}},
                                     QVariantMap{{"id", 3}, {"text", tr("Cancel")}, {"role", "reject"}}}}});
        const int b = res.value("button").toInt();
        if (b == 1) overwrite = true;
        else if (b == 2) {
            QList<split::Part> parts;
            for (const auto& f : m_plan) parts << f.part;
            const QString base = m_srcPath.isEmpty() ? QStringLiteral("document") : QFileInfo(m_srcPath).completeBaseName();
            split::planFiles(parts, m_template, base, QDir(m_folder), split::Conflict::AutoNumber, &m_plan, &m_error);
        } else { emit finished({}, {}, true, {}); return; }
    } else if (m_conflict == split::Conflict::Overwrite) overwrite = true;
    // data for the worker
    QByteArray bytes;
    const QString path = m_srcPath;
    if (m_useDocBytes || (m_page && m_srcPath == m_page->path() && m_page->doc()->isDirty())) {
        QString err;
        bytes = (m_page ? m_page->doc() : m_doc.get())->toBytes({}, &err);
        if (bytes.isEmpty()) { m_win->error(tr("The document could not be read."), err); emit finished({}, {}, false, err); return; }
    }
    auto cancelFlag = std::make_shared<std::atomic<bool>>(false);
    m_cancel = cancelFlag;
    m_busy = true;
    emit changed();
    QDir dir(m_folder);
    settings::store().setValue("split/dir", dir.absolutePath());
    const QList<split::PlannedFile> plan = m_plan;
    const QString pw = m_doc ? m_doc->password() : QString();
    QPointer<SplitController> self(this);
    organise::runJob<split::Result>(task, cancelFlag, [=](const std::atomic<bool>& c, const organise::ProgressFn& pr) {
        QByteArray data = bytes;
        if (data.isEmpty()) { QFile f(path); if (f.open(QIODevice::ReadOnly)) data = f.readAll(); }
        split::Result r;
        if (data.isEmpty()) r.error = QObject::tr("The source file could not be read.");
        else r = split::execute(data, pw, plan, dir, overwrite, &c, pr);
        return r;
    }, [self, w = m_win](split::Result r) {
        if (r.cancelled) w->toast(QObject::tr("Split cancelled after %n file(s)", nullptr, int(r.written.size())));
        else if (!r.error.isEmpty()) w->error(QObject::tr("The split failed."), r.error);
        else w->toast(QObject::tr("Created %n file(s)", nullptr, int(r.written.size())) + (r.skipped.isEmpty() ? QString() : QObject::tr(", skipped %n existing", nullptr, int(r.skipped.size()))));
        if (!self) return;
        self->m_busy = false;
        self->replan();
        emit self->finished(r.written, r.skipped, r.cancelled, r.error);
    });
}

void showSplitWizard(MainWindow& w, DocumentPage* source) {
    SplitController c(&w, source);
    while (true) {
        const QVariantMap res = w.execDialog("organise/SplitDialog", {}, &c);
        if (!res.value("accepted").toBool()) return;
        // a dialog may also answer with settings (tests, scripted use)
        if (res.contains("mode")) c.setModeInt(res.value("mode").toInt());
        if (res.contains("everyN")) c.setEveryN(res.value("everyN").toInt());
        if (res.contains("ranges")) c.setRanges(res.value("ranges").toStringList());
        if (res.contains("template")) c.setTemplate(res.value("template").toString());
        if (res.contains("folder")) c.setFolder(res.value("folder").toString());
        if (res.contains("conflict")) c.setConflictInt(res.value("conflict").toInt());
        if (!c.canStart()) return;
        ProgressTask* t = w.beginProgress(QObject::tr("Splitting…"), {}, true);
        QEventLoop loop;
        bool ok = false, aborted = false;
        QObject::connect(&c, &SplitController::finished, &loop, [&](const QStringList&, const QStringList&, bool cancelled, const QString& err) { ok = !cancelled && err.isEmpty(); aborted = cancelled; loop.quit(); });
        c.start(t);
        if (c.busy()) loop.exec();
        w.endProgress(t);
        if (ok) return;
        Q_UNUSED(aborted)
    }
}

} // namespace folio

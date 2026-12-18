#include <QElapsedTimer>
#include <QTimer>
#include <QEventLoop>
#include "features/merge_wizard.h"
#include "features/organise_job.h"
#include "features/organise_sources.h"
#include "ui/mainwindow.h"
#include "ui/settings.h"
#include <QDir>
#include <QDirIterator>
#include <QEventLoop>
#include <QFileInfo>
#include <QThreadPool>
#include <QUrl>

namespace folio {
namespace {
QString humanSize(qint64 b) {
    if (b < 1024) return QObject::tr("%1 B").arg(b);
    if (b < 1024 * 1024) return QObject::tr("%1 KB").arg(b / 1024);
    return QObject::tr("%1 MB").arg(b / 1024.0 / 1024.0, 0, 'f', 1);
}
} // namespace

MergeController::MergeController(MainWindow* win, bool imagesOnly) : QAbstractListModel(nullptr), m_win(win), m_images(imagesOnly) {
    m_cancel = std::make_shared<std::atomic<bool>>(false);
    m_key = SourceThumbs::newGroup();
}
MergeController::~MergeController() {
    if (m_cancel) *m_cancel = true;
    SourceThumbs::dropGroup(m_key);
}

QHash<int, QByteArray> MergeController::roleNames() const {
    return {{NameRole, "name"}, {PathRole, "path"}, {PagesRole, "pages"}, {RangeRole, "range"}, {SizeRole, "size"}, {StatusRole, "status"},
            {ProblemRole, "problem"}, {ThumbRole, "thumb"}, {EditableRole, "editable"}, {NeedsPasswordRole, "needsPassword"}};
}

QString MergeController::problemText(const Row& r) const { return r.inspected ? r.info.message : tr("Reading…"); }

QVariant MergeController::data(const QModelIndex& idx, int role) const {
    if (!idx.isValid() || idx.row() >= m_rows.size()) return {};
    const Row& r = m_rows[idx.row()];
    using P = merge::SourceInfo::Problem;
    const auto& i = r.info;
    const bool okOrRange = i.problem == P::None || i.problem == P::BadRange;
    switch (role) {
    case NameRole: return QFileInfo(r.src.path).fileName();
    case PathRole: return r.src.path;
    case PagesRole:
        if (!r.inspected) return QString();
        if (!okOrRange) return QStringLiteral("–");
        return i.isImage ? tr("1 (picture)") : (i.pageCount == i.totalPages ? QString::number(i.totalPages) : tr("%1 of %2").arg(i.pageCount).arg(i.totalPages));
    case RangeRole: return r.src.range;
    case SizeRole: {
        if (!r.inspected) return QString();
        if (!okOrRange) return humanSize(i.fileSize);
        const QSizeF s = i.firstPageSize;
        return i.isImage ? tr("%1×%2 px").arg(int(s.width())).arg(int(s.height()))
                         : tr("%1 · %2×%3 mm").arg(humanSize(i.fileSize)).arg(int(s.width() * 25.4 / 72 + .5)).arg(int(s.height() * 25.4 / 72 + .5));
    }
    case StatusRole: return r.inspected ? (i.problem == P::None ? QString() : i.message) : tr("Reading…");
    case ProblemRole: return r.inspected && i.problem != P::None;
    case ThumbRole: return r.thumbKey.isEmpty() ? QString() : QStringLiteral("image://orgsrc/") + r.thumbKey;
    case EditableRole: return !(r.inspected && i.isImage) && !merge::isImagePath(r.src.path);
    case NeedsPasswordRole: return r.inspected && (i.problem == P::PasswordRequired || i.problem == P::WrongPassword);
    default: return {};
    }
}

QString MergeController::rowStatus(int row) const { return data(index(row), StatusRole).toString(); }

bool MergeController::showPictureOptions() const {
    if (m_images) return true;
    for (const Row& r : m_rows) if (r.info.isImage || merge::isImagePath(r.src.path)) return true;
    return false;
}

void MergeController::addUrls(const QList<QUrl>& urls) {
    QStringList f;
    for (const QUrl& u : urls) if (u.isLocalFile()) f << u.toLocalFile();
    addFiles(f);
}

void MergeController::addFiles(const QStringList& paths) {
    QStringList files;
    for (const QString& p : paths) {
        QFileInfo fi(p);
        if (fi.isDir()) {
            QStringList found;
            QDirIterator it(p, QDir::Files);
            while (it.hasNext()) {
                QString f = it.next();
                const bool pdf = f.endsWith(".pdf", Qt::CaseInsensitive);
                if (m_images ? merge::isImagePath(f) : (pdf || merge::isImagePath(f))) found << f;
            }
            std::sort(found.begin(), found.end(), [](const QString& a, const QString& b) { return merge::naturalLess(QFileInfo(a).fileName(), QFileInfo(b).fileName()); });
            files << found;
        } else files << p;
    }
    for (const QString& f : files) {
        const bool pdf = f.endsWith(".pdf", Qt::CaseInsensitive);
        if (m_images ? !merge::isImagePath(f) : !(pdf || merge::isImagePath(f))) continue;
        addPath(f);
    }
    if (!files.isEmpty()) settings::store().setValue("merge/dir", QFileInfo(files.first()).absolutePath());
}

void MergeController::addPath(const QString& path) {
    Row r;
    r.id = m_nextId++;
    r.src.path = QFileInfo(path).absoluteFilePath();
    r.src.modified = QFileInfo(path).lastModified().toMSecsSinceEpoch();
    beginInsertRows({}, int(m_rows.size()), int(m_rows.size()));
    m_rows.push_back(r);
    endInsertRows();
    inspectRow(r.id);
    emit changed();
}

int MergeController::indexOfId(int id) const {
    for (int i = 0; i < m_rows.size(); ++i) if (m_rows[i].id == id) return i;
    return -1;
}

void MergeController::inspectRow(int id) {
    const int ix = indexOfId(id);
    if (ix < 0) return;
    m_rows[ix].inspected = false;
    emit dataChanged(index(ix), index(ix));
    merge::Source src = m_rows[ix].src;
    QPointer<MergeController> self(this);
    QThreadPool::globalInstance()->start([self, src, id] {
        merge::SourceInfo info = merge::inspect(src, 104);
        if (!self) return;
        QMetaObject::invokeMethod(self.data(), [self, id, info] {
            if (!self) return;
            const int i = self->indexOfId(id);
            if (i < 0) return;
            Row& r = self->m_rows[i];
            r.info = info;
            r.inspected = true;
            if (!info.thumbnail.isNull()) {
                if (!r.thumbKey.isEmpty()) SourceThumbs::remove(r.thumbKey);
                r.thumbKey = SourceThumbs::put(self->m_key, info.thumbnail);
            }
            emit self->dataChanged(self->index(i), self->index(i));
            emit self->changed();
        }, Qt::QueuedConnection);
    });
}

void MergeController::waitForInspection() {
    QElapsedTimer t; t.start();
    auto pending = [this] { for (const Row& r : m_rows) if (!r.inspected) return true; return false; };
    while (pending() && t.elapsed() < 15000) {
        QEventLoop l;
        QTimer::singleShot(20, &l, &QEventLoop::quit);
        l.exec();
    }
}

bool MergeController::ready() const {
    if (m_rows.isEmpty()) return false;
    for (const Row& r : m_rows) if (!r.inspected || r.info.problem != merge::SourceInfo::Problem::None) return false;
    return totalPages() > 0;
}
int MergeController::totalPages() const { int n = 0; for (const Row& r : m_rows) n += r.info.pageCount; return n; }
int MergeController::problemRows() const { int n = 0; for (const Row& r : m_rows) if (r.inspected && r.info.problem != merge::SourceInfo::Problem::None) ++n; return n; }

QString MergeController::summary() const {
    if (m_rows.isEmpty()) return tr("No files yet. Add files, drop them here, or add a folder.");
    QString s = tr("%n file(s), %1 page(s) in the result", nullptr, int(m_rows.size())).arg(totalPages());
    if (const int bad = problemRows()) s += QStringLiteral(" — ") + tr("%n file(s) need attention (see Status)", nullptr, bad);
    return s;
}

void MergeController::askPassword(int row) {
    if (row < 0 || row >= m_rows.size()) return;
    bool ok = false;
    const QString pw = m_win->inputText(tr("Password required"), tr("Enter the password for %1").arg(QFileInfo(m_rows[row].src.path).fileName()), {}, true, &ok);
    if (ok) setRowPassword(row, pw);
}
QStringList MergeController::pickFiles(const QString& title, const QString& filter) { return m_win->openFileNames(title, filter, settings::store().value("merge/dir").toString()); }
QString MergeController::pickFolder(const QString& title) { return m_win->directoryName(title, settings::store().value("merge/dir").toString()); }
void MergeController::setRowRange(int row, const QString& range) {
    if (row < 0 || row >= m_rows.size()) return;
    m_rows[row].src.range = range.trimmed();
    inspectRow(m_rows[row].id);
}
void MergeController::setRowPassword(int row, const QString& pw) {
    if (row < 0 || row >= m_rows.size()) return;
    m_rows[row].src.password = pw;
    inspectRow(m_rows[row].id);
}
void MergeController::moveRow(int from, int to) {
    const int n = int(m_rows.size());
    if (from == to || from < 0 || to < 0 || from >= n || to >= n) return;
    beginMoveRows({}, from, from, {}, to > from ? to + 1 : to);
    m_rows.move(from, to);
    endMoveRows();
    emit changed();
}
void MergeController::removeRow(int row) {
    if (row < 0 || row >= m_rows.size()) return;
    beginRemoveRows({}, row, row);
    if (!m_rows[row].thumbKey.isEmpty()) SourceThumbs::remove(m_rows[row].thumbKey);
    m_rows.remove(row);
    endRemoveRows();
    emit changed();
}
void MergeController::sortRows(bool byDate) {
    beginResetModel();
    std::stable_sort(m_rows.begin(), m_rows.end(), [&](const Row& a, const Row& b) {
        if (byDate && a.src.modified != b.src.modified) return a.src.modified < b.src.modified;
        return merge::naturalLess(QFileInfo(a.src.path).fileName(), QFileInfo(b.src.path).fileName());
    });
    endResetModel();
    emit changed();
}

merge::Options MergeController::options() const {
    merge::Options o;
    o.bookmarks = m_bookmarks;
    o.keepFormFields = m_forms;
    o.unifyPageSize = m_unify;
    o.image.pageSize = merge::PageSize(m_pageSize);
    o.image.orientation = merge::Orientation(m_orient);
    o.image.fit = merge::Fit(m_fit);
    o.image.margin = merge::marginPreset(m_margin);
    return o;
}
void MergeController::setOptions(bool b, bool f, bool u) { m_bookmarks = b; m_forms = f; m_unify = u; emit changed(); }
void MergeController::setImageOptions(const merge::ImagePageOptions& o) {
    m_pageSize = int(o.pageSize); m_orient = int(o.orientation); m_fit = int(o.fit);
    m_margin = 2;
    for (int i = 0; i < 4; ++i) if (std::abs(merge::marginPreset(i) - o.margin) < 0.5) m_margin = i;
    emit changed();
}

void MergeController::cancel() { if (m_cancel) *m_cancel = true; }

void MergeController::start(const QString& savePath, ProgressTask* task) {
    if (!ready() || m_busy) return;
    QList<merge::Source> sources;
    for (const Row& r : m_rows) sources << r.src;
    const merge::Options opts = options();
    auto cancelFlag = std::make_shared<std::atomic<bool>>(false);
    m_cancel = cancelFlag;
    m_busy = true;
    emit changed();
    QPointer<MergeController> self(this);
    organise::runJob<merge::Result>(task, cancelFlag, [sources, opts](const std::atomic<bool>& c, const organise::ProgressFn& pr) {
        return merge::mergeSources(sources, opts, &c, pr);
    }, [self, savePath, cancelFlag](merge::Result r) {
        if (!self) return;
        self->m_busy = false;
        emit self->changed();
        MainWindow* w = self->m_win;
        if (r.cancelled || (*cancelFlag && !r.ok())) { w->toast(tr("Merge cancelled")); emit self->merged(false, {}); return; }
        if (!r.ok()) { w->error(tr("The files could not be merged."), r.error); emit self->merged(false, {}); return; }
        if (savePath.isEmpty()) {
            QString err;
            PdfDoc* d = PdfDoc::openData(r.bytes, {}, &err);
            if (!d) { w->error(tr("The merged file could not be opened."), err); emit self->merged(false, {}); return; }
            d->edit(tr("Merge"), [] {});            // new, unsaved document: closing asks to save
            w->addDocument(d);
            w->toast(tr("Merged into a new document (%n page(s))", nullptr, r.pages));
            emit self->merged(true, {});
        } else {
            QFile f(savePath);
            if (!f.open(QIODevice::WriteOnly) || f.write(r.bytes) != r.bytes.size()) { w->error(tr("The file could not be written."), f.errorString()); emit self->merged(false, {}); return; }
            f.close();
            settings::addRecent(savePath);
            w->toast(tr("Saved %1 (%n page(s))", nullptr, r.pages).arg(QFileInfo(savePath).fileName()));
            emit self->merged(true, savePath);
        }
    });
}

namespace {
void runWizard(MainWindow& w, bool images, const QStringList& files) {
    MergeController c(&w, images);
    c.addFiles(files);
    while (true) {
        const QVariantMap res = w.execDialog("organise/MergeDialog", {{"imagesOnly", images}}, &c);
        if (!res.value("accepted").toBool()) return;
        QString savePath;
        if (res.value("action").toString() == "save") {
            const QString dir = c.count() ? QFileInfo(c.rowPath(0)).absolutePath() : QString();
            savePath = w.saveFileName(QObject::tr("Save the merged PDF"), QDir(dir).filePath(images ? QObject::tr("images.pdf") : QObject::tr("merged.pdf")), QObject::tr("PDF documents (*.pdf)"));
            if (savePath.isEmpty()) continue;
            if (!savePath.endsWith(".pdf", Qt::CaseInsensitive)) savePath += ".pdf";
        }
        c.waitForInspection();                   // the dialog may close before the background probes finish
        if (!c.ready()) continue;
        ProgressTask* t = w.beginProgress(images ? QObject::tr("Creating the PDF…") : QObject::tr("Merging…"), {}, true);
        QEventLoop loop;
        bool ok = false;
        QObject::connect(&c, &MergeController::merged, &loop, [&](bool good, const QString&) { ok = good; loop.quit(); });
        c.start(savePath, t);
        if (c.busy()) loop.exec();
        w.endProgress(t);
        if (ok) return;
    }
}
} // namespace

void showMergeWizard(MainWindow& w, const QStringList& files) { runWizard(w, false, files); }
void showImagesToPdf(MainWindow& w, const QStringList& files) { runWizard(w, true, files); }

} // namespace folio

#include "features/merge_wizard.h"
#include "features/organise_dialogs.h"
#include "features/organise_tools.h"
#include "ui/mainwindow.h"
#include "ui/settings.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDirIterator>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QProgressBar>
#include <QPushButton>
#include <QThreadPool>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QFormLayout>

namespace folio {
namespace {
constexpr int kIdRole = Qt::UserRole + 1;

class DropTree : public QTreeWidget {
public:
    std::function<void(const QStringList&)> onFiles;
    using QTreeWidget::QTreeWidget;
protected:
    void dragEnterEvent(QDragEnterEvent* e) override { if (e->mimeData()->hasUrls()) e->acceptProposedAction(); else QTreeWidget::dragEnterEvent(e); }
    void dragMoveEvent(QDragMoveEvent* e) override { if (e->mimeData()->hasUrls()) e->acceptProposedAction(); else QTreeWidget::dragMoveEvent(e); }
    void dropEvent(QDropEvent* e) override {
        if (e->mimeData()->hasUrls()) {
            QStringList f;
            for (const QUrl& u : e->mimeData()->urls()) if (u.isLocalFile()) f << u.toLocalFile();
            e->acceptProposedAction();
            if (onFiles) onFiles(f);
        } else QTreeWidget::dropEvent(e);
    }
};

QString humanSize(qint64 b) {
    if (b < 1024) return QObject::tr("%1 B").arg(b);
    if (b < 1024 * 1024) return QObject::tr("%1 KB").arg(b / 1024);
    return QObject::tr("%1 MB").arg(b / 1024.0 / 1024.0, 0, 'f', 1);
}
} // namespace

MergeWizard::MergeWizard(MainWindow* win, bool imagesOnly) : QDialog(win), m_win(win), m_images(imagesOnly) {
    setObjectName(imagesOnly ? "images-wizard" : "merge-wizard");
    setWindowTitle(imagesOnly ? tr("Images to PDF") : tr("Merge PDFs"));
    setAcceptDrops(true);
    resize(860, 560);
    m_cancel = std::make_shared<std::atomic<bool>>(false);
    auto* root = new QVBoxLayout(this);
    root->addWidget(new QLabel(imagesOnly ? tr("Add pictures (JPG, PNG, WebP, TIFF), put them in order, and choose how they fit on the pages.")
                                          : tr("Add PDF files (and pictures), drag them into the order you want, and give each a page range such as 1-3,7,10-.")));
    auto* mid = new QHBoxLayout;
    root->addLayout(mid, 1);
    auto* tree = new DropTree;
    m_tree = tree;
    m_tree->setObjectName("merge-list");
    m_tree->setColumnCount(5);
    m_tree->setHeaderLabels({tr("File"), tr("Pages"), tr("Range"), tr("Size"), tr("Status")});
    m_tree->setRootIsDecorated(false);
    m_tree->setIconSize(QSize(40, 52));
    m_tree->setUniformRowHeights(true);
    m_tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_tree->setDragDropMode(QAbstractItemView::InternalMove);
    m_tree->setDefaultDropAction(Qt::MoveAction);
    m_tree->setAcceptDrops(true);
    m_tree->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    m_tree->header()->setSectionResizeMode(ColName, QHeaderView::Stretch);
    m_tree->setAccessibleName(tr("Files to merge"));
    tree->onFiles = [this](const QStringList& f) { addFiles(f); };
    mid->addWidget(m_tree, 1);
    auto* side = new QVBoxLayout;
    mid->addLayout(side);
    m_add = new QPushButton(tr("Add files…"));
    m_addFolder = new QPushButton(tr("Add folder…"));
    m_remove = new QPushButton(tr("Remove"));
    m_up = new QPushButton(tr("Move up"));
    m_down = new QPushButton(tr("Move down"));
    m_sortName = new QPushButton(tr("Sort by name"));
    m_sortDate = new QPushButton(tr("Sort by date"));
    m_pw = new QPushButton(tr("Password…"));
    for (auto* b : {m_add, m_addFolder, m_remove, m_up, m_down, m_sortName, m_sortDate, m_pw}) side->addWidget(b);
    side->addStretch();
    m_add->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_O));
    m_remove->setShortcut(QKeySequence::Delete);
    m_add->setToolTip(tr("Add files (Ctrl+O)"));
    m_remove->setToolTip(tr("Remove the selected files (Del)"));
    if (imagesOnly) { m_addFolder->setToolTip(tr("Add every picture of a folder")); }

    auto* opts = new QHBoxLayout;
    root->addLayout(opts);
    auto* pdfBox = new QGroupBox(tr("Options"));
    auto* pl = new QVBoxLayout(pdfBox);
    m_bookmarks = new QCheckBox(tr("Add a bookmark for each file"));
    m_bookmarks->setChecked(true);
    m_forms = new QCheckBox(tr("Keep form fields (rename duplicates)"));
    m_forms->setChecked(true);
    m_unify = new QCheckBox(tr("Make all pages the size of the first page"));
    pl->addWidget(m_bookmarks); pl->addWidget(m_forms); pl->addWidget(m_unify);
    if (imagesOnly) pdfBox->hide();
    opts->addWidget(pdfBox);
    m_imgBox = new QGroupBox(tr("Pictures"));
    auto* fl = new QFormLayout(m_imgBox);
    m_pageSize = new QComboBox;
    m_pageSize->addItem(QStringLiteral("A4"), int(merge::PageSize::A4));
    m_pageSize->addItem(tr("Letter"), int(merge::PageSize::Letter));
    m_pageSize->addItem(QStringLiteral("A3"), int(merge::PageSize::A3));
    m_pageSize->addItem(QStringLiteral("A5"), int(merge::PageSize::A5));
    m_pageSize->addItem(tr("Legal"), int(merge::PageSize::Legal));
    m_pageSize->addItem(tr("Same as the picture"), int(merge::PageSize::Image));
    m_orient = new QComboBox;
    m_orient->addItem(tr("Automatic"), int(merge::Orientation::Auto));
    m_orient->addItem(tr("Portrait"), int(merge::Orientation::Portrait));
    m_orient->addItem(tr("Landscape"), int(merge::Orientation::Landscape));
    m_fit = new QComboBox;
    m_fit->addItem(tr("Fit the whole picture"), int(merge::Fit::Fit));
    m_fit->addItem(tr("Fill the page (crop)"), int(merge::Fit::Fill));
    m_fit->addItem(tr("Original size"), int(merge::Fit::Original));
    m_margin = new QComboBox;
    m_margin->addItem(tr("No margin"), 0);
    m_margin->addItem(tr("Small margin"), 1);
    m_margin->addItem(tr("Normal margin"), 2);
    m_margin->addItem(tr("Large margin"), 3);
    m_margin->setCurrentIndex(2);
    fl->addRow(tr("Page size"), m_pageSize);
    fl->addRow(tr("Orientation"), m_orient);
    fl->addRow(tr("Placement"), m_fit);
    fl->addRow(tr("Margins"), m_margin);
    opts->addWidget(m_imgBox, 1);
    m_imgBox->setVisible(imagesOnly);

    m_summary = new QLabel;
    m_summary->setObjectName("merge-summary");
    root->addWidget(m_summary);
    m_progress = new QProgressBar;
    m_progress->setObjectName("merge-progress");
    m_progress->hide();
    root->addWidget(m_progress);
    auto* bb = new QDialogButtonBox;
    m_open = bb->addButton(imagesOnly ? tr("Create && open") : tr("Merge && open"), QDialogButtonBox::AcceptRole);
    m_save = bb->addButton(imagesOnly ? tr("Create && save as…") : tr("Merge && save as…"), QDialogButtonBox::ActionRole);
    auto* close = bb->addButton(QDialogButtonBox::Close);
    root->addWidget(bb);
    m_cancel = std::make_shared<std::atomic<bool>>(false);
    connect(close, &QPushButton::clicked, this, &QDialog::reject);
    m_open->setDefault(true);
    m_open->setObjectName("merge-open");
    m_save->setObjectName("merge-save");

    connect(m_add, &QPushButton::clicked, this, [this] {
        const QString filter = m_images ? tr("Pictures (*.jpg *.jpeg *.png *.webp *.tif *.tiff)")
                                        : tr("PDF documents and pictures (*.pdf *.jpg *.jpeg *.png *.webp *.tif *.tiff);;PDF documents (*.pdf);;All files (*)");
        addFiles(QFileDialog::getOpenFileNames(this, m_images ? tr("Add pictures") : tr("Add files"), settings::store().value("merge/dir").toString(), filter));
    });
    connect(m_addFolder, &QPushButton::clicked, this, [this] {
        QString d = QFileDialog::getExistingDirectory(this, tr("Add folder"), settings::store().value("merge/dir").toString());
        if (!d.isEmpty()) addFiles({d});
    });
    connect(m_remove, &QPushButton::clicked, this, [this] {
        for (auto* it : m_tree->selectedItems()) { m_rows.remove(it->data(0, kIdRole).toInt()); delete it; }
        refresh();
    });
    connect(m_up, &QPushButton::clicked, this, [this] {
        auto sel = m_tree->selectedItems();
        if (sel.size() != 1) return;
        int r = m_tree->indexOfTopLevelItem(sel[0]);
        if (r > 0) moveRow(r, r - 1);
    });
    connect(m_down, &QPushButton::clicked, this, [this] {
        auto sel = m_tree->selectedItems();
        if (sel.size() != 1) return;
        int r = m_tree->indexOfTopLevelItem(sel[0]);
        if (r + 1 < m_tree->topLevelItemCount()) moveRow(r, r + 1);
    });
    connect(m_sortName, &QPushButton::clicked, this, [this] { sortRows(false); });
    connect(m_sortDate, &QPushButton::clicked, this, [this] { sortRows(true); });
    connect(m_pw, &QPushButton::clicked, this, [this] { auto s = m_tree->selectedItems(); if (!s.isEmpty()) askPassword(s[0]); });
    connect(m_tree, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem* it, int col) {
        if (col != ColRange) return;
        if (Row* r = rowOf(it)) {
            r->src.range = it->text(ColRange).trimmed();
            inspectRow(r->id);
        }
    });
    connect(m_tree, &QTreeWidget::itemSelectionChanged, this, [this] { refresh(); });
    connect(m_tree->model(), &QAbstractItemModel::rowsMoved, this, [this] { refresh(); });
    connect(m_open, &QPushButton::clicked, this, [this] { start({}); });
    connect(m_save, &QPushButton::clicked, this, [this] {
        QString dir = m_tree->topLevelItemCount() ? QFileInfo(rowPath(0)).absolutePath() : QString();
        QString p = QFileDialog::getSaveFileName(this, tr("Save the merged PDF"), QDir(dir).filePath(m_images ? tr("images.pdf") : tr("merged.pdf")), tr("PDF documents (*.pdf)"));
        if (p.isEmpty()) return;
        if (!p.endsWith(".pdf", Qt::CaseInsensitive)) p += ".pdf";
        start(p);
    });
    refresh();
}

MergeWizard::~MergeWizard() { if (m_cancel) *m_cancel = true; }

QTreeWidgetItem* MergeWizard::itemOf(int row) const { return m_tree->topLevelItem(row); }
MergeWizard::Row* MergeWizard::rowOf(QTreeWidgetItem* it) {
    auto f = m_rows.find(it->data(0, kIdRole).toInt());
    return f == m_rows.end() ? nullptr : &f.value();
}
int MergeWizard::rowCount() const { return m_tree->topLevelItemCount(); }
QString MergeWizard::rowPath(int row) const { return m_rows.value(itemOf(row)->data(0, kIdRole).toInt()).src.path; }
QString MergeWizard::rowStatus(int row) const { return itemOf(row)->text(ColStatus); }

void MergeWizard::addFiles(const QStringList& paths) {
    QStringList files;
    for (const QString& p : paths) {
        QFileInfo fi(p);
        if (fi.isDir()) {
            QStringList found;
            QDirIterator it(p, QDir::Files);
            while (it.hasNext()) {
                QString f = it.next();
                bool pdf = f.endsWith(".pdf", Qt::CaseInsensitive);
                if (m_images ? merge::isImagePath(f) : (pdf || merge::isImagePath(f))) found << f;
            }
            std::sort(found.begin(), found.end(), [](const QString& a, const QString& b) { return merge::naturalLess(QFileInfo(a).fileName(), QFileInfo(b).fileName()); });
            files << found;
        } else files << p;
    }
    for (const QString& f : files) {
        bool pdf = f.endsWith(".pdf", Qt::CaseInsensitive);
        if (m_images ? !merge::isImagePath(f) : !(pdf || merge::isImagePath(f))) continue;
        addPath(f);
    }
    if (!files.isEmpty()) settings::store().setValue("merge/dir", QFileInfo(files.first()).absolutePath());
}

void MergeWizard::addPath(const QString& path) {
    Row r;
    r.id = m_nextId++;
    r.src.path = QFileInfo(path).absoluteFilePath();
    r.src.modified = QFileInfo(path).lastModified().toMSecsSinceEpoch();
    auto* it = new QTreeWidgetItem(m_tree);
    it->setData(0, kIdRole, r.id);
    it->setText(ColName, QFileInfo(path).fileName());
    it->setToolTip(ColName, r.src.path);
    it->setText(ColStatus, tr("Reading…"));
    it->setFlags((it->flags() | Qt::ItemIsEditable | Qt::ItemIsDragEnabled) & ~Qt::ItemIsDropEnabled);
    m_rows.insert(r.id, r);
    inspectRow(r.id);
    refresh();
}

void MergeWizard::inspectRow(int id) {
    auto f = m_rows.find(id);
    if (f == m_rows.end()) return;
    f->inspected = false;
    merge::Source src = f->src;
    QPointer<MergeWizard> self(this);
    QThreadPool::globalInstance()->start([self, src, id] {
        merge::SourceInfo info = merge::inspect(src, 104);
        if (!self) return;
        QMetaObject::invokeMethod(self.data(), [self, id, info] {
            if (!self) return;
            auto f = self->m_rows.find(id);
            if (f == self->m_rows.end()) return;
            f->info = info;
            f->inspected = true;
            for (int i = 0; i < self->m_tree->topLevelItemCount(); ++i) {
                auto* it = self->m_tree->topLevelItem(i);
                if (it->data(0, kIdRole).toInt() == id) { self->updateRow(it); break; }
            }
            self->refresh();
        }, Qt::QueuedConnection);
    });
}

void MergeWizard::updateRow(QTreeWidgetItem* it) {
    Row* r = rowOf(it);
    if (!r) return;
    QSignalBlocker b(m_tree);
    using P = merge::SourceInfo::Problem;
    const auto& i = r->info;
    if (!i.thumbnail.isNull()) it->setIcon(ColName, QIcon(QPixmap::fromImage(i.thumbnail)));
    if (i.problem == P::None || i.problem == P::BadRange) {
        it->setText(ColPages, i.isImage ? tr("1 (picture)") : (i.pageCount == i.totalPages ? QString::number(i.totalPages) : tr("%1 of %2").arg(i.pageCount).arg(i.totalPages)));
        QSizeF s = i.firstPageSize;
        it->setText(ColSize, i.isImage ? tr("%1×%2 px").arg(int(s.width())).arg(int(s.height())) : tr("%1 · %2×%3 mm").arg(humanSize(i.fileSize)).arg(int(s.width() * 25.4 / 72 + .5)).arg(int(s.height() * 25.4 / 72 + .5)));
    } else {
        it->setText(ColPages, QStringLiteral("–"));
        it->setText(ColSize, humanSize(i.fileSize));
    }
    if (!i.isImage) it->setFlags(it->flags() | Qt::ItemIsEditable); else it->setFlags(it->flags() & ~Qt::ItemIsEditable);
    it->setText(ColStatus, i.problem == P::None ? QString() : i.message);
    const bool bad = i.problem != P::None;
    it->setIcon(ColStatus, bad ? QIcon::fromTheme("dialog-warning") : QIcon());
    it->setForeground(ColStatus, bad ? palette().brush(QPalette::Link) : palette().brush(QPalette::Text));
}

bool MergeWizard::ready() const {
    if (m_tree->topLevelItemCount() == 0) return false;
    for (const Row& r : m_rows) {
        if (!r.inspected || r.info.problem != merge::SourceInfo::Problem::None) return false;
    }
    return totalPages() > 0;
}
int MergeWizard::totalPages() const { int n = 0; for (const Row& r : m_rows) n += r.info.pageCount; return n; }
int MergeWizard::problemRows() const { int n = 0; for (const Row& r : m_rows) if (r.inspected && r.info.problem != merge::SourceInfo::Problem::None) ++n; return n; }

void MergeWizard::refresh() {
    int rows = m_tree->topLevelItemCount();
    bool anyImage = false;
    for (const Row& r : m_rows) anyImage |= r.info.isImage || merge::isImagePath(r.src.path);
    m_imgBox->setVisible(m_images || anyImage);
    int bad = problemRows();
    QString s = tr("%n file(s), %1 page(s) in the result", nullptr, rows).arg(totalPages());
    if (bad) s += QStringLiteral(" — ") + tr("%n file(s) need attention (see Status)", nullptr, bad);
    m_summary->setText(rows ? s : tr("No files yet. Add files, drop them here, or add a folder."));
    const bool ok = ready() && !m_busy;
    m_open->setEnabled(ok);
    m_save->setEnabled(ok);
    auto sel = m_tree->selectedItems();
    m_remove->setEnabled(!sel.isEmpty() && !m_busy);
    m_up->setEnabled(sel.size() == 1 && m_tree->indexOfTopLevelItem(sel[0]) > 0 && !m_busy);
    m_down->setEnabled(sel.size() == 1 && m_tree->indexOfTopLevelItem(sel[0]) + 1 < rows && !m_busy);
    m_sortName->setEnabled(rows > 1 && !m_busy);
    m_sortDate->setEnabled(rows > 1 && !m_busy);
    bool needPw = false;
    if (!sel.isEmpty()) if (Row* r = rowOf(sel[0])) needPw = r->info.problem == merge::SourceInfo::Problem::PasswordRequired || r->info.problem == merge::SourceInfo::Problem::WrongPassword;
    m_pw->setEnabled(needPw && !m_busy);
}

void MergeWizard::askPassword(QTreeWidgetItem* it) {
    Row* r = rowOf(it);
    if (!r) return;
    bool ok = false;
    QString pw = QInputDialog::getText(this, tr("Password required"), tr("Enter the password for %1").arg(QFileInfo(r->src.path).fileName()), QLineEdit::Password, {}, &ok);
    if (!ok) return;
    r->src.password = pw;
    it->setText(ColStatus, tr("Reading…"));
    inspectRow(r->id);
}

void MergeWizard::setRowRange(int row, const QString& range) { if (auto* it = itemOf(row)) it->setText(ColRange, range); }
void MergeWizard::setRowPassword(int row, const QString& pw) {
    if (auto* it = itemOf(row)) if (Row* r = rowOf(it)) { r->src.password = pw; inspectRow(r->id); }
}
void MergeWizard::moveRow(int from, int to) {
    if (from == to || from < 0 || to < 0 || from >= rowCount() || to >= rowCount()) return;
    auto* it = m_tree->takeTopLevelItem(from);
    m_tree->insertTopLevelItem(to, it);
    m_tree->setCurrentItem(it);
    refresh();
}
void MergeWizard::removeRow(int row) {
    if (auto* it = m_tree->takeTopLevelItem(row)) { m_rows.remove(it->data(0, kIdRole).toInt()); delete it; refresh(); }
}
void MergeWizard::sortRows(bool byDate) {
    QList<merge::Source> list;
    QHash<QString, QList<QTreeWidgetItem*>> byPath;
    QList<QTreeWidgetItem*> items;
    while (m_tree->topLevelItemCount()) items << m_tree->takeTopLevelItem(0);
    // stable sort of the items by (name | date)
    std::stable_sort(items.begin(), items.end(), [&](QTreeWidgetItem* a, QTreeWidgetItem* b) {
        const Row& ra = m_rows[a->data(0, kIdRole).toInt()];
        const Row& rb = m_rows[b->data(0, kIdRole).toInt()];
        if (byDate && ra.src.modified != rb.src.modified) return ra.src.modified < rb.src.modified;
        return merge::naturalLess(QFileInfo(ra.src.path).fileName(), QFileInfo(rb.src.path).fileName());
    });
    for (auto* it : items) m_tree->addTopLevelItem(it);
    refresh();
}

merge::Options MergeWizard::options() const {
    merge::Options o;
    o.bookmarks = m_bookmarks->isChecked();
    o.keepFormFields = m_forms->isChecked();
    o.unifyPageSize = m_unify->isChecked();
    o.image.pageSize = merge::PageSize(m_pageSize->currentData().toInt());
    o.image.orientation = merge::Orientation(m_orient->currentData().toInt());
    o.image.fit = merge::Fit(m_fit->currentData().toInt());
    o.image.margin = merge::marginPreset(m_margin->currentData().toInt());
    return o;
}
void MergeWizard::setOptions(bool bookmarks, bool keepForms, bool unify) {
    m_bookmarks->setChecked(bookmarks); m_forms->setChecked(keepForms); m_unify->setChecked(unify);
}
void MergeWizard::setImageOptions(const merge::ImagePageOptions& o) {
    m_pageSize->setCurrentIndex(m_pageSize->findData(int(o.pageSize)));
    m_orient->setCurrentIndex(m_orient->findData(int(o.orientation)));
    m_fit->setCurrentIndex(m_fit->findData(int(o.fit)));
    int mi = 2;
    for (int i = 0; i < 4; ++i) if (std::abs(merge::marginPreset(i) - o.margin) < 0.5) mi = i;
    m_margin->setCurrentIndex(m_margin->findData(mi));
}

void MergeWizard::setBusy(bool b) {
    m_busy = b;
    m_progress->setVisible(b);
    m_tree->setEnabled(!b);
    for (auto* w : {m_add, m_addFolder}) w->setEnabled(!b);
    refresh();
    m_open->setText(b ? tr("Working…") : (m_images ? tr("Create && open") : tr("Merge && open")));
}

void MergeWizard::cancel() { if (m_cancel) *m_cancel = true; }
void MergeWizard::reject() {
    if (m_busy) { cancel(); return; }       // Esc / Close while working = cancel the job first
    QDialog::reject();
}

void MergeWizard::start(const QString& savePath) {
    if (!ready() || m_busy) return;
    QList<merge::Source> sources;
    for (int i = 0; i < m_tree->topLevelItemCount(); ++i) sources << m_rows.value(m_tree->topLevelItem(i)->data(0, kIdRole).toInt()).src;
    const merge::Options opts = options();
    auto cancelFlag = std::make_shared<std::atomic<bool>>(false);
    m_cancel = cancelFlag;
    setBusy(true);
    m_progress->setRange(0, int(sources.size()));
    m_progress->setValue(0);
    auto* cancelBtn = m_open;       // the primary button becomes inert while busy; Close/Esc cancels
    Q_UNUSED(cancelBtn)
    QPointer<MergeWizard> self(this);
    QThreadPool::globalInstance()->start([=] {
        merge::Result r = merge::mergeSources(sources, opts, cancelFlag.get(), [self](int d, int) {
            if (self) QMetaObject::invokeMethod(self.data(), [self, d] { if (self) self->m_progress->setValue(d); }, Qt::QueuedConnection);
        });
        if (!self) return;
        QMetaObject::invokeMethod(self.data(), [self, r, savePath] {
            if (!self) return;
            self->setBusy(false);
            MainWindow* w = self->m_win;
            if (r.cancelled) { w->toast(tr("Merge cancelled")); emit self->merged(false, {}); return; }
            if (!r.ok()) { w->error(tr("The files could not be merged."), r.error); emit self->merged(false, {}); return; }
            if (savePath.isEmpty()) {
                QString err;
                PdfDoc* d = PdfDoc::openData(r.bytes, {}, &err);
                if (!d) { w->error(tr("The merged file could not be opened."), err); emit self->merged(false, {}); return; }
                d->edit(tr("Merge"), [] {});            // new, unsaved document: closing asks to save
                w->addDocument(d);
                w->toast(tr("Merged into a new document (%n page(s))", nullptr, r.pages));
                emit self->merged(true, {});
                self->accept();
            } else {
                QFile f(savePath);
                if (!f.open(QIODevice::WriteOnly) || f.write(r.bytes) != r.bytes.size()) { w->error(tr("The file could not be written."), f.errorString()); emit self->merged(false, {}); return; }
                f.close();
                settings::addRecent(savePath);
                w->toast(tr("Saved %1 (%n page(s))", nullptr, r.pages).arg(QFileInfo(savePath).fileName()));
                emit self->merged(true, savePath);
                self->accept();
            }
        }, Qt::QueuedConnection);
    });
}

void MergeWizard::dragEnterEvent(QDragEnterEvent* e) { if (e->mimeData()->hasUrls()) e->acceptProposedAction(); }
void MergeWizard::dropEvent(QDropEvent* e) {
    QStringList f;
    for (const QUrl& u : e->mimeData()->urls()) if (u.isLocalFile()) f << u.toLocalFile();
    e->acceptProposedAction();
    addFiles(f);
}

void showMergeWizard(MainWindow& w, const QStringList& files) {
    auto* d = new MergeWizard(&w, false);
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->addFiles(files);
    d->open();
}
void showImagesToPdf(MainWindow& w, const QStringList& files) {
    auto* d = new MergeWizard(&w, true);
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->addFiles(files);
    d->open();
}

} // namespace folio

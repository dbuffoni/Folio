#include "features/split_wizard.h"
#include "core/organise_ops.h"
#include "features/organise_dialogs.h"
#include "features/organise_tools.h"
#include "ui/mainwindow.h"
#include "ui/settings.h"
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QThreadPool>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace folio {

SplitWizard::SplitWizard(MainWindow* win, DocumentPage* source) : QDialog(win), m_win(win), m_page(source) {
    setObjectName("split-wizard");
    setWindowTitle(tr("Split PDF"));
    resize(820, 600);
    m_cancel = std::make_shared<std::atomic<bool>>(false);
    auto* root = new QVBoxLayout(this);
    auto* top = new QFormLayout;
    root->addLayout(top);
    m_file = new FilePicker(tr("Choose the PDF to split"), tr("PDF documents (*.pdf)"));
    m_file->setObjectName("split-source");
    top->addRow(tr("File"), m_file);

    auto* modes = new QGroupBox(tr("Split"));
    auto* ml = new QVBoxLayout(modes);
    m_modeRanges = new QRadioButton(tr("By page ranges (one file per row)"));
    m_modeEvery = new QRadioButton(tr("Every N pages"));
    m_modeSingle = new QRadioButton(tr("Each page as a file"));
    m_modeEvery->setChecked(true);
    ml->addWidget(m_modeRanges);
    m_ranges = new QTreeWidget;
    m_ranges->setObjectName("split-ranges");
    m_ranges->setHeaderLabels({tr("Pages (e.g. 1-3,7)")});
    m_ranges->setRootIsDecorated(false);
    m_ranges->setMaximumHeight(120);
    m_ranges->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed | QAbstractItemView::AnyKeyPressed);
    ml->addWidget(m_ranges);
    auto* rb = new QHBoxLayout;
    m_addRange = new QPushButton(tr("Add range"));
    m_delRange = new QPushButton(tr("Remove range"));
    rb->addWidget(m_addRange); rb->addWidget(m_delRange); rb->addStretch();
    ml->addLayout(rb);
    auto* eh = new QHBoxLayout;
    eh->addWidget(m_modeEvery);
    m_every = new QSpinBox; m_every->setRange(1, 100000); m_every->setValue(1); m_every->setSuffix(tr(" page(s) per file"));
    eh->addWidget(m_every); eh->addStretch();
    ml->addLayout(eh);
    ml->addWidget(m_modeSingle);
    root->addWidget(modes);

    auto* out = new QFormLayout;
    root->addLayout(out);
    m_template = new QLineEdit(QString::fromLatin1(split::kDefaultTemplate));
    m_template->setObjectName("split-template");
    m_template->setToolTip(tr("Tokens: {name} source name, {n} file number, {from} first page, {to} last page"));
    out->addRow(tr("File names"), m_template);
    m_folder = new FilePicker(tr("Choose the output folder"), {});
    // folder picker: reuse the line edit, browse for a directory instead
    out->addRow(tr("Output folder"), m_folder);
    m_conflict = new QComboBox;
    m_conflict->addItem(tr("Ask me"), int(split::Conflict::Ask));
    m_conflict->addItem(tr("Overwrite"), int(split::Conflict::Overwrite));
    m_conflict->addItem(tr("Number the new file: name (2)"), int(split::Conflict::AutoNumber));
    out->addRow(tr("If a file exists"), m_conflict);

    m_info = new QLabel;
    m_info->setObjectName("split-info");
    m_err = new QLabel;
    m_err->setObjectName("split-error");
    m_err->setWordWrap(true);
    root->addWidget(m_info);
    root->addWidget(m_err);
    m_preview = new QTreeWidget;
    m_preview->setObjectName("split-preview");
    m_preview->setHeaderLabels({tr("#"), tr("File"), tr("Pages"), tr("Note")});
    m_preview->setRootIsDecorated(false);
    m_preview->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    root->addWidget(m_preview, 1);
    m_progress = new QProgressBar;
    m_progress->hide();
    root->addWidget(m_progress);
    auto* bb = new QDialogButtonBox;
    m_start = bb->addButton(tr("Split"), QDialogButtonBox::AcceptRole);
    m_start->setObjectName("split-start");
    auto* close = bb->addButton(QDialogButtonBox::Close);
    root->addWidget(bb);
    connect(close, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_start, &QPushButton::clicked, this, &SplitWizard::start);

    connect(m_file, &FilePicker::pathChanged, this, [this](const QString& p) { if (!p.isEmpty()) setSourceFile(p); });
    connect(m_folder, &FilePicker::pathChanged, this, [this] { replan(); });
    for (auto* r : {m_modeRanges, m_modeEvery, m_modeSingle}) connect(r, &QRadioButton::toggled, this, [this] { replan(); });
    connect(m_every, qOverload<int>(&QSpinBox::valueChanged), this, [this] { replan(); });
    connect(m_template, &QLineEdit::textChanged, this, [this] { replan(); });
    connect(m_conflict, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { replan(); });
    connect(m_ranges, &QTreeWidget::itemChanged, this, [this] { replan(); });
    connect(m_addRange, &QPushButton::clicked, this, [this] { m_modeRanges->setChecked(true); addRangeRow(); });
    connect(m_delRange, &QPushButton::clicked, this, [this] { for (auto* it : m_ranges->selectedItems()) delete it; replan(); });
    addRangeRow();

    // default source: the current document when it is a saved file
    if (source && !source->path().isEmpty()) setSourceFile(source->path());
    else if (source) { m_useDocBytes = true; m_srcPath = QString(); m_pages = source->doc()->pageCount(); m_file->setPath(QString()); }
    QString dir = source && !source->path().isEmpty() ? QFileInfo(source->path()).absolutePath() : settings::store().value("split/dir", QDir::homePath()).toString();
    m_folder->setPath(dir);
    replan();
}

SplitWizard::~SplitWizard() { if (m_cancel) *m_cancel = true; }

void SplitWizard::addRangeRow(const QString& text) {
    auto* it = new QTreeWidgetItem(m_ranges);
    it->setText(0, text);
    it->setFlags(it->flags() | Qt::ItemIsEditable);
}
QStringList SplitWizard::rangeRows() const {
    QStringList l;
    for (int i = 0; i < m_ranges->topLevelItemCount(); ++i) l << m_ranges->topLevelItem(i)->text(0);
    return l;
}

bool SplitWizard::setSourceFile(const QString& path) {
    m_doc.reset(openPdfAsking(this, path));
    m_useDocBytes = false;
    if (!m_doc) { m_pages = 0; m_srcPath.clear(); m_error = tr("This file cannot be opened."); replan(); return false; }
    m_srcPath = QFileInfo(path).absoluteFilePath();
    m_pages = m_doc->pageCount();
    QSignalBlocker b(m_file);
    m_file->setPath(path);
    replan();
    return true;
}
void SplitWizard::setMode(split::Mode m) {
    (m == split::Mode::Ranges ? m_modeRanges : m == split::Mode::EveryN ? m_modeEvery : m_modeSingle)->setChecked(true);
}
void SplitWizard::setRanges(const QStringList& r) {
    QSignalBlocker b(m_ranges);
    m_ranges->clear();
    for (const QString& s : r) addRangeRow(s);
    b.unblock();
    m_modeRanges->setChecked(true);
    replan();
}
void SplitWizard::setEveryN(int n) { m_every->setValue(n); m_modeEvery->setChecked(true); }
void SplitWizard::setTemplate(const QString& t) { m_template->setText(t); }
void SplitWizard::setFolder(const QString& f) { m_folder->setPath(f); }
void SplitWizard::setConflict(split::Conflict c) { m_conflict->setCurrentIndex(m_conflict->findData(int(c))); }

void SplitWizard::replan() {
    m_plan.clear();
    m_preview->clear();
    m_error.clear();
    m_ranges->setEnabled(m_modeRanges->isChecked());
    m_addRange->setEnabled(m_modeRanges->isChecked());
    m_delRange->setEnabled(m_modeRanges->isChecked());
    m_every->setEnabled(m_modeEvery->isChecked());
    if (m_pages > 0) {
        split::Mode mode = m_modeRanges->isChecked() ? split::Mode::Ranges : m_modeEvery->isChecked() ? split::Mode::EveryN : split::Mode::Single;
        QList<split::Part> parts;
        QString base = m_srcPath.isEmpty() ? (m_page ? QFileInfo(m_page->title().remove(QStringLiteral(" \u25CF"))).completeBaseName() : QStringLiteral("document")) : QFileInfo(m_srcPath).completeBaseName();
        if (split::planParts(m_pages, mode, rangeRows(), m_every->value(), &parts, &m_error)) {
            split::planFiles(parts, m_template->text(), base, QDir(m_folder->path()), split::Conflict(m_conflict->currentData().toInt()), &m_plan, &m_error);
        }
    } else if (m_error.isEmpty()) {
        m_error = tr("Choose the PDF to split.");
    }
    for (const auto& f : m_plan) {
        auto* it = new QTreeWidgetItem(m_preview);
        it->setText(0, QString::number(f.part.n));
        it->setText(1, f.name);
        it->setText(2, f.part.from == f.part.to ? tr("page %1").arg(f.part.from) : tr("%1 (%n page(s))", nullptr, int(f.part.pages.size())).arg(organise::formatRanges(f.part.pages)));
        if (f.conflict) it->setText(3, tr("exists"));
    }
    int conflicts = 0;
    for (const auto& f : m_plan) conflicts += f.conflict ? 1 : 0;
    m_info->setText(m_plan.isEmpty() ? QString() : tr("%n file(s) will be created from %1 pages", nullptr, int(m_plan.size())).arg(m_pages) + (conflicts ? QStringLiteral(" — ") + tr("%n already exist(s)", nullptr, conflicts) : QString()));
    m_err->setText(m_error);
    m_start->setEnabled(canStart());
}

int SplitWizard::previewCount() const { return int(m_plan.size()); }
QString SplitWizard::previewName(int i) const { return m_plan.value(i).name; }
bool SplitWizard::previewConflict(int i) const { return m_plan.value(i).conflict; }
bool SplitWizard::canStart() const { return !m_busy && !m_plan.isEmpty() && m_error.isEmpty() && !m_folder->path().isEmpty(); }

void SplitWizard::cancel() { if (m_cancel) *m_cancel = true; }
void SplitWizard::reject() {
    if (m_busy) { cancel(); return; }
    QDialog::reject();
}

void SplitWizard::start() {
    if (!canStart()) return;
    bool overwrite = false;
    auto policy = split::Conflict(m_conflict->currentData().toInt());
    int conflicts = 0;
    for (const auto& f : m_plan) conflicts += f.conflict ? 1 : 0;
    if (conflicts && policy == split::Conflict::Ask && !qEnvironmentVariableIsSet("FOLIO_NO_DIALOGS")) {
        QMessageBox mb(QMessageBox::Question, tr("Files already exist"), tr("%n file(s) already exist in the output folder.", nullptr, conflicts), QMessageBox::NoButton, this);
        auto* ow = mb.addButton(tr("Overwrite"), QMessageBox::DestructiveRole);
        auto* num = mb.addButton(tr("Keep both"), QMessageBox::AcceptRole);
        mb.addButton(QMessageBox::Cancel);
        mb.exec();
        if (mb.clickedButton() == ow) overwrite = true;
        else if (mb.clickedButton() == num) {
            QList<split::Part> parts;
            for (const auto& f : m_plan) parts << f.part;
            QString base = m_srcPath.isEmpty() ? QStringLiteral("document") : QFileInfo(m_srcPath).completeBaseName();
            split::planFiles(parts, m_template->text(), base, QDir(m_folder->path()), split::Conflict::AutoNumber, &m_plan, &m_error);
        } else return;
    } else if (policy == split::Conflict::Overwrite) overwrite = true;
    // data for the worker
    QByteArray bytes;
    QString path = m_srcPath;
    if (m_useDocBytes || (m_page && m_srcPath == m_page->path() && m_page->doc()->isDirty())) {
        QString err;
        bytes = (m_page ? m_page->doc() : m_doc.get())->toBytes({}, &err);
        if (bytes.isEmpty()) { m_win->error(tr("The document could not be read."), err); return; }
    }
    auto cancelFlag = std::make_shared<std::atomic<bool>>(false);
    m_cancel = cancelFlag;
    m_busy = true;
    m_progress->setRange(0, int(m_plan.size()));
    m_progress->setValue(0);
    m_progress->show();
    m_start->setEnabled(false);
    QDir dir(m_folder->path());
    settings::store().setValue("split/dir", dir.absolutePath());
    const QList<split::PlannedFile> plan = m_plan;
    const QString pw = m_password.isEmpty() ? (m_doc ? QString() : QString()) : m_password;
    QPointer<SplitWizard> self(this);
    QThreadPool::globalInstance()->start([=] {
        QByteArray data = bytes;
        if (data.isEmpty()) { QFile f(path); if (f.open(QIODevice::ReadOnly)) data = f.readAll(); }
        split::Result r;
        if (data.isEmpty()) r.error = QObject::tr("The source file could not be read.");
        else r = split::execute(data, pw, plan, dir, overwrite, cancelFlag.get(), [self](int d, int) {
            if (self) QMetaObject::invokeMethod(self.data(), [self, d] { if (self) self->m_progress->setValue(d); }, Qt::QueuedConnection);
        });
        if (!self) return;
        QMetaObject::invokeMethod(self.data(), [self, r] {
            if (!self) return;
            self->m_busy = false;
            self->m_progress->hide();
            self->replan();
            MainWindow* w = self->m_win;
            if (r.cancelled) w->toast(tr("Split cancelled after %n file(s)", nullptr, int(r.written.size())));
            else if (!r.error.isEmpty()) w->error(tr("The split failed."), r.error);
            else w->toast(tr("Created %n file(s)", nullptr, int(r.written.size())) + (r.skipped.isEmpty() ? QString() : tr(", skipped %n existing", nullptr, int(r.skipped.size()))));
            emit self->finished(r.written, r.skipped, r.cancelled, r.error);
        }, Qt::QueuedConnection);
    });
}

void showSplitWizard(MainWindow& w, DocumentPage* source) {
    auto* d = new SplitWizard(&w, source);
    d->setAttribute(Qt::WA_DeleteOnClose);
    d->open();
}

} // namespace folio

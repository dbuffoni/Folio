#include "ui/mainwindow.h"
#include "ui/feature.h"
#include "ui/home.h"
#include "ui/icons.h"
#include "ui/perf.h"
#include "ui/settings.h"
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPushButton>
#include <QSpinBox>
#include <QStatusBar>
#include <QTimer>
#include <QVBoxLayout>

namespace folio {

static const struct { Mode m; const char* id; const char* text; const char* icon; } kModes[] = {
    {Mode::View, "view", QT_TRANSLATE_NOOP("MainWindow", "View"), "eye"},
    {Mode::Organise, "organise", QT_TRANSLATE_NOOP("MainWindow", "Organise"), "layout-grid"},
    {Mode::Annotate, "annotate", QT_TRANSLATE_NOOP("MainWindow", "Annotate"), "highlighter"},
    {Mode::FillSign, "fillsign", QT_TRANSLATE_NOOP("MainWindow", "Fill && Sign"), "signature"},
    {Mode::Edit, "edit", QT_TRANSLATE_NOOP("MainWindow", "Edit"), "pencil"},
};

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setObjectName("mainwindow");
    setWindowTitle(QStringLiteral("Folio"));
    setWindowIcon(QIcon(QStringLiteral(":/logo.svg")));
    setAcceptDrops(true);
    resize(1180, 800);
    setMinimumSize(640, 420);

    auto* central = new QWidget(this);
    auto* lay = new QVBoxLayout(central);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);
    m_tabs = new QTabBar(central);
    m_tabs->setObjectName("doc-tabs");
    m_tabs->setTabsClosable(true);
    m_tabs->setMovable(true);
    m_tabs->setExpanding(false);
    m_tabs->setDocumentMode(true);
    m_tabs->setDrawBase(true);
    m_tabs->setElideMode(Qt::ElideMiddle);
    m_tabs->setChangeCurrentOnDrag(false);
    m_tabs->addTab(icons::get("house"), tr("Home"));
    m_tabs->setTabData(0, QVariant::fromValue<quintptr>(0));
    m_tabs->setTabButton(0, QTabBar::RightSide, nullptr);
    m_tabs->setTabButton(0, QTabBar::LeftSide, nullptr);
    lay->addWidget(m_tabs);
    m_stack = new QStackedWidget(central);
    m_home = new HomeWidget;
    m_stack->addWidget(m_home);
    lay->addWidget(m_stack, 1);
    setCentralWidget(central);

    connect(m_tabs, &QTabBar::currentChanged, this, &MainWindow::onTabChanged);
    connect(m_tabs, &QTabBar::tabCloseRequested, this, [this](int i) { if (auto* p = qobject_cast<DocumentPage*>(reinterpret_cast<QWidget*>(m_tabs->tabData(i).value<quintptr>()))) closeDocument(p); });
    connect(m_home, &HomeWidget::openRequested, this, [this](const QString& p) { openFile(p); });

    // mode bar
    m_modeBar = addToolBar(tr("Modes"));
    m_modeBar->setObjectName("modebar");
    m_modeBar->setMovable(false);
    m_modeBar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    auto* grp = new QActionGroup(this);
    for (const auto& md : kModes) {
        QAction* a = m_modeBar->addAction(icons::get(md.icon), QCoreApplication::translate("MainWindow", md.text));
        a->setCheckable(true);
        a->setObjectName(QStringLiteral("mode-") + md.id);
        grp->addAction(a);
        m_modeActions[md.m] = a;
        Mode mm = md.m;
        connect(a, &QAction::triggered, this, [this, mm] { setMode(mm); });
    }
    m_modeActions[Mode::View]->setChecked(true);
    addToolBarBreak();
    for (const auto& md : kModes) {
        auto* tb = addToolBar(QCoreApplication::translate("MainWindow", md.text));
        tb->setObjectName(QStringLiteral("toolbar-") + md.id);
        tb->setMovable(false);
        tb->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        tb->setVisible(md.m == Mode::View);
        m_toolbars[md.m] = tb;
    }

    buildMenus();
    buildStatusBar();
    for (Feature* f : FeatureRegistry::all()) f->install(*this);
    refreshActions();
    connect(m_home, &HomeWidget::openDialogRequested, this, [this] { if (auto* a = action("file.open")) a->trigger(); });
}

MainWindow::~MainWindow() = default;

void MainWindow::buildMenus() {
    const struct { const char* id; const char* title; } menus[] = {
        {"file", QT_TR_NOOP("&File")}, {"edit", QT_TR_NOOP("&Edit")}, {"view", QT_TR_NOOP("&View")}, {"tools", QT_TR_NOOP("&Tools")}, {"help", QT_TR_NOOP("&Help")}};
    for (const auto& m : menus) {
        QMenu* mn = menuBar()->addMenu(tr(m.title));
        mn->setObjectName(QStringLiteral("menu-") + m.id);
        m_menus[m.id] = mn;
    }
}

void MainWindow::buildStatusBar() {
    auto* sb = statusBar();
    sb->setSizeGripEnabled(false);
    m_statusInfo = new QLabel;
    sb->addWidget(m_statusInfo, 1);
    m_pageLabel = new QLabel(tr("Page"));
    sb->addPermanentWidget(m_pageLabel);
    m_pageBox = new QSpinBox; m_pageBox->setObjectName("page-box"); m_pageBox->setMinimum(1); m_pageBox->setKeyboardTracking(false);
    m_pageBox->setToolTip(tr("Go to page"));
    sb->addPermanentWidget(m_pageBox);
    m_pageCount = new QLabel(QStringLiteral("/ –"));
    sb->addPermanentWidget(m_pageCount);
    m_zoomBox = new QComboBox; m_zoomBox->setObjectName("zoom-box"); m_zoomBox->setEditable(true); m_zoomBox->setInsertPolicy(QComboBox::NoInsert);
    m_zoomBox->setMinimumContentsLength(7);
    m_zoomBox->addItems({tr("Fit width"), tr("Fit page"), tr("Actual size"), "50%", "75%", "100%", "125%", "150%", "200%", "300%", "400%"});
    sb->addPermanentWidget(m_zoomBox);
    connect(m_pageBox, qOverload<int>(&QSpinBox::valueChanged), this, [this](int v) { if (auto* p = current(); p && p->view()->currentPage() != v - 1) p->view()->goToPage(v - 1); });
    connect(m_zoomBox, &QComboBox::textActivated, this, [this](const QString& t) {
        auto* p = current(); if (!p) return;
        DocView* v = p->view();
        if (t == tr("Fit width")) v->setFitMode(DocView::FitMode::Width);
        else if (t == tr("Fit page")) v->setFitMode(DocView::FitMode::Page);
        else if (t == tr("Actual size")) v->setFitMode(DocView::FitMode::Actual);
        else { bool ok; double pc = QString(t).remove('%').toDouble(&ok); if (ok && pc > 0) v->setZoom(pc / 100.0 * 96.0 / 72.0); }
    });
    connect(m_zoomBox->lineEdit(), &QLineEdit::editingFinished, this, [this] { emit m_zoomBox->textActivated(m_zoomBox->currentText()); });
}

QAction* MainWindow::addCommand(const QString& id, const QString& text, const QString& icon, const QKeySequence& sc, QMenu* menu, bool needsDoc) {
    auto* a = new QAction(icon.isEmpty() ? QIcon() : icons::get(icon), text, this);
    a->setObjectName(id);
    a->setData(id);
    if (!sc.isEmpty()) a->setShortcut(sc);
    a->setShortcutContext(Qt::WindowShortcut);
    a->setIconVisibleInMenu(false);
    if (menu) menu->addAction(a);
    m_actions[id] = a;
    if (needsDoc) { m_docActions << a; a->setEnabled(current() != nullptr); }
    if (!sc.isEmpty()) a->setToolTip(QStringLiteral("%1 (%2)").arg(QString(text).remove('&'), sc.toString(QKeySequence::NativeText)));
    return a;
}

DocumentPage* MainWindow::current() const { return qobject_cast<DocumentPage*>(m_stack->currentWidget()); }
QList<DocumentPage*> MainWindow::pages() const {
    QList<DocumentPage*> l;
    for (int i = 1; i < m_stack->count(); ++i) if (auto* p = qobject_cast<DocumentPage*>(m_stack->widget(i))) l << p;
    return l;
}
int MainWindow::tabOf(DocumentPage* p) const {
    for (int i = 0; i < m_tabs->count(); ++i) if (m_tabs->tabData(i).value<quintptr>() == reinterpret_cast<quintptr>(p)) return i;
    return -1;
}

void MainWindow::setMode(Mode m) {
    if (m == m_mode) { m_modeActions[m]->setChecked(true); return; }
    m_mode = m;
    m_modeActions[m]->setChecked(true);
    for (auto it = m_toolbars.begin(); it != m_toolbars.end(); ++it) it.value()->setVisible(it.key() == m && current());
    for (auto* p : pages()) p->setMode(m);
    emit modeChanged(m);
}

DocumentPage* MainWindow::openFile(const QString& path, bool quiet) {
    QString abs = QFileInfo(path).absoluteFilePath();
    for (auto* p : pages()) if (QFileInfo(p->path()) == QFileInfo(abs)) { m_tabs->setCurrentIndex(tabOf(p)); return p; }
    QString err, pw;
    bool needPw = false;
    PdfDoc* d = nullptr;
    for (int attempt = 0; attempt < 4; ++attempt) {
        d = PdfDoc::open(abs, pw, &err, &needPw);
        if (d || !needPw) break;
        if (quiet) break;
        bool ok = false;
        pw = QInputDialog::getText(this, tr("Password required"), attempt ? tr("Wrong password. Enter the password for %1").arg(QFileInfo(abs).fileName()) : tr("Enter the password for %1").arg(QFileInfo(abs).fileName()), QLineEdit::Password, {}, &ok);
        if (!ok) break;
    }
    if (!d) {
        if (!quiet) error(tr("Folio could not open “%1”.").arg(QFileInfo(abs).fileName()), err);
        settings::removeRecent(abs);
        return nullptr;
    }
    auto* page = addDocument(d);
    auto recent = settings::recentFiles();
    for (const auto& r : recent) if (r.path == abs && r.page > 0) { QTimer::singleShot(0, page, [page, r] { page->applyViewState(r.page, r.zoom); }); break; }
    settings::addRecent(abs);
    m_home->refreshRecent();
    return page;
}

DocumentPage* MainWindow::addDocument(PdfDoc* doc) {
    auto* page = new DocumentPage(doc, this);
    page->setMode(m_mode);
    int idx = m_stack->addWidget(page);
    int tab = m_tabs->addTab(icons::get("file-text"), page->title());
    m_tabs->setTabData(tab, QVariant::fromValue<quintptr>(reinterpret_cast<quintptr>(page)));
    Q_UNUSED(idx)
    m_tabs->setTabToolTip(tab, doc->path());
    connect(page, &DocumentPage::titleChanged, this, [this, page] { updateTabTitle(page); });
    m_tabs->setCurrentIndex(tab);
    emit documentOpened(page);
    return page;
}

void MainWindow::updateTabTitle(DocumentPage* p) {
    int i = tabOf(p);
    if (i < 0) return;
    m_tabs->setTabText(i, p->title());
    m_tabs->setTabToolTip(i, p->path());
    if (p == current()) setWindowTitle(p->title().remove(QStringLiteral(" \u25CF")) + (p->doc()->isDirty() ? QStringLiteral(" *") : QString()) + QStringLiteral(" — Folio"));
}

void MainWindow::onTabChanged(int index) {
    if (index < 0) return;
    QWidget* w = index == 0 ? static_cast<QWidget*>(m_home) : reinterpret_cast<QWidget*>(m_tabs->tabData(index).value<quintptr>());
    m_stack->setCurrentWidget(w);
    DocumentPage* p = current();
    for (auto& c : m_viewConn) disconnect(c);
    if (p) {
        m_viewConn[0] = connect(p->view(), &DocView::currentPageChanged, this, [this] { updateStatus(); });
        m_viewConn[1] = connect(p->view(), &DocView::zoomChanged, this, [this] { updateStatus(); });
        m_viewConn[2] = connect(p->doc(), &PdfDoc::changed, this, [this] { updateStatus(); });
        setWindowTitle(p->title().remove(QStringLiteral(" \u25CF")) + QStringLiteral(" — Folio"));
        p->setMode(m_mode);
    } else {
        setWindowTitle(QStringLiteral("Folio"));
    }
    refreshActions();
    updateStatus();
    emit currentChanged(p);
}

void MainWindow::refreshActions() {
    bool has = current() != nullptr;
    for (QAction* a : m_docActions) a->setEnabled(has);
    for (auto* tb : m_toolbars) { tb->setEnabled(has); tb->setVisible(has && m_toolbars.key(tb) == m_mode); }
    m_modeBar->setVisible(true);
}

void MainWindow::updateStatus() {
    auto* p = current();
    m_pageBox->setEnabled(p);
    m_zoomBox->setEnabled(p);
    for (QWidget* w : {static_cast<QWidget*>(m_pageBox), static_cast<QWidget*>(m_pageCount), static_cast<QWidget*>(m_zoomBox), static_cast<QWidget*>(m_pageLabel)}) w->setVisible(p != nullptr);
    if (!p) { m_pageCount->setText(QStringLiteral("/ –")); m_statusInfo->clear(); return; }
    int n = p->doc()->pageCount();
    QSignalBlocker b1(m_pageBox), b2(m_zoomBox);
    m_pageBox->setMaximum(std::max(1, n));
    m_pageBox->setValue(p->view()->currentPage() + 1);
    m_pageCount->setText(QStringLiteral("/ %1").arg(n));
    if (!m_zoomBox->lineEdit()->hasFocus()) m_zoomBox->setEditText(QStringLiteral("%1%").arg(int(std::round(p->view()->zoomPercent()))));
}

void MainWindow::showHome() { m_tabs->setCurrentIndex(0); }

bool MainWindow::saveDocument(DocumentPage* p, bool saveAs) {
    PdfDoc* d = p->doc();
    QString path = d->path();
    if (saveAs || path.isEmpty()) {
        path = QFileDialog::getSaveFileName(this, tr("Save PDF"), path.isEmpty() ? QDir::homePath() + "/Untitled.pdf" : path, tr("PDF documents (*.pdf)"));
        if (path.isEmpty()) return false;
        if (!path.endsWith(".pdf", Qt::CaseInsensitive)) path += ".pdf";
    }
    QString err;
    if (!d->save(path, {}, &err)) { error(tr("Folio could not save the file."), err); return false; }
    d->markSaved(path);
    settings::addRecent(path);
    updateTabTitle(p);
    toast(tr("Saved %1").arg(QFileInfo(path).fileName()));
    return true;
}

bool MainWindow::closeDocument(DocumentPage* p, bool ask) {
    if (ask && p->doc()->isDirty()) {
        QMessageBox mb(QMessageBox::Question, tr("Unsaved changes"), tr("Save changes to “%1” before closing?").arg(p->title().remove(QStringLiteral(" \u25CF"))),
                       QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this);
        mb.setDefaultButton(QMessageBox::Save);
        int r = mb.exec();
        if (r == QMessageBox::Cancel) return false;
        if (r == QMessageBox::Save && !saveDocument(p)) return false;
    }
    emit documentClosing(p);
    int i = tabOf(p);
    m_tabs->blockSignals(true);
    m_tabs->removeTab(i);
    m_tabs->blockSignals(false);
    m_stack->removeWidget(p);
    p->deleteLater();
    int next = std::min(i, m_tabs->count() - 1);
    m_tabs->setCurrentIndex(next);
    onTabChanged(next);
    return true;
}

bool MainWindow::maybeSaveAll() {
    for (auto* p : pages()) {
        if (!p->doc()->isDirty()) continue;
        m_tabs->setCurrentIndex(tabOf(p));
        if (!closeDocument(p)) return false;
    }
    return true;
}

void MainWindow::closeEvent(QCloseEvent* e) {
    if (maybeSaveAll()) e->accept(); else e->ignore();
}

void MainWindow::dragEnterEvent(QDragEnterEvent* e) { if (e->mimeData()->hasUrls()) e->acceptProposedAction(); }
void MainWindow::dropEvent(QDropEvent* e) { for (const QUrl& u : e->mimeData()->urls()) if (u.isLocalFile()) openFile(u.toLocalFile()); }

void MainWindow::toast(const QString& text, std::function<void()> undo, int ms) {
    if (undo) {
        auto* w = new QWidget;
        auto* l = new QHBoxLayout(w); l->setContentsMargins(0, 0, 0, 0);
        l->addWidget(new QLabel(text));
        auto* b = new QPushButton(tr("Undo")); b->setFlat(true);
        l->addWidget(b);
        statusBar()->addWidget(w);
        connect(b, &QPushButton::clicked, this, [undo, w] { undo(); w->deleteLater(); });
        QTimer::singleShot(ms, w, &QWidget::deleteLater);
        w->setObjectName("toast");
    } else {
        statusBar()->showMessage(text, ms);
    }
}

void MainWindow::error(const QString& text, const QString& details) {
    qWarning().noquote() << text << details;
    if (qEnvironmentVariableIsSet("FOLIO_NO_DIALOGS")) return;
    QMessageBox mb(QMessageBox::Warning, tr("Folio"), text, QMessageBox::Ok, this);
    if (!details.isEmpty()) mb.setDetailedText(details);
    mb.exec();
}

void MainWindow::addHomeTile(const QString& id, const QString& title, const QString& icon, std::function<void()> run) { m_home->addTile(id, title, icon, std::move(run)); }

} // namespace folio

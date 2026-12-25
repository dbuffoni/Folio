#include "ui/mainwindow.h"
#include "ui/feature.h"
#include "ui/iconprovider.h"
#include "ui/settings.h"
#include "ui/themestate.h"
#include "features/app_prefs.h"
#include <QCoreApplication>
#include <QFileDialog>
#include <QRegularExpression>
#include <QFileInfo>
#include <QQmlContext>
#include <QQuickWindow>
#include <QUrl>

namespace folio {

namespace {
MainWindow::DialogHook g_dialogHook;
MainWindow::FileHook g_fileHook;
const struct { Mode m; const char* text; const char* icon; } kModes[] = {
    {Mode::View, QT_TRANSLATE_NOOP("MainWindow", "View"), "eye"},
    {Mode::Organise, QT_TRANSLATE_NOOP("MainWindow", "Organise"), "layout-grid"},
    {Mode::Annotate, QT_TRANSLATE_NOOP("MainWindow", "Annotate"), "highlighter"},
    {Mode::FillSign, QT_TRANSLATE_NOOP("MainWindow", "Fill & Sign"), "signature"},
    {Mode::Edit, QT_TRANSLATE_NOOP("MainWindow", "Edit document"), "pencil"},
    {Mode::EditForm, QT_TRANSLATE_NOOP("MainWindow", "Edit form"), "form-input"},
};
const char* const kModeKeys[] = {"view", "organise", "annotate", "fillsign", "edit", "editform"};
}
void MainWindow::setDialogHook(DialogHook h) { g_dialogHook = std::move(h); }
void MainWindow::setFileHook(FileHook h) { g_fileHook = std::move(h); }

MainWindow::MainWindow(QObject* parent) : QObject(parent) {
    setObjectName("mainwindow");
    m_modeBar = new ActionList(this);
    m_commands = new ActionList(this);
    m_appMenu = new ActionList(this);
    for (const auto& md : kModes) m_toolbars[md.m] = new ActionList(QCoreApplication::translate("MainWindow", md.text), this);
    buildMenus();
    m_toastTimer.setSingleShot(true);
    connect(&m_toastTimer, &QTimer::timeout, this, &MainWindow::dismissToast);

    m_engine.addImportPath(QStringLiteral("qrc:/qt/qml"));            // so `import Folio.Ui` works from feature subfolders (qml/<area>/)
    m_engine.addImageProvider(QStringLiteral("icon"), new IconProvider);
    m_engine.addImportPath(QStringLiteral("qrc:/qt/qml"));            // so `import Folio.Ui` works from feature subfolders (qml/<area>/)
    m_engine.rootContext()->setContextProperty(QStringLiteral("shell"), this);
    connect(&ThemeState::instance(), &ThemeState::darkChanged, this, [this] { emit windowTitleChanged(); });
    for (Feature* f : FeatureRegistry::all()) f->install(*this);
    // Tools collects commands from every feature: group them so the menu stays short enough to scan
    if (auto* tools = m_menus.value("tools"))
        tools->regroup({{tr("&Annotate"), "highlighter", {"annotate."}},
                        {tr("&Forms"), "form-input", {"fill.", "profile.", "author."}},
                        {tr("&Sign"), "badge-check", {"sign."}},
                        {tr("&Edit content"), "pencil", {"edit."}},
                        {tr("&Optimise and OCR"), "scan-text", {"opt.", "ocr."}},
                        {tr("&Security"), "shield", {"sec."}}});
    refreshActions();
    m_engine.load(qmlUrl(QStringLiteral("Main")));
    for (QObject* o : m_engine.rootObjects()) if ((m_window = qobject_cast<QQuickWindow*>(o))) break;
    if (!m_window) qFatal("Folio: qml/Main.qml did not create a window");
}

MainWindow::~MainWindow() {
    // let QML drop its delegates before the pages go away (no null-property warnings at exit)
    const QList<DocumentPage*> pages = m_pages;
    m_pages.clear(); m_index = 0;
    emit tabsChanged(); emit currentIndexChanged();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    for (auto* p : pages) delete p;
}

void MainWindow::show() { m_window->show(); }
bool MainWindow::isMinimized() const { return m_window->windowStates() & Qt::WindowMinimized; }
void MainWindow::activate() { if (isMinimized()) m_window->showNormal(); m_window->raise(); m_window->requestActivate(); }
void MainWindow::resize(int w, int h) { m_window->resize(w, h); }
bool MainWindow::close() { if (!maybeSaveAll()) return false; m_window->close(); return true; }
QString MainWindow::windowTitle() const {
    auto* p = current();
    if (!p) return QStringLiteral("Folio");
    return p->title() + (p->dirty() ? QStringLiteral(" *") : QString()) + QStringLiteral(" — Folio");
}
bool MainWindow::dark() const { return ThemeState::instance().dark(); }
int MainWindow::modeCount() const { return int(std::size(kModes)); }
QString MainWindow::modeKey(int m) const { return m >= 0 && m < int(std::size(kModeKeys)) ? QString::fromLatin1(kModeKeys[m]) : QString(); }
QString MainWindow::modeName(int m) const { for (const auto& md : kModes) if (int(md.m) == m) return QCoreApplication::translate("MainWindow", md.text); return {}; }
QString MainWindow::modeIcon(int m) const { for (const auto& md : kModes) if (int(md.m) == m) return QString::fromLatin1(md.icon); return {}; }

void MainWindow::buildMenus() {
    const struct { const char* id; const char* title; } menus[] = {
        {"file", QT_TR_NOOP("&File")}, {"edit", QT_TR_NOOP("&Edit")}, {"view", QT_TR_NOOP("&View")}, {"tools", QT_TR_NOOP("&Tools")}, {"help", QT_TR_NOOP("&Help")}};
    for (const auto& m : menus) {
        auto* mn = new ActionList(ActionList::plainText(tr(m.title)), this);
        mn->setObjectName(QStringLiteral("menu-") + m.id);
        m_menus[m.id] = mn;
        m_appMenu->addSubmenu(mn);
    }
}
QString MainWindow::menuTitle(const QString& id) const { auto* m = m_menus.value(id); return m ? m->title() : QString(); }

// ---------------------------------------------------------------------------------------------- commands
QAction* MainWindow::addCommand(const QString& id, const QString& text, const QString& icon, const QKeySequence& sc, ActionList* menu, bool needsDoc) {
    auto* a = new QAction(text, this);
    a->setObjectName(id);
    a->setData(id);
    if (!icon.isEmpty()) a->setProperty("iconName", icon);
    if (!sc.isEmpty()) a->setShortcut(sc);
    if (menu) menu->addAction(a);
    m_actions[id] = a;
    m_commands->addAction(a);
    if (needsDoc) { m_docActions << a; a->setEnabled(current() != nullptr); }
    return a;
}

void MainWindow::refreshActions() {
    const bool has = current() != nullptr;
    for (QAction* a : m_docActions) a->setEnabled(has);
    // permission gate (FR-SEC-07): commands the file's flags forbid stay visible but disabled, with the reason as tooltip
    const Permissions perm = has ? current()->permissions() : Permissions();
    const struct { const char* id; bool allowed; const char* reason; } gate[] = {
        {"file.print", perm.print, QT_TR_NOOP("The owner of this file does not allow printing")},
        {"edit.copy", perm.copy, QT_TR_NOOP("The owner of this file does not allow copying")}};
    for (const auto& g : gate) {
        QAction* a = m_actions.value(QString::fromLatin1(g.id));
        if (!a) continue;
        if (!g.allowed) { a->setEnabled(false); a->setProperty("disabledReason", tr(g.reason)); a->setProperty("tooltip", tr(g.reason)); }
        else if (!a->property("disabledReason").isNull()) { a->setProperty("disabledReason", QVariant()); a->setProperty("tooltip", QVariant()); }
    }
}

// ---------------------------------------------------------------------------------------------- documents
DocumentPage* MainWindow::current() const { return m_index >= 1 && m_index <= m_pages.size() ? m_pages[m_index - 1] : nullptr; }

QVariantList MainWindow::tabs() const {
    QVariantList l;
    for (auto* p : m_pages) l << QVariantMap{{"title", p->title()}, {"path", p->path()}, {"dirty", p->dirty()}, {"locked", p->locked()}, {"lockText", p->lockText()}, {"signed", p->signedDoc()}, {"page", QVariant::fromValue<QObject*>(p)}};
    return l;
}

void MainWindow::setCurrentIndex(int i) {
    i = std::clamp(i, 0, int(m_pages.size()));
    if (i == m_index) return;
    m_index = i;
    DocumentPage* p = current();
    if (p && !p->editAllowed() && m_mode != Mode::View) { m_mode = Mode::View; emit modeChanged(m_mode); }   // protected file: view only
    if (p) p->setMode(m_mode);
    refreshActions();
    emit currentIndexChanged();
    emit windowTitleChanged();
    emit currentChanged(p);
}

void MainWindow::setMode(Mode m) {
    if (m == m_mode) return;
    if (m != Mode::View && m_index >= 1 && current() && !current()->editAllowed()) {      // FR-SEC-07: the file forbids changes
        toast(tr("The owner of this file does not allow changes: it can only be viewed."));
        return;
    }
    m_mode = m;
    for (auto* p : m_pages) p->setMode(m);
    emit modeChanged(m);
}

DocumentPage* MainWindow::openFile(const QString& path, bool quiet) {
    QString abs = QFileInfo(path).absoluteFilePath();
    for (auto* p : m_pages) if (QFileInfo(p->path()) == QFileInfo(abs)) { setCurrentIndex(indexOfPage(p)); return p; }
    QString err, pw;
    bool needPw = false;
    PdfDoc* d = nullptr;
    for (int attempt = 0; attempt < 4; ++attempt) {
        d = PdfDoc::open(abs, pw, &err, &needPw);
        if (d || !needPw) break;
        if (quiet) break;
        bool ok = false;
        pw = inputText(tr("Password required"), attempt ? tr("Wrong password. Enter the password for %1").arg(QFileInfo(abs).fileName()) : tr("Enter the password for %1").arg(QFileInfo(abs).fileName()), {}, true, &ok);
        if (!ok) break;
    }
    if (!d) {
        if (!quiet) error(tr("Folio could not open “%1”.").arg(QFileInfo(abs).fileName()), err);
        settings::removeRecent(abs);
        emit recentChanged();
        return nullptr;
    }
    auto* page = addDocument(d);
    if (page->repaired() && !quiet) toast(tr("“%1” was damaged. Folio opened a repaired copy: use Save as to keep it.").arg(QFileInfo(abs).fileName()), {}, 12000);
    auto recent = settings::recentFiles();
    for (const auto& r : recent) if (r.path == abs && r.page > 0) { QTimer::singleShot(0, page, [page, r] { page->applyViewState(r.page, r.zoom); }); break; }
    settings::addRecent(abs);
    emit recentChanged();
    return page;
}

DocumentPage* MainWindow::addDocument(PdfDoc* doc) {
    auto* page = new DocumentPage(doc, this);
    if (!page->editAllowed() && m_mode != Mode::View) { m_mode = Mode::View; emit modeChanged(m_mode); }   // protected file: view only
    page->setMode(m_mode);
    m_pages.append(page);
    connect(page, &DocumentPage::titleChanged, this, [this] { emit tabsChanged(); emit windowTitleChanged(); });
    connect(doc, &PdfDoc::changed, this, [this] { emit windowTitleChanged(); });
    emit tabsChanged();
    m_index = -1;
    setCurrentIndex(m_pages.size());
    emit documentOpened(page);
    return page;
}

void MainWindow::closeTab(int index) { if (index >= 1 && index <= m_pages.size()) closeDocument(m_pages[index - 1]); }
void MainWindow::moveTab(int from, int to) {
    if (from < 1 || to < 1 || from > m_pages.size() || to > m_pages.size() || from == to) return;
    DocumentPage* cur = current();
    m_pages.move(from - 1, to - 1);
    m_index = cur ? indexOfPage(cur) : 0;
    emit tabsChanged();
    emit currentIndexChanged();
}

bool MainWindow::saveDocument(DocumentPage* p, bool saveAs) {
    PdfDoc* d = p->doc();
    QString path = d->path();
    if (saveAs || path.isEmpty()) {
        path = saveFileName(tr("Save PDF"), path.isEmpty() ? QDir::homePath() + "/Untitled.pdf" : path, tr("PDF documents (*.pdf)"));
        if (path.isEmpty()) return false;
        if (!path.endsWith(".pdf", Qt::CaseInsensitive)) path += ".pdf";
    }
    // FR-APP-11: saving a signed document rewrites it and invalidates the signatures, unless the changes are appended
    SaveOptions opts;
    if (p->signedDoc() && d->isDirty()) {
        const QVariantMap res = execDialog("MessageDialog", {{"title", tr("This document is signed")}, {"icon", "help"},
            {"text", tr("“%1” contains digital signatures. Rewriting the file invalidates them. “Append changes” keeps the earlier revisions, and their signatures, intact.").arg(p->title())},
            {"buttons", QVariantList{QVariantMap{{"id", int(QMessageBox::Cancel)}, {"text", tr("Cancel")}, {"role", "reject"}},
                                     QVariantMap{{"id", int(QMessageBox::Discard)}, {"text", tr("Rewrite the file")}, {"role", "destructive"}},
                                     QVariantMap{{"id", int(QMessageBox::Save)}, {"text", tr("Append changes")}, {"role", "accept"}, {"default", true}}}}});
        const int r = res.contains("button") ? res.value("button").toInt() : int(QMessageBox::Cancel);
        if (r == QMessageBox::Cancel) return false;
        if (r == QMessageBox::Save) opts.incremental = true;       // "Append changes"
    }
    QString err;
    if (!d->save(path, opts, &err)) { error(tr("Folio could not save the file."), err); return false; }
    d->markSaved(path);
    settings::addRecent(path);
    emit tabsChanged();
    emit windowTitleChanged();
    toast(tr("Saved %1").arg(QFileInfo(path).fileName()));
    return true;
}

bool MainWindow::closeDocument(DocumentPage* p, bool ask) {
    if (ask && p->doc()->isDirty()) {
        const int r = message(tr("Unsaved changes"), tr("Save changes to “%1” before closing?").arg(p->title()),
                              QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save, "help");
        if (r == QMessageBox::Cancel) return false;
        if (r == QMessageBox::Save && !saveDocument(p)) return false;
    }
    emit documentClosing(p);
    const int i = indexOfPage(p);
    const bool wasCurrent = i == m_index;
    m_pages.removeAll(p);
    if (wasCurrent) m_index = std::min(i, int(m_pages.size()));
    else if (i < m_index) --m_index;
    // tell QML first: its delegates for this page are torn down while the page is still alive (no null-property warnings)
    emit tabsChanged();
    emit currentIndexChanged();
    p->deleteLater();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    refreshActions();
    emit windowTitleChanged();
    emit currentChanged(current());
    return true;
}

bool MainWindow::maybeSaveAll() {
    for (auto* p : QList<DocumentPage*>(m_pages)) {
        if (!p->doc()->isDirty()) continue;
        setCurrentIndex(indexOfPage(p));
        if (!closeDocument(p)) return false;
    }
    return true;
}

void MainWindow::gotoPage(int page) { if (auto* p = current()) p->view()->goToPage(page); }

// ---------------------------------------------------------------------------------------------- home
void MainWindow::addHomeTile(const QString& id, const QString& title, const QString& icon, std::function<void()> run) {
    m_tiles << QVariantMap{{"id", id}, {"title", title}, {"icon", icon}};
    m_tileRun[id] = std::move(run);
    emit tilesChanged();
}
void MainWindow::runTile(const QString& id) { if (auto f = m_tileRun.value(id)) f(); }
QVariantList MainWindow::recent() const {
    QVariantList l;
    for (const auto& r : settings::recentFiles()) {
        if (r.path.isEmpty()) continue;
        QFileInfo fi(r.path);
        l << QVariantMap{{"path", r.path}, {"name", fi.fileName()}, {"dir", fi.absolutePath()}, {"opened", QDateTime::fromMSecsSinceEpoch(r.opened).toString(Qt::ISODate)},
                         {"openedMs", r.opened}, {"exists", fi.exists()}, {"size", fi.size()}};
    }
    return l;
}
void MainWindow::removeRecent(const QString& p) { settings::removeRecent(p); emit recentChanged(); }
void MainWindow::clearRecent() { settings::clearRecent(); emit recentChanged(); }
void MainWindow::openUrls(const QVariantList& urls) {
    for (const auto& u : urls) { QUrl url = u.toUrl(); const QString f = url.isLocalFile() ? url.toLocalFile() : u.toString(); if (f.endsWith(".pdf", Qt::CaseInsensitive)) openFile(f); }
}

// ---------------------------------------------------------------------------------------------- toast, dialogs
void MainWindow::toast(const QString& text, std::function<void()> undo, int ms) {
    m_toast = text; m_toastUndo = std::move(undo);
    m_toastTimer.start(ms);
    emit toastChanged();
}
void MainWindow::toastUndo() { auto f = m_toastUndo; dismissToast(); if (f) f(); }
void MainWindow::dismissToast() { m_toast.clear(); m_toastUndo = nullptr; m_toastTimer.stop(); emit toastChanged(); }
void MainWindow::error(const QString& text, const QString& details) { message(tr("Folio"), text, QMessageBox::Ok, QMessageBox::Ok, "error", details); }

QVariantMap MainWindow::execDialog(const QString& name, const QVariantMap& props, QObject* controller) {
    QVariantMap res;
    if (g_dialogHook && g_dialogHook(name, props, res)) return res;
    const int id = m_nextDialog++;
    QEventLoop loop;
    Pending pend{&loop};
    m_dialogs[id] = &pend;
    emit dialogRequested(id, qmlUrl(name), props, controller);
    loop.exec();
    m_dialogs.remove(id);
    res = pend.result;
    res["accepted"] = pend.accepted;
    return res;
}

void MainWindow::finishDialog(int id, bool accepted, const QVariantMap& result) {
    auto it = m_dialogs.find(id);
    if (it == m_dialogs.end()) return;
    it.value()->accepted = accepted;
    it.value()->result = result;
    it.value()->loop->quit();
}

int MainWindow::message(const QString& title, const QString& text, QMessageBox::StandardButtons buttons, QMessageBox::StandardButton def, const QString& icon, const QString& details) {
    struct B { QMessageBox::StandardButton b; const char* text; const char* role; };
    static const B all[] = {{QMessageBox::Save, QT_TR_NOOP("Save"), "accept"}, {QMessageBox::Ok, QT_TR_NOOP("OK"), "accept"}, {QMessageBox::Yes, QT_TR_NOOP("Yes"), "accept"},
        {QMessageBox::Discard, QT_TR_NOOP("Discard"), "destructive"}, {QMessageBox::No, QT_TR_NOOP("No"), "reject"}, {QMessageBox::Close, QT_TR_NOOP("Close"), "reject"},
        {QMessageBox::Cancel, QT_TR_NOOP("Cancel"), "reject"}};
    QVariantList bl;
    for (const auto& b : all) if (buttons & b.b) bl << QVariantMap{{"id", int(b.b)}, {"text", tr(b.text)}, {"role", b.role}, {"default", b.b == def}};
    QVariantMap res = execDialog("MessageDialog", {{"title", title}, {"text", text}, {"details", details}, {"icon", icon}, {"buttons", bl}});
    if (res.contains("button")) return res.value("button").toInt();
    return res.value("accepted").toBool() ? int(QMessageBox::Ok) : int(buttons & QMessageBox::Cancel ? QMessageBox::Cancel : QMessageBox::Close);
}

bool MainWindow::confirm(const QString& title, const QString& text, const QString& okText) {
    QVariantMap res = execDialog("MessageDialog", {{"title", title}, {"text", text}, {"icon", "help"},
        {"buttons", QVariantList{QVariantMap{{"id", int(QMessageBox::Cancel)}, {"text", tr("Cancel")}, {"role", "reject"}}, QVariantMap{{"id", int(QMessageBox::Ok)}, {"text", okText.isEmpty() ? tr("OK") : okText}, {"role", "accept"}, {"default", true}}}}});
    return res.value("button").toInt() == int(QMessageBox::Ok);
}

QString MainWindow::inputText(const QString& title, const QString& label, const QString& text, bool password, bool* ok) {
    QVariantMap res = execDialog("InputDialog", {{"title", title}, {"label", label}, {"text", text}, {"password", password}});
    if (ok) *ok = res.value("accepted").toBool();
    return res.value("text").toString();
}

QStringList MainWindow::openFileNames(const QString& title, const QString& filter, const QString& dir) {
    if (g_fileHook) return g_fileHook("openMany", title, dir);
    return QFileDialog::getOpenFileNames(nullptr, title, dir, filter);
}
QString MainWindow::openFileName(const QString& title, const QString& filter, const QString& dir) {
    if (g_fileHook) { auto l = g_fileHook("open", title, dir); return l.value(0); }
    return QFileDialog::getOpenFileName(nullptr, title, dir, filter);
}
QString MainWindow::saveFileName(const QString& title, const QString& suggested, const QString& filter) {
    if (g_fileHook) { auto l = g_fileHook("save", title, suggested); return l.value(0); }
    QString f = QFileDialog::getSaveFileName(nullptr, title, suggested, filter);
    // a name typed without an extension gets the one of the first file type in the filter ("PDF documents (*.pdf)" -> .pdf)
    static const QRegularExpression ext(QStringLiteral("\\*\\.([A-Za-z0-9]+)"));
    const auto m = ext.match(filter);
    if (!f.isEmpty() && m.hasMatch() && QFileInfo(f).suffix().isEmpty()) f += "." + m.captured(1);
    return f;
}
QString MainWindow::directoryName(const QString& title, const QString& dir) {
    if (g_fileHook) { auto l = g_fileHook("dir", title, dir); return l.value(0); }
    return QFileDialog::getExistingDirectory(nullptr, title, dir);
}

ProgressTask* MainWindow::beginProgress(const QString& title, const QString& text, bool cancellable) {
    auto* t = new ProgressTask(this);
    t->m_title = title; t->m_text = text; t->m_cancellable = cancellable;
    m_progress = t;
    emit progressChanged();
    return t;
}
void MainWindow::endProgress(ProgressTask* t) {
    if (t) t->finish();
    if (m_progress == t) { m_progress = nullptr; emit progressChanged(); }
    if (t) t->deleteLater();
}
} // namespace folio

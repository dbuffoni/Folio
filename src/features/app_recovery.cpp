#include "features/app_recovery.h"
#include "features/app_prefs.h"
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include "ui/settings.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QThreadPool>

namespace folio {
namespace {
QThreadPool& writer() { static QThreadPool* p = [] { auto* t = new QThreadPool; t->setMaxThreadCount(1); return t; }(); return *p; }
}

namespace recoveryui {
QString dir() { return recovery::dirFor(settings::dataDir()); }
void waitIdle() { writer().waitForDone(); }

DocumentPage* restore(MainWindow& w, const recovery::Entry& e) {
    const QByteArray bytes = recovery::read(e);
    QString err;
    PdfDoc* d = bytes.isEmpty() ? nullptr : PdfDoc::openData(bytes, {}, &err);
    if (!d) { w.error(QObject::tr("Folio could not restore “%1”.").arg(e.title), err); return nullptr; }
    d->setPath(e.originalPath);
    d->edit(QObject::tr("Restore unsaved changes"), [] {});          // marks the document as modified: closing asks to save
    DocumentPage* p = w.addDocument(d);
    recovery::remove(dir(), e.id);
    if (auto* rc = p->data<RecoveryController>("app-recovery")) rc->snapshotNow();   // the restored state is protected again at once
    return p;
}

void offer(MainWindow& w) {
    const auto entries = recovery::list(dir());
    if (entries.isEmpty()) return;
    QStringList names;
    for (const auto& e : entries) names << QStringLiteral("• %1 (%2)").arg(e.title.isEmpty() ? QObject::tr("Untitled") : e.title, e.saved.toString(Qt::TextDate));
    QMessageBox mb(QMessageBox::Question, QObject::tr("Restore unsaved changes"),
                   QObject::tr("Folio found unsaved changes from a previous session:") + "\n\n" + names.join('\n'), QMessageBox::NoButton, &w);
    auto* restoreBtn = mb.addButton(QObject::tr("Restore"), QMessageBox::AcceptRole);
    auto* discard = mb.addButton(QObject::tr("Discard"), QMessageBox::DestructiveRole);
    mb.addButton(QObject::tr("Ask me later"), QMessageBox::RejectRole);
    mb.setDefaultButton(restoreBtn);
    mb.exec();
    if (mb.clickedButton() == restoreBtn) { for (const auto& e : entries) restore(w, e); }
    else if (mb.clickedButton() == discard) { for (const auto& e : entries) recovery::remove(dir(), e.id); }
}
}

RecoveryController::RecoveryController(DocumentPage* page) : QObject(page), m_page(page), m_id(recovery::newId()) {
    setObjectName("app-recovery");
    m_timer.setSingleShot(false);
    setInterval(prefs::recoveryInterval());
    connect(&m_timer, &QTimer::timeout, this, &RecoveryController::snapshotNow);
    connect(page->doc(), &PdfDoc::dirtyChanged, this, &RecoveryController::onDirty);
    if (page->doc()->isDirty()) onDirty(true);
}

void RecoveryController::setInterval(int s) { m_timer.setInterval(std::max(1, s) * 1000); if (m_timer.isActive()) m_timer.start(); }

void RecoveryController::onDirty(bool dirty) {
    if (dirty) { setInterval(prefs::recoveryInterval()); m_timer.start(); }
    else { m_timer.stop(); discard(); }
}

void RecoveryController::snapshotNow() {
    PdfDoc* d = m_page->doc();
    if (!d->isDirty() || d->generation() == m_lastGen) return;
    SaveOptions o; o.compress = false; o.garbage = false;          // fast: a plain serialisation, like an undo snapshot
    const QByteArray bytes = d->toBytes(o);
    if (bytes.isEmpty()) return;
    m_lastGen = d->generation();
    const QString dir = recoveryui::dir(), id = m_id, path = d->path(), title = m_page->title().remove(QStringLiteral(" \u25CF"));
    writer().start([=] { recovery::write(dir, id, bytes, path, title); });   // file I/O off the GUI thread
    ++m_written;
}

void RecoveryController::discard() {
    m_lastGen = 0;
    const QString dir = recoveryui::dir(), id = m_id;
    writer().start([=] { recovery::remove(dir, id); });             // queued behind any pending write
}

class AppRecovery : public Feature {
public:
    const char* id() const override { return "app-recovery"; }
    void install(MainWindow& w) override {
        QObject::connect(qApp, &QCoreApplication::aboutToQuit, &w, [] { recoveryui::waitIdle(); });   // queued discards/writes must reach the disk
        QObject::connect(&w, &MainWindow::documentClosing, &w, [](DocumentPage* p) {
            // the user closed it (saved or discarded): the snapshot is no longer needed
            if (auto* rc = p->data<RecoveryController>("app-recovery")) rc->discard();
        });
        if (prefs::interactiveStartup())
            QTimer::singleShot(300, &w, [&w] { recoveryui::offer(w); });
    }
    void documentOpened(DocumentPage& p) override { p.setData("app-recovery", new RecoveryController(&p)); }
};
FOLIO_FEATURE(AppRecovery)
} // namespace folio

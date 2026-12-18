// Reload when the file changes on disk (FR-APP-08): a document open in Folio that another program rewrites is offered a
// reload. Our own saves are not reported (the stamp is refreshed after every save), and the question is asked once per change.
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QPointer>
#include <QTimer>

namespace folio {
namespace {
struct Stamp { qint64 mtime = 0, size = 0; bool operator==(const Stamp& o) const { return mtime == o.mtime && size == o.size; } };
Stamp stampOf(const QString& path) { const QFileInfo fi(path); return {fi.lastModified().toMSecsSinceEpoch(), fi.size()}; }
}

class AppWatch : public Feature {
public:
    const char* id() const override { return "app-watch"; }
    void install(MainWindow& w) override {
        m_w = &w;
        m_watcher = new QFileSystemWatcher(&w);
        m_debounce = new QTimer(&w);
        m_debounce->setSingleShot(true);
        m_debounce->setInterval(500);
        QObject::connect(m_watcher, &QFileSystemWatcher::fileChanged, &w, [this](const QString& path) { m_changed.insert(path); m_debounce->start(); });
        QObject::connect(m_debounce, &QTimer::timeout, &w, [this] { check(); });
        QObject::connect(&w, &MainWindow::documentOpened, &w, [this](DocumentPage* p) { track(p); });
        QObject::connect(&w, &MainWindow::tabsChanged, &w, [this] { refreshStamps(); });   // after a save the file on disk is ours
    }
    void documentOpened(DocumentPage&) override {}
private:
    void track(DocumentPage* p) {
        const QString path = p->doc()->path();
        if (path.isEmpty() || !QFileInfo::exists(path)) return;
        m_stamps[path] = stampOf(path);
        if (!m_watcher->files().contains(path)) m_watcher->addPath(path);
    }
    void refreshStamps() {
        QStringList open;
        for (auto* p : m_w->pages()) {
            const QString path = p->doc()->path();
            if (path.isEmpty()) continue;
            open << path;
            if (!m_pending.contains(path) && QFileInfo::exists(path)) m_stamps[path] = stampOf(path);
            if (!m_watcher->files().contains(path) && QFileInfo::exists(path)) m_watcher->addPath(path);
        }
        for (const QString& f : m_watcher->files()) if (!open.contains(f)) m_watcher->removePath(f);
    }
    void check() {
        const QSet<QString> changed = std::exchange(m_changed, {});
        for (const QString& path : changed) {
            if (QFileInfo::exists(path) && !m_watcher->files().contains(path)) m_watcher->addPath(path);   // replaced by rename: watch the new file
            DocumentPage* page = nullptr;
            for (auto* p : m_w->pages()) if (p->doc()->path() == path) page = p;
            if (!page || !QFileInfo::exists(path) || stampOf(path) == m_stamps.value(path) || m_pending.contains(path)) continue;
            m_pending.insert(path);
            const QString name = QFileInfo(path).fileName();
            const bool dirty = page->doc()->isDirty();
            const QString text = dirty ? tr("“%1” was changed by another program. Reloading discards your unsaved changes in Folio.").arg(name)
                                       : tr("“%1” was changed by another program. Reload it?").arg(name);
            QPointer<DocumentPage> guard(page);
            const bool yes = m_w->confirm(tr("File changed on disk"), text, tr("Reload"));
            m_pending.remove(path);
            m_stamps[path] = stampOf(path);                  // ask once per change, whatever the answer
            if (yes && guard) {
                m_w->closeDocument(guard, false);
                m_w->openFile(path);                         // page and zoom come back with the session
            }
        }
    }
    static QString tr(const char* s) { return QObject::tr(s); }
    MainWindow* m_w = nullptr;
    QFileSystemWatcher* m_watcher = nullptr;
    QTimer* m_debounce = nullptr;
    QSet<QString> m_changed, m_pending;
    QHash<QString, Stamp> m_stamps;
};
FOLIO_FEATURE(AppWatch)
} // namespace folio

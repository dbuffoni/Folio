// Links in the page: pointing-hand cursor, internal jumps with destination, confirmed external links.
#include "features/view_links.h"
#include "ui/feature.h"
#include "ui/icons.h"
#include "ui/mainwindow.h"
#include "ui/perf.h"
#include <QDesktopServices>
#include <QHash>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPointer>
#include <QPushButton>
#include <QTimer>

namespace folio::links {
namespace {
std::function<bool(const QString&)> g_confirm;
std::function<void(const QUrl&)> g_open;
}
void setConfirmHook(std::function<bool(const QString&)> f) { g_confirm = std::move(f); }
void setOpenHook(std::function<void(const QUrl&)> f) { g_open = std::move(f); }

bool schemeAllowed(const QUrl& u) {
    static const QStringList ok = {"http", "https", "mailto", "ftp", "ftps"};
    return u.isValid() && ok.contains(u.scheme().toLower());
}

bool confirmAndOpen(QWidget* parent, const QString& uri) {
    const QUrl url = QUrl::fromUserInput(uri);
    const QUrl parsed(uri);
    if (!parsed.isValid() || parsed.scheme().isEmpty() || !schemeAllowed(parsed)) {
        if (auto* mw = qobject_cast<MainWindow*>(parent ? parent->window() : nullptr)) mw->toast(QObject::tr("Folio does not open links of this type."));
        return false;
    }
    bool ok;
    if (g_confirm) ok = g_confirm(uri);
    else {
        const QString shown = parsed.scheme() == "mailto" ? parsed.path() : (parsed.host().isEmpty() ? uri : parsed.host());
        QMessageBox mb(QMessageBox::Question, QObject::tr("Open link"), QObject::tr("Open %1?").arg(shown), QMessageBox::NoButton, parent);
        mb.setInformativeText(uri.toHtmlEscaped());
        mb.setTextFormat(Qt::PlainText);
        QPushButton* open = mb.addButton(QObject::tr("Open"), QMessageBox::AcceptRole);
        mb.addButton(QMessageBox::Cancel);
        mb.setDefaultButton(QMessageBox::Cancel);
        mb.exec();
        ok = mb.clickedButton() == static_cast<QAbstractButton*>(open);
    }
    if (!ok) return false;
    if (g_open) g_open(parsed); else QDesktopServices::openUrl(parsed);
    Q_UNUSED(url)
    return true;
}
}

namespace folio {
namespace {
class LinkOverlay : public Overlay {
public:
    LinkOverlay(DocumentPage* p) : Overlay(p->view()), m_page(p) {
        // refresh the link cache for visible pages shortly after scrolling stops: never on the scroll/mouse path
        m_idle.setSingleShot(true); m_idle.setInterval(60);
        connect(&m_idle, &QTimer::timeout, this, [this] { for (int pg : m_page->view()->visiblePages()) linksFor(pg, false); });
        connect(p->view(), &DocView::viewChanged, &m_idle, qOverload<>(&QTimer::start));
        connect(p->view(), &DocView::layoutChanged, &m_idle, qOverload<>(&QTimer::start));
        m_idle.start();
    }
    bool active() const { return m_page->mode() == Mode::View && !m_page->view()->tool(); }

    bool mousePress(DocView&, const PageHit& h, QMouseEvent* e) override {
        if (!active() || e->button() != Qt::LeftButton || !h.valid()) return false;
        const LinkInfo* l = find(h, true);
        if (!l) return false;
        m_pressed = *l; m_pressPos = e->position(); m_isPressed = true;
        return true;
    }
    bool mouseMove(DocView&, const PageHit&, QMouseEvent*) override { return false; }
    bool mouseRelease(DocView&, const PageHit& h, QMouseEvent* e) override {
        if (!m_isPressed) return false;
        m_isPressed = false;
        if ((e->position() - m_pressPos).manhattanLength() > 6) return true;
        const LinkInfo* l = find(h, false);
        if (l && l->rect == m_pressed.rect) activate(*l);
        return true;
    }
    QCursor cursorAt(DocView&, const PageHit& h) override {
        if (!active() || !h.valid() || !find(h, false)) return {};
        return QCursor(Qt::PointingHandCursor);
    }
    void activate(const LinkInfo& l) {
        perf::LatencyMeter::instance().begin("mouse");
        DocView* v = m_page->view();
        if (l.page >= 0 && l.page < v->pageCount()) { v->goToPage(l.page, l.dest); return; }
        if (!l.uri.isEmpty()) {
            if (l.uri.startsWith('#') || (!l.external() && l.page < 0)) { int n = m_page->doc()->resolveLinkPage(l.uri); if (n >= 0) { v->goToPage(n); return; } }
            const QString uri = l.uri;
            QPointer<DocumentPage> pg = m_page;
            QTimer::singleShot(0, v, [pg, uri] { if (pg) links::confirmAndOpen(pg->view(), uri); });   // never inside the mouse handler
        }
    }
    const QVector<LinkInfo>& linksFor(int page, bool) {
        const quint64 gen = m_page->doc()->generation();
        if (gen != m_gen) { m_cache.clear(); m_gen = gen; }
        auto it = m_cache.constFind(page);
        if (it != m_cache.constEnd()) return *it;
        QVector<LinkInfo> ls;
        try { ls = m_page->doc()->links(page); } catch (const std::exception&) {}
        return *m_cache.insert(page, ls);
    }
    const LinkInfo* find(const PageHit& h, bool loadNow) {
        if (!loadNow && (m_gen != m_page->doc()->generation() || !m_cache.contains(h.page))) return nullptr;   // not loaded yet: cursor logic never calls MuPDF
        const auto& ls = linksFor(h.page, loadNow);
        for (int i = int(ls.size()) - 1; i >= 0; --i) if (ls[i].rect.contains(h.pt)) return &ls[i];
        return nullptr;
    }
private:
    DocumentPage* m_page;
    QHash<int, QVector<LinkInfo>> m_cache;
    quint64 m_gen = 0;
    QTimer m_idle;
    LinkInfo m_pressed; QPointF m_pressPos; bool m_isPressed = false;
};

class ViewLinks : public Feature {
public:
    const char* id() const override { return "view-links"; }
    void documentOpened(DocumentPage& p) override {
        QPointer<DocumentPage> pg(&p);
        // added after every other feature's overlays so link clicks win over text selection
        QTimer::singleShot(0, &p, [pg] { if (!pg) return; auto* o = new LinkOverlay(pg); pg->view()->addOverlay(o); pg->setData("view-links", o); });
    }
};
FOLIO_FEATURE(ViewLinks)
} // namespace
} // namespace folio

#include "ui/documentpage.h"
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include <QFileInfo>
#include <QQmlEngine>

namespace folio {
QUrl qmlUrl(const QString& rel) { return QUrl(QStringLiteral("qrc:/qt/qml/Folio/Ui/") + rel + (rel.endsWith(QLatin1String(".qml")) ? QString() : QStringLiteral(".qml"))); }

static QVariantMap panelMap(const QString& id, const QString& title, const QString& icon, const QUrl& url, QObject* c) {
    return {{"id", id}, {"title", title}, {"icon", icon}, {"url", url}, {"controller", QVariant::fromValue<QObject*>(c)}};
}

DocumentPage::DocumentPage(PdfDoc* doc, MainWindow* win) : QObject(win), m_doc(doc), m_win(win) {
    doc->setParent(this);
    m_perm = doc->permissions();
    m_signed = doc->info().hasSignatures;
    m_repaired = doc->wasRepaired();
    m_view = new DocView(doc);
    m_view->setParent(this);
    QQmlEngine::setObjectOwnership(m_view, QQmlEngine::CppOwnership);
    connect(doc, &PdfDoc::dirtyChanged, this, &DocumentPage::titleChanged);
    connect(doc, &PdfDoc::changed, this, &DocumentPage::undoChanged);
    for (Feature* f : FeatureRegistry::all()) f->documentOpened(*this);
}

QString DocumentPage::lockText() const {
    if (!m_perm.restricted) return {};
    QStringList no;
    if (!m_perm.print) no << tr("printing");
    if (!m_perm.copy) no << tr("copying text");
    if (!m_perm.edit) no << tr("editing");
    if (!m_perm.annotate) no << tr("adding comments");
    return tr("Protected file: %1 not allowed by its owner").arg(no.join(QStringLiteral(", ")));
}

DocumentPage::~DocumentPage() {
    for (Feature* f : FeatureRegistry::all()) f->documentClosing(*this);
    delete m_view;   // stops render jobs before the document goes away
    m_view = nullptr;
}

QString DocumentPage::title() const {
    QString t = m_doc->path().isEmpty() ? tr("Untitled") : QFileInfo(m_doc->path()).fileName();
    return t;
}
bool DocumentPage::dirty() const { return m_doc->isDirty(); }

void DocumentPage::setMode(Mode m) {
    if (m == m_mode) return;
    m_mode = m;
    emit modeChanged(m);
}

void DocumentPage::addModeCanvas(Mode m, const QUrl& qml, QObject* c) {
    m_modeCanvas[m] = {QString(), QString(), QString(), qml, c};
    emit modeChanged(m_mode);
}
QVariantMap DocumentPage::modeCanvasInfo() const {
    auto it = m_modeCanvas.constFind(m_mode);
    if (it == m_modeCanvas.constEnd()) return {};
    return panelMap({}, {}, {}, it->url, it->controller);
}

int DocumentPage::addSidebarTab(const QString& id, const QString& title, const QString& icon, const QUrl& qml, QObject* c) {
    m_tabsList.append({id, title, icon, qml, c});
    m_sideTabs.append(panelMap(id, title, icon, qml, c));
    if (m_sideCurrent.isEmpty()) m_sideCurrent = id;
    emit panelsChanged();
    return m_sideTabs.size() - 1;
}
void DocumentPage::showSidebarTab(const QString& id) {
    for (const auto& t : m_tabsList) if (t.id == id) { m_sideCurrent = id; m_sideVisible = true; emit panelsChanged(); return; }
}
QObject* DocumentPage::sidebarController(const QString& id) const {
    for (const auto& t : m_tabsList) if (t.id == id) return t.controller;
    return nullptr;
}
void DocumentPage::setSidebarVisible(bool v) { if (v == m_sideVisible) return; m_sideVisible = v; emit panelsChanged(); }

void DocumentPage::addInspector(const QString& id, const QString& title, const QUrl& qml, QObject* c) { m_insp[id] = {id, title, {}, qml, c}; }
void DocumentPage::showInspector(const QString& id) {
    if (!m_insp.contains(id)) return;
    m_inspectorId = id;
    emit inspectorChanged(id);
}
void DocumentPage::hideInspector() { m_inspectorId.clear(); emit inspectorChanged({}); }
QVariantMap DocumentPage::inspectorInfo() const {
    auto it = m_insp.constFind(m_inspectorId);
    if (it == m_insp.constEnd()) return {};
    return panelMap(it->id, it->title, {}, it->url, it->controller);
}

void DocumentPage::addCanvasItem(const QString& id, const QUrl& qml, QObject* c, const QList<int>& modes) {
    QVariantList ml; for (int m : modes) ml << m;
    m_canvasItems << QVariantMap{{"id", id}, {"url", qml}, {"controller", QVariant::fromValue<QObject*>(c)}, {"modes", ml}};
    emit panelsChanged();
}

void DocumentPage::setData(const QString& key, QObject* o) { m_data[key] = o; }
void DocumentPage::applyViewState(int page, double zoom) {
    if (zoom > 0) m_view->setZoom(zoom);
    if (page > 0) m_view->goToPage(page);
}
} // namespace folio

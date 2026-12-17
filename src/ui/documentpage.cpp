#include "ui/documentpage.h"
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include <QFileInfo>
#include <QHBoxLayout>

namespace folio {
DocumentPage::DocumentPage(PdfDoc* doc, MainWindow* win) : QWidget(win), m_doc(doc), m_win(win) {
    doc->setParent(this);
    auto* lay = new QHBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    m_split = new QSplitter(Qt::Horizontal, this);
    m_split->setChildrenCollapsible(false);
    lay->addWidget(m_split);
    m_sidebar = new QTabWidget(m_split);
    m_sidebar->setTabPosition(QTabWidget::West);
    m_sidebar->setDocumentMode(true);
    m_sidebar->setMinimumWidth(150);
    m_canvas = new QStackedWidget(m_split);
    m_view = new DocView(doc, m_canvas);
    m_canvas->addWidget(m_view);
    m_inspector = new QStackedWidget(m_split);
    m_inspector->setMinimumWidth(240);
    m_inspector->hide();
    m_split->addWidget(m_sidebar);
    m_split->addWidget(m_canvas);
    m_split->addWidget(m_inspector);
    m_split->setStretchFactor(0, 0);
    m_split->setStretchFactor(1, 1);
    m_split->setStretchFactor(2, 0);
    m_split->setSizes({220, 900, 280});
    connect(doc, &PdfDoc::dirtyChanged, this, &DocumentPage::titleChanged);
    for (Feature* f : FeatureRegistry::all()) f->documentOpened(*this);
    m_sidebar->setVisible(m_sidebar->count() > 0);
}

DocumentPage::~DocumentPage() {
    for (Feature* f : FeatureRegistry::all()) f->documentClosing(*this);
    delete m_view;   // stops render jobs before the document goes away
    m_view = nullptr;
}

QString DocumentPage::title() const {
    QString t = m_doc->path().isEmpty() ? tr("Untitled") : QFileInfo(m_doc->path()).fileName();
    return m_doc->isDirty() ? t + QStringLiteral(" \u25CF") : t;
}

void DocumentPage::setMode(Mode m) {
    if (m == m_mode) return;
    m_mode = m;
    QWidget* w = m_modeCanvas.value(m);
    m_canvas->setCurrentWidget(w ? w : m_view);
    emit modeChanged(m);
}
void DocumentPage::addModeCanvas(Mode m, QWidget* w) {
    m_modeCanvas[m] = w;
    m_canvas->addWidget(w);
    if (m == m_mode) m_canvas->setCurrentWidget(w);
}

int DocumentPage::addSidebarTab(const QString& id, QWidget* w, const QIcon& icon, const QString& title) {
    m_sideTabs[id] = w;
    int i = m_sidebar->addTab(w, icon, QString());
    m_sidebar->setTabToolTip(i, title);
    m_sidebar->setVisible(true);
    return i;
}
void DocumentPage::showSidebarTab(const QString& id) { if (auto* w = m_sideTabs.value(id)) { m_sidebar->setCurrentWidget(w); m_sidebar->show(); } }
QWidget* DocumentPage::sidebarTab(const QString& id) const { return m_sideTabs.value(id); }
void DocumentPage::setSidebarVisible(bool v) { m_sidebar->setVisible(v && m_sidebar->count() > 0); }
bool DocumentPage::sidebarVisible() const { return !m_sidebar->isHidden(); }

void DocumentPage::addInspector(const QString& id, QWidget* w) { m_insp[id] = w; m_inspector->addWidget(w); }
void DocumentPage::showInspector(const QString& id) {
    QWidget* w = m_insp.value(id);
    if (!w) return;
    m_inspector->setCurrentWidget(w);
    m_inspector->show();
    m_inspectorId = id;
    emit inspectorChanged(id);
}
void DocumentPage::hideInspector() { m_inspector->hide(); m_inspectorId.clear(); emit inspectorChanged({}); }
void DocumentPage::setData(const QString& key, QObject* o) { m_data[key] = o; }
void DocumentPage::applyViewState(int page, double zoom) {
    if (zoom > 0) m_view->setZoom(zoom);
    if (page > 0) m_view->goToPage(page);
}
} // namespace folio

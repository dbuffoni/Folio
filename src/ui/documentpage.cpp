#include "ui/documentpage.h"
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include <QFileInfo>
#include <QTabBar>
#include <QButtonGroup>
#include <QToolButton>
#include <QVBoxLayout>
#include <QHBoxLayout>

namespace folio {
// Sidebar: a slim rail of icon buttons (never rotated, unlike QTabBar::West) next to the page of the chosen tool.
class Sidebar : public QWidget {
public:
    explicit Sidebar(QWidget* parent) : QWidget(parent) {
        setObjectName("sidebar");
        auto* lay = new QHBoxLayout(this);
        lay->setContentsMargins(0, 0, 0, 0); lay->setSpacing(0);
        m_rail = new QWidget(this); m_rail->setObjectName("sidebar-rail"); m_rail->setAttribute(Qt::WA_StyledBackground); m_rail->setFixedWidth(44);
        m_railLay = new QVBoxLayout(m_rail); m_railLay->setContentsMargins(4, 8, 4, 8); m_railLay->setSpacing(4); m_railLay->addStretch(1);
        m_stack = new QStackedWidget(this);
        lay->addWidget(m_rail); lay->addWidget(m_stack, 1);
        m_group.setExclusive(true);
    }
    int addTab(QWidget* w, const QIcon& icon, const QString& tip) {
        auto* b = new QToolButton(m_rail);
        b->setObjectName("sidebar-tab"); b->setCheckable(true); b->setIcon(icon); b->setIconSize(QSize(20, 20));
        b->setToolTip(tip); b->setAccessibleName(tip); b->setFixedSize(36, 36); b->setAutoRaise(true); b->setCursor(Qt::PointingHandCursor);
        m_railLay->insertWidget(m_railLay->count() - 1, b);
        m_group.addButton(b);
        const int i = m_stack->addWidget(w);
        QObject::connect(b, &QToolButton::clicked, m_stack, [this, w] { m_stack->setCurrentWidget(w); });
        if (i == 0) { b->setChecked(true); }
        m_buttons << b;
        return i;
    }
    int count() const { return m_stack->count(); }
    void setCurrentWidget(QWidget* w) { m_stack->setCurrentWidget(w); const int i = m_stack->indexOf(w); if (i >= 0 && i < m_buttons.size()) m_buttons[i]->setChecked(true); }
private:
    QWidget* m_rail; QVBoxLayout* m_railLay; QStackedWidget* m_stack; QButtonGroup m_group; QList<QToolButton*> m_buttons;
};

DocumentPage::DocumentPage(PdfDoc* doc, MainWindow* win) : QWidget(win), m_doc(doc), m_win(win) {
    doc->setParent(this);
    auto* lay = new QHBoxLayout(this);
    lay->setContentsMargins(0, 0, 0, 0);
    m_split = new QSplitter(Qt::Horizontal, this);
    m_split->setChildrenCollapsible(false);
    lay->addWidget(m_split);
    m_sidebar = new Sidebar(m_split);
    m_sidebar->setMinimumWidth(150);
    m_canvas = new QStackedWidget(m_split);
    m_view = new DocView(doc, m_canvas);
    m_canvas->addWidget(m_view);
    m_inspector = new QStackedWidget(m_split);
    m_inspector->setMinimumWidth(230);
    m_inspector->hide();
    m_split->addWidget(m_sidebar);
    m_split->addWidget(m_canvas);
    m_split->addWidget(m_inspector);
    m_split->setStretchFactor(0, 0);
    m_split->setStretchFactor(1, 1);
    m_split->setStretchFactor(2, 0);
    m_split->setHandleWidth(1);
    m_split->setSizes({230, 900, 260});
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
    int i = m_sidebar->addTab(w, icon, title);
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

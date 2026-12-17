// Placing signatures, initials and stamps (FR-STM-03/04/05/08): ghost follows the pointer, click drops it, handles
// move / resize (aspect locked) / rotate, arrows nudge, Enter confirms, Esc cancels; optional apply to more pages.
#include "features/fill_ctl.h"
#include "ui/perf.h"
#include <QApplication>
#include <QComboBox>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QTransform>
#include <cmath>

namespace folio::fillsign {
using sign::Place;

struct PlaceTool::Ui { QComboBox* scope; QLineEdit* pages; QPushButton *ok, *cancel; QLabel* hint; };

PlaceTool::PlaceTool(DocumentPage* p) : Overlay(p), m_page(p), m_view(p->view()) { buildBar(); }
PlaceTool::~PlaceTool() { delete m_ui; }

void PlaceTool::buildBar() {
    m_ui = new Ui;
    m_bar = new QFrame(m_view->viewport());
    m_bar->setObjectName("sign-bar");
    m_bar->setFrameShape(QFrame::StyledPanel);
    m_bar->setAutoFillBackground(true);
    auto* l = new QHBoxLayout(m_bar);
    l->setContentsMargins(8, 4, 8, 4);
    m_ui->hint = new QLabel(tr("Drag to move, corners resize, top handle rotates. Enter places, Esc cancels."));
    m_ui->scope = new QComboBox;
    m_ui->scope->setObjectName("sign-scope");
    m_ui->scope->addItems({tr("This page"), tr("Every page"), tr("Pages\u2026"), tr("All pages")});
    m_ui->scope->setToolTip(tr("Apply to more pages (position-matched)"));
    m_ui->pages = new QLineEdit;
    m_ui->pages->setObjectName("sign-pages");
    m_ui->pages->setPlaceholderText(tr("1,3,5-7"));
    m_ui->pages->setMaximumWidth(120);
    m_ui->pages->hide();
    m_ui->ok = new QPushButton(tr("Place"));
    m_ui->ok->setObjectName("sign-ok");
    m_ui->cancel = new QPushButton(tr("Cancel"));
    l->addWidget(m_ui->hint, 1);
    l->addWidget(m_ui->scope);
    l->addWidget(m_ui->pages);
    l->addWidget(m_ui->ok);
    l->addWidget(m_ui->cancel);
    m_bar->hide();
    connect(m_ui->scope, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int i) {
        m_ui->pages->setVisible(i == 2);
        setScope(Scope(i), m_ui->pages->text());
    });
    connect(m_ui->pages, &QLineEdit::textChanged, this, [this](const QString& t) { setScope(Scope::PageList, t); });
    connect(m_ui->ok, &QPushButton::clicked, this, [this] { confirm(); });
    connect(m_ui->cancel, &QPushButton::clicked, this, [this] { cancel(); });
    m_view->viewport()->installEventFilter(this);
}

void PlaceTool::showBar(bool on) {
    if (on) {
        m_bar->adjustSize();
        m_bar->setGeometry(8, m_view->viewport()->height() - m_bar->sizeHint().height() - 8, m_view->viewport()->width() - 16, m_bar->sizeHint().height());
        m_bar->show(); m_bar->raise();
    } else m_bar->hide();
}

void PlaceTool::begin(const sign::Art& art, const QString& name, const QString& contents, sign::Kind kind) {
    m_art = art;
    m_img = sign::rasterize(art, 3);
    m_name = name; m_contents = contents; m_kind = kind;
    m_active = true; m_placed = false;
    m_scope = Scope::ThisPage; m_pageList.clear();
    m_ui->scope->setCurrentIndex(0);
    m_ghostPage = -1;
    m_place = Place();
    // default size from the page's predominant text size (computed once here, never in a mouse handler)
    double body = 12;
    try { body = sign::predominantTextSize(*m_page->doc(), m_view->currentPage()); } catch (...) {}
    double pct = settings_percent();
    m_height = sign::defaultHeight(kind, body, pct);
    showBar(false);
    m_view->viewport()->update();
}

void PlaceTool::setScope(Scope s, const QString& pages) {
    m_scope = s; m_pageList = pages;
    m_view->viewport()->update();
}

QList<Place> PlaceTool::targets() const {
    QList<Place> out;
    if (!m_placed) return out;
    PdfDoc* d = m_page->doc();
    QSizeF base = d->pageSize(m_place.page);
    auto onPage = [&](int pg) {
        Place p = m_place; p.page = pg;
        QSizeF sz = d->pageSize(pg);
        // position-matched: the same relative centre on every page, the same size
        QPointF c(m_place.rect.center().x() / base.width() * sz.width(), m_place.rect.center().y() / base.height() * sz.height());
        p.rect = QRectF(c.x() - m_place.rect.width() / 2, c.y() - m_place.rect.height() / 2, m_place.rect.width(), m_place.rect.height());
        p.rect.moveLeft(std::clamp(p.rect.left(), 0.0, std::max(0.0, sz.width() - p.rect.width())));
        p.rect.moveTop(std::clamp(p.rect.top(), 0.0, std::max(0.0, sz.height() - p.rect.height())));
        return p;
    };
    switch (m_scope) {
    case Scope::ThisPage: out << m_place; break;
    case Scope::EveryPage: case Scope::AllPages: for (int i = 0; i < d->pageCount(); ++i) out << (i == m_place.page ? m_place : onPage(i)); break;
    case Scope::PageList: {
        auto l = sign::parsePageList(m_pageList, d->pageCount());
        if (!l.contains(m_place.page)) { /* the current page is always included */ out << m_place; }
        for (int i : l) out << (i == m_place.page ? m_place : onPage(i));
        break;
    }
    }
    return out;
}

void PlaceTool::dropAt(int page, const QPointF& pt) {
    if (!m_active) return;
    QSizeF ps = m_page->doc()->pageSize(page);
    m_place.page = page;
    m_place.rect = sign::rectAround(m_art.size, m_height, pt, ps);
    m_place.rotation = 0;
    m_placed = true;
    showBar(true);
    m_view->setFocus();
    m_view->viewport()->update();
}

void PlaceTool::confirm() {
    if (!m_active || !m_placed) return;
    auto tg = targets();
    QString label = m_name == "Signature" ? tr("Place signature") : m_name == "Initials" ? tr("Place initials") : m_name == "Date" ? tr("Insert date") : tr("Place stamp");
    try { sign::placeStamps(*m_page->doc(), m_art, tg, m_name, m_contents, label); }
    catch (const std::exception& e) { m_page->window()->error(tr("The item could not be placed."), e.what()); return; }
    m_active = false; m_placed = false;
    showBar(false);
    if (auto* c = controller(m_page)) c->stopTools();
    emit finished(true);
}
void PlaceTool::cancel() {
    if (!m_active) return;
    m_active = false; m_placed = false;
    showBar(false);
    m_view->viewport()->update();
    if (auto* c = controller(m_page)) if (m_view->tool() == this) c->stopTools();
    emit finished(false);
}

namespace {
QPointF rotated(const QPointF& p, const QPointF& c, double deg) { return QTransform().translate(c.x(), c.y()).rotate(deg).translate(-c.x(), -c.y()).map(p); }
}

void PlaceTool::paintPage(QPainter& p, DocView& v, int page) {
    if (v.tool() != this || !m_active) return;
    QColor hi = QApplication::palette().color(QPalette::Highlight);
    double z = v.zoom();
    auto drawArt = [&](const Place& pl, double opacity) {
        p.save();
        p.setOpacity(opacity);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.translate(pl.rect.center()); p.rotate(pl.rotation);
        p.drawImage(QRectF(-pl.rect.width() / 2, -pl.rect.height() / 2, pl.rect.width(), pl.rect.height()), m_img);
        p.restore();
    };
    if (!m_placed) {
        if (m_ghostPage == page) {
            Place g; g.page = page; g.rect = sign::rectAround(m_art.size, m_height, m_ghost, m_page->doc()->pageSize(page));
            drawArt(g, 0.55);
        }
        return;
    }
    for (const auto& t : targets()) if (t.page == page && t.page != m_place.page) { drawArt(t, 0.35); p.setPen(QPen(hi, 0, Qt::DotLine)); p.setBrush(Qt::NoBrush); p.drawRect(t.rect); }
    if (page != m_place.page) return;
    drawArt(m_place, 1.0);
    QPointF c = m_place.rect.center();
    p.setPen(QPen(hi, 1.5 / z)); p.setBrush(Qt::NoBrush);
    QPolygonF poly;
    for (QPointF q : {m_place.rect.topLeft(), m_place.rect.topRight(), m_place.rect.bottomRight(), m_place.rect.bottomLeft()}) poly << rotated(q, c, m_place.rotation);
    p.drawPolygon(poly);
    double hs = 7 / z;
    p.setBrush(QApplication::palette().color(QPalette::Base));
    for (const auto& q : poly) p.drawRect(QRectF(q.x() - hs / 2, q.y() - hs / 2, hs, hs));
    QPointF top = rotated(QPointF(c.x(), m_place.rect.top() - 18 / z), c, m_place.rotation);
    QPointF topMid = rotated(QPointF(c.x(), m_place.rect.top()), c, m_place.rotation);
    p.drawLine(topMid, top);
    p.drawEllipse(top, hs / 2 + 1 / z, hs / 2 + 1 / z);
}

int PlaceTool::handleAt(const PageHit& h) const {
    if (!m_placed || h.page != m_place.page) return 0;
    double z = m_view->zoom(), tol = 8 / z;
    QPointF c = m_place.rect.center();
    QPointF top = rotated(QPointF(c.x(), m_place.rect.top() - 18 / z), c, m_place.rotation);
    if (QLineF(top, h.pt).length() <= tol) return 100;
    QPointF corners[4] = {m_place.rect.topLeft(), m_place.rect.topRight(), m_place.rect.bottomRight(), m_place.rect.bottomLeft()};
    for (int i = 0; i < 4; ++i) if (QLineF(rotated(corners[i], c, m_place.rotation), h.pt).length() <= tol) return i + 1;
    QPointF local = rotated(h.pt, c, -m_place.rotation);
    if (m_place.rect.contains(local)) return 50;
    return 0;
}

bool PlaceTool::mousePress(DocView&, const PageHit& h, QMouseEvent* e) {
    if (m_view->tool() != this || !m_active || !h.valid() || e->button() != Qt::LeftButton) return false;
    perf::LatencyMeter::instance().begin("mouse");
    if (!m_placed) { dropAt(h.page, h.pt); return true; }
    int hd = handleAt(h);
    if (hd == 0) return true;      // click elsewhere: ignored while a placement is open
    m_anchor = h.pt; m_rect0 = m_place.rect; m_rot0 = m_place.rotation;
    if (hd == 50) m_drag = 1;
    else if (hd == 100) m_drag = 3;
    else { m_drag = 2; m_handle = hd; }
    return true;
}
bool PlaceTool::mouseMove(DocView&, const PageHit& h, QMouseEvent* e) {
    if (m_view->tool() != this || !m_active) return false;
    perf::LatencyMeter::instance().begin("mouse");
    if (!m_placed) {
        if (h.valid()) { m_ghost = h.pt; m_ghostPage = h.page; m_view->viewport()->update(); }
        return false;
    }
    if (!m_drag || !h.valid() || h.page != m_place.page) return m_drag != 0;
    QSizeF ps = m_page->doc()->pageSize(m_place.page);
    QPointF c = m_rect0.center();
    if (m_drag == 1) {
        QRectF r = m_rect0.translated(h.pt - m_anchor);
        r.moveLeft(std::clamp(r.left(), 0.0, std::max(0.0, ps.width() - r.width())));
        r.moveTop(std::clamp(r.top(), 0.0, std::max(0.0, ps.height() - r.height())));
        m_place.rect = r;
    } else if (m_drag == 2) {
        QPointF local = rotated(h.pt, c, -m_rot0);
        double sx = std::abs(local.x() - c.x()) / (m_rect0.width() / 2), sy = std::abs(local.y() - c.y()) / (m_rect0.height() / 2);
        double s = std::clamp(std::max(sx, sy), 0.1, 20.0);
        double w = m_rect0.width() * s, hh = m_rect0.height() * s;
        m_place.rect = QRectF(c.x() - w / 2, c.y() - hh / 2, w, hh);       // aspect locked, centre fixed
    } else if (m_drag == 3) {
        double a = std::atan2(h.pt.y() - c.y(), h.pt.x() - c.x()) * 180.0 / M_PI + 90.0;
        if (e->modifiers() & Qt::ShiftModifier) a = std::round(a / 15.0) * 15.0;
        while (a > 180) a -= 360;
        while (a <= -180) a += 360;
        m_place.rotation = a;
    }
    m_view->viewport()->update();
    return true;
}
bool PlaceTool::mouseRelease(DocView&, const PageHit&, QMouseEvent*) {
    if (m_view->tool() != this || !m_drag) return false;
    m_drag = 0;
    return true;
}
bool PlaceTool::keyPress(DocView&, QKeyEvent* e) {
    if (m_view->tool() != this || !m_active) return false;
    perf::LatencyMeter::instance().begin("key");
    if (e->key() == Qt::Key_Escape) { cancel(); return true; }
    if (!m_placed) return false;
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) { confirm(); return true; }
    double step = (e->modifiers() & Qt::ShiftModifier) ? 10 : 1;
    QPointF d;
    switch (e->key()) { case Qt::Key_Left: d = {-step, 0}; break; case Qt::Key_Right: d = {step, 0}; break; case Qt::Key_Up: d = {0, -step}; break; case Qt::Key_Down: d = {0, step}; break; default: return false; }
    QSizeF ps = m_page->doc()->pageSize(m_place.page);
    QRectF r = m_place.rect.translated(d);
    r.moveLeft(std::clamp(r.left(), 0.0, std::max(0.0, ps.width() - r.width())));
    r.moveTop(std::clamp(r.top(), 0.0, std::max(0.0, ps.height() - r.height())));
    m_place.rect = r;
    return true;
}
QCursor PlaceTool::cursorAt(DocView& v, const PageHit& h) {
    if (v.tool() != this || !m_active) return {};
    if (!m_placed) return QCursor(Qt::CrossCursor);
    int hd = handleAt(h);
    return QCursor(hd == 50 ? Qt::SizeAllCursor : hd == 100 ? Qt::PointingHandCursor : hd ? Qt::SizeFDiagCursor : Qt::ArrowCursor);
}
bool PlaceTool::eventFilter(QObject* o, QEvent* ev) {
    if (o == m_view->viewport() && ev->type() == QEvent::Resize && m_bar->isVisible()) showBar(true);
    return false;
}

} // namespace folio::fillsign

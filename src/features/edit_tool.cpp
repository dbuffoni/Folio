#include "features/edit_tool.h"
#include "core/sec_ops.h"
#include "ui/mainwindow.h"
#include "ui/perf.h"
#include <QApplication>
#include <QFileDialog>
#include <QFileInfo>
#include <QImageReader>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QTimer>
#include <cmath>

namespace folio::edit {

// ------------------------------------------------------------------ style
FontSpec EditStyle::spec() const {
    FontSpec f;
    f.family = fontMode == 2 ? Family::Serif : fontMode == 3 ? Family::Mono : Family::Sans;
    f.bold = bold; f.italic = italic;
    return f;
}
RunStyle EditStyle::toRunStyle() const {
    RunStyle s;
    s.forceFont = fontMode != 0 || bold || italic;
    s.font = spec();
    s.size = size;
    s.color = color;
    return s;
}

InlineEditor::InlineEditor(QWidget* parent, bool multi) : QPlainTextEdit(parent), m_multi(multi) {
    setFrameStyle(QFrame::Box);
    setLineWrapMode(multi ? WidgetWidth : NoWrap);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setAccessibleName(tr("Inline text editor"));
    document()->setDocumentMargin(1);
}
void InlineEditor::keyPressEvent(QKeyEvent* e) {
    if (e->key() == Qt::Key_Escape) { emit cancelled(); return; }
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
        if (!m_multi || (e->modifiers() & Qt::ControlModifier)) { emit commitRequested(); return; }
    }
    QPlainTextEdit::keyPressEvent(e);
}
void InlineEditor::focusOutEvent(QFocusEvent* e) {
    QPlainTextEdit::focusOutEvent(e);
    if (e->reason() != Qt::PopupFocusReason && e->reason() != Qt::ActiveWindowFocusReason) emit commitRequested();
}

EditController::EditController(DocumentPage* p) : QObject(p), m_page(p) {}

// ------------------------------------------------------------------ tool
EditTool::EditTool(EditController* c) : Overlay(c), m_controller(c), m_view(c->page()->view()) {
    m_planTimer = new QTimer(this);
    m_planTimer->setSingleShot(true);
    m_planTimer->setInterval(100);
    connect(m_planTimer, &QTimer::timeout, this, &EditTool::updatePlan);
    connect(c->doc(), &PdfDoc::changed, this, [this] { m_hoverRun = -1; });
}

void EditTool::setKind(Kind k) {
    if (m_editor) cancelEditor();
    if (k != Kind::Image) clearImageSelection();
    m_kind = k;
    m_drag = Drag::None;
    m_hoverRun = -1;
    if (k == Kind::None) { if (m_view->tool() == this) m_view->setTool(nullptr); }
    else {
        if (!m_view->overlays().contains(this)) m_view->addOverlay(this);
        m_view->setTool(this);
        if (k == Kind::Text) for (int p : m_view->visiblePages()) ensureRuns(p);
        if (k == Kind::Redact) m_marksGen.clear();
    }
    m_view->viewport()->update();
    emit kindChanged(k);
}

void EditTool::ensureRuns(int page) {
    PdfDoc* d = m_controller->doc();
    auto& c = m_runs[page];
    if (c.valid && c.gen == d->generation()) return;
    c.runs = textRuns(*d, page);
    c.scanned = c.runs.isEmpty() && looksScanned(*d, page);
    c.gen = d->generation();
    c.valid = true;
}
// never extracts on the input path: schedules the extraction instead
const EditTool::RunCache* EditTool::runsIfReady(int page) {
    PdfDoc* d = m_controller->doc();
    auto it = m_runs.find(page);
    if (it != m_runs.end() && it->valid && it->gen == d->generation()) return &*it;
    QTimer::singleShot(0, this, [this, page] { if (m_kind == Kind::Text) { ensureRuns(page); m_view->updatePage(page); } });
    return nullptr;
}
const QVector<ImageObj>& EditTool::images(int page) {
    PdfDoc* d = m_controller->doc();
    auto& c = m_imgs[page];
    if (!c.valid || c.gen != d->generation()) {
        try { c.imgs = pageImages(*d, page); } catch (...) { c.imgs.clear(); }
        c.gen = d->generation(); c.valid = true;
    }
    return c.imgs;
}
int EditTool::runAt(int page, const QPointF& pt) {
    const RunCache* c = runsIfReady(page);
    if (!c) return -1;
    int best = -1; double bestArea = 1e18;
    for (int i = 0; i < c->runs.size(); ++i) {
        QRectF b = c->runs[i].box.adjusted(-1, -1, 1, 1);
        if (b.contains(pt) && b.width() * b.height() < bestArea) { best = i; bestArea = b.width() * b.height(); }
    }
    return best;
}
QString EditTool::describe(const TextRun& r) const {
    return tr("%1, %2 pt").arg(r.fontName.isEmpty() ? tr("unknown font") : r.fontName).arg(r.size, 0, 'f', 1);
}
void EditTool::setBadge(const QString& s) {
    if (m_controller->badge == s) return;
    m_controller->badge = s;
    emit m_controller->badgeChanged();
}

// ------------------------------------------------------------------ painting
void EditTool::paintPage(QPainter& p, DocView& v, int page) {
    const double sc = v.pageScale();
    p.save();
    if (m_kind == Kind::Text && !m_editor && page == m_hoverPage && m_hoverRun >= 0) {
        auto it = m_runs.constFind(page);
        if (it != m_runs.constEnd() && m_hoverRun < it->runs.size()) {
            const TextRun& r = it->runs[m_hoverRun];
            QColor hc = QApplication::palette().color(QPalette::Highlight);
            p.setPen(QPen(hc, 1.0 / sc));
            p.setBrush(QColor(hc.red(), hc.green(), hc.blue(), 30));
            p.drawRect(r.box.adjusted(-1, -1, 1, 1));
            // badge: font name and size
            QFont f = QApplication::font();
            f.setPixelSize(qMax(9, int(11 / sc)));   // 11 px on screen
            p.setFont(f);
            const QString t = describe(r);
            QRectF tr_ = QFontMetricsF(f).boundingRect(t).adjusted(-3 / sc, -1 / sc, 3 / sc, 1 / sc);
            tr_.moveBottomLeft(r.box.topLeft() - QPointF(0, 1 / sc));
            p.fillRect(tr_, QApplication::palette().color(QPalette::ToolTipBase));
            p.setPen(QApplication::palette().color(QPalette::ToolTipText));
            p.drawText(tr_, Qt::AlignCenter, t);
        }
    }
    if (m_kind == Kind::Redact) {
        PdfDoc* d = m_controller->doc();
        if (m_marksGen.value(page, 0) != d->generation()) {
            // cheap: marks are Redact annotations; the list is cached per generation and refreshed lazily
            const_cast<EditTool*>(this)->m_marks[page] = sec::redactMarks(*d, page);
            const_cast<EditTool*>(this)->m_marksGen[page] = d->generation();
        }
        p.setPen(QPen(Qt::red, 1.0 / sc));
        p.setBrush(QColor(255, 0, 0, 50));
        for (const QRectF& r : m_marks.value(page)) p.drawRect(r);
    }
    if ((m_drag == Drag::Rubber) && page == m_dragPage) {
        QRectF r = QRectF(m_dragStart, m_dragCur).normalized();
        QColor hc = m_kind == Kind::Redact ? QColor(Qt::red) : QApplication::palette().color(QPalette::Highlight);
        p.setPen(QPen(hc, 1.0 / sc, Qt::DashLine));
        p.setBrush(QColor(hc.red(), hc.green(), hc.blue(), 40));
        p.drawRect(r);
    }
    if (m_kind == Kind::Image) {
        QColor hc = QApplication::palette().color(QPalette::Highlight);
        if (page == m_hoverPage && m_hoverRun >= 0 && m_imgIdx != m_hoverRun && m_hoverRun < images(page).size()) {
            p.setPen(QPen(hc, 1.0 / sc, Qt::DotLine)); p.setBrush(Qt::NoBrush);
            p.drawPolygon(images(page)[m_hoverRun].quad);
        }
        if (page == m_imgPage && m_imgIdx >= 0 && m_imgIdx < images(page).size()) {
            const ImageObj& im = images(page)[m_imgIdx];
            QPolygonF q = m_drag != Drag::None && m_drag != Drag::Rubber ? dragDelta(m_dragCur).map(im.quad) : im.quad;
            p.setPen(QPen(hc, 1.5 / sc)); p.setBrush(Qt::NoBrush);
            p.drawPolygon(q);
            const double hs = 4 / sc;
            p.setBrush(QApplication::palette().color(QPalette::Base));
            for (int i = 0; i < 4; ++i) p.drawRect(QRectF(q[i] - QPointF(hs, hs), QSizeF(2 * hs, 2 * hs)));
            QPointF top = (q[2] + q[3]) / 2, c = (q[0] + q[2]) / 2;
            QPointF dir = top - c; double len = std::hypot(dir.x(), dir.y());
            if (len > 0) { QPointF hp = top + dir / len * (18 / sc); p.drawLine(top, hp); p.drawEllipse(hp, hs, hs); }
        }
    }
    p.restore();
}

// handles: 0..3 corners (quad order), 4 rotate, -1 none
int EditTool::handleAt(const ImageObj& im, const QPointF& pt, double sc) const {
    const double tol = 7 / sc;
    for (int i = 0; i < 4; ++i) if (std::hypot(im.quad[i].x() - pt.x(), im.quad[i].y() - pt.y()) < tol) return i;
    QPointF top = (im.quad[2] + im.quad[3]) / 2, c = (im.quad[0] + im.quad[2]) / 2;
    QPointF dir = top - c; double len = std::hypot(dir.x(), dir.y());
    if (len > 0) { QPointF hp = top + dir / len * (18 / sc); if (std::hypot(hp.x() - pt.x(), hp.y() - pt.y()) < tol) return 4; }
    return -1;
}

QTransform EditTool::dragDelta(const QPointF& cur) const {
    const auto& v = m_imgs.value(m_imgPage).imgs;
    if (m_imgIdx < 0 || m_imgIdx >= v.size()) return {};
    const ImageObj& im = v[m_imgIdx];
    if (m_drag == Drag::Move) return QTransform::fromTranslate(cur.x() - m_dragStart.x(), cur.y() - m_dragStart.y());
    QPointF c = (im.quad[0] + im.quad[2]) / 2;
    if (m_drag == Drag::Rotate) {
        double a0 = std::atan2(m_dragStart.y() - c.y(), m_dragStart.x() - c.x());
        double a1 = std::atan2(cur.y() - c.y(), cur.x() - c.x());
        double deg = (a1 - a0) * 180.0 / M_PI;
        return QTransform().translate(c.x(), c.y()).rotate(deg).translate(-c.x(), -c.y());
    }
    if (m_drag == Drag::Resize && m_handle >= 0 && m_handle < 4) {
        QPointF o = im.quad[(m_handle + 2) % 4], h = im.quad[m_handle];
        QPointF d = h - o, n = cur - o;
        double l2 = d.x() * d.x() + d.y() * d.y();
        if (l2 <= 0) return {};
        double s = (n.x() * d.x() + n.y() * d.y()) / l2;
        s = qMax(0.02, s);
        return QTransform().translate(o.x(), o.y()).scale(s, s).translate(-o.x(), -o.y());
    }
    return {};
}

// ------------------------------------------------------------------ mouse
bool EditTool::mouseMove(DocView& v, const PageHit& h, QMouseEvent* e) {
    perf::LatencyMeter::instance().begin("mouse");
    Q_UNUSED(e)
    if (m_drag != Drag::None) {
        PageHit c = v.hitTest(e->pos(), true);
        if (c.page == m_dragPage) { m_dragCur = c.pt; v.updatePage(m_dragPage); }
        return true;
    }
    if (m_kind == Kind::Text && h.valid() && !m_editor) {
        int r = runAt(h.page, h.pt);
        if (r != m_hoverRun || h.page != m_hoverPage) {
            int old = m_hoverPage;
            m_hoverRun = r; m_hoverPage = h.page;
            if (old >= 0 && old != h.page) v.updatePage(old);
            v.updatePage(h.page);
            if (r >= 0) setBadge(describe(m_runs[h.page].runs[r]));
        }
    } else if (m_kind == Kind::Image && h.valid()) {
        int hit = -1;
        const auto& imgs = images(h.page);
        for (int i = imgs.size() - 1; i >= 0; --i) if (imgs[i].quad.containsPoint(h.pt, Qt::OddEvenFill)) { hit = i; break; }
        if (hit != m_hoverRun || h.page != m_hoverPage) { m_hoverRun = hit; m_hoverPage = h.page; v.updatePage(h.page); }
    }
    return false;
}

bool EditTool::mousePress(DocView& v, const PageHit& h, QMouseEvent* e) {
    perf::LatencyMeter::instance().begin("mouse");
    if (e->button() != Qt::LeftButton) return false;
    if (m_editor) { commitEditor(); }
    if (!h.valid()) return false;
    PdfDoc* d = m_controller->doc();
    switch (m_kind) {
    case Kind::Text: {
        ensureRuns(h.page);   // a click is a one-off action: make sure the cache is current
        int r = runAt(h.page, h.pt);
        if (r >= 0) { startTextEdit(h.page, r); return true; }
        if (m_runs[h.page].scanned)
            if (auto* w = qobject_cast<MainWindow*>(v.window())) w->toast(tr("This page is a scan: it has no editable text. Use OCR to make it searchable, or add text with the Add text tool."));
        return true;
    }
    case Kind::AddText: startAddText(h.page, h.pt); return true;
    case Kind::Cover: case Kind::Redact: case Kind::Table:
        m_drag = Drag::Rubber; m_dragPage = h.page; m_dragStart = m_dragCur = h.pt; return true;
    case Kind::Image: {
        const auto& imgs = images(h.page);
        if (m_imgIdx >= 0 && m_imgPage == h.page && m_imgIdx < imgs.size()) {
            int hd = handleAt(imgs[m_imgIdx], h.pt, v.pageScale());
            if (hd >= 0) { m_drag = hd == 4 ? Drag::Rotate : Drag::Resize; m_handle = hd; m_dragPage = h.page; m_dragStart = m_dragCur = h.pt; return true; }
        }
        int hit = -1;
        for (int i = imgs.size() - 1; i >= 0; --i) if (imgs[i].quad.containsPoint(h.pt, Qt::OddEvenFill)) { hit = i; break; }
        if (hit < 0) { clearImageSelection(); v.viewport()->update(); return true; }
        m_imgPage = h.page; m_imgIdx = hit;
        m_drag = Drag::Move; m_dragPage = h.page; m_dragStart = m_dragCur = h.pt;
        emit imageSelectionChanged();
        v.viewport()->setFocus();
        v.updatePage(h.page);
        return true;
    }
    default: break;
    }
    Q_UNUSED(d)
    return false;
}

bool EditTool::mouseRelease(DocView& v, const PageHit&, QMouseEvent* e) {
    perf::LatencyMeter::instance().begin("mouse");
    if (m_drag == Drag::None) return false;
    Drag dr = m_drag;
    PageHit c = v.hitTest(e->pos(), true);
    QPointF cur = c.page == m_dragPage ? c.pt : m_dragCur;
    m_dragCur = cur;
    const QTransform delta = dragDelta(cur);
    m_drag = Drag::None;
    PdfDoc* d = m_controller->doc();
    auto* w = qobject_cast<MainWindow*>(v.window());
    try {
        if (dr == Drag::Rubber) {
            QRectF r = QRectF(m_dragStart, cur).normalized();
            if (r.width() < 3 || r.height() < 3) { v.updatePage(m_dragPage); return true; }
            if (m_kind == Kind::Cover) {
                QColor col = samplePageColor(*d, m_dragPage, r);
                whiteout(*d, m_dragPage, r, col, false);
                if (w) w->toast(tr("Area covered. This only hides the content: the text underneath is still in the file. Use Redact to remove it for good."), [d] { d->undo(); });
            } else if (m_kind == Kind::Redact) {
                sec::addRedactMark(*d, m_dragPage, r);
                m_marksGen.remove(m_dragPage);
            } else if (m_kind == Kind::Table && onTableArea) {
                int pg = m_dragPage;
                QTimer::singleShot(0, this, [this, pg, r] { onTableArea(pg, r); });
            }
            v.updatePage(m_dragPage);
        } else {
            int pg = m_imgPage, idx = m_imgIdx;
            bool moved = std::hypot(cur.x() - m_dragStart.x(), cur.y() - m_dragStart.y()) > 1.0;
            if (moved && !delta.isIdentity()) {
                d->edit(dr == Drag::Move ? tr("Move image") : dr == Drag::Resize ? tr("Resize image") : tr("Rotate image"),
                        [&] { transformImage(*d, pg, idx, delta); }, {pg});
            }
            m_imgs.remove(pg);
            v.updatePage(pg);
        }
    } catch (const std::exception& ex) {
        if (w) w->error(tr("The change could not be made."), QString::fromUtf8(ex.what()));
    }
    return true;
}

bool EditTool::keyPress(DocView& v, QKeyEvent* e) {
    if (m_kind == Kind::Image && m_imgIdx >= 0) {
        if (e->key() == Qt::Key_Delete || e->key() == Qt::Key_Backspace) { deleteSelectedImage(); return true; }
        if (e->key() == Qt::Key_Escape) { clearImageSelection(); v.viewport()->update(); return true; }
        double step = (e->modifiers() & Qt::ShiftModifier) ? 10 : 1;
        QPointF dv;
        switch (e->key()) { case Qt::Key_Left: dv = {-step, 0}; break; case Qt::Key_Right: dv = {step, 0}; break;
                            case Qt::Key_Up: dv = {0, -step}; break; case Qt::Key_Down: dv = {0, step}; break; default: break; }
        if (!dv.isNull()) {
            PdfDoc* d = m_controller->doc(); int pg = m_imgPage, idx = m_imgIdx;
            try { d->edit(tr("Move image"), [&] { transformImage(*d, pg, idx, QTransform::fromTranslate(dv.x(), dv.y())); }, {pg}); } catch (...) {}
            m_imgs.remove(pg);
            return true;
        }
    }
    if (e->key() == Qt::Key_Escape && m_drag != Drag::None) { m_drag = Drag::None; v.viewport()->update(); return true; }
    return false;
}

QCursor EditTool::cursorAt(DocView&, const PageHit& h) {
    if (m_drag == Drag::Move) return Qt::ClosedHandCursor;
    switch (m_kind) {
    case Kind::Text: return m_hoverRun >= 0 && h.page == m_hoverPage ? Qt::IBeamCursor : Qt::ArrowCursor;
    case Kind::AddText: return Qt::IBeamCursor;
    case Kind::Image: return m_hoverRun >= 0 ? Qt::OpenHandCursor : Qt::ArrowCursor;
    case Kind::Cover: case Kind::Redact: case Kind::Table: return Qt::CrossCursor;
    default: return Qt::ArrowCursor;
    }
}

// ------------------------------------------------------------------ inline editor
void EditTool::startTextEdit(int page, int runIndex) {
    const TextRun run = m_runs[page].runs[runIndex];
    if (!run.horizontal) {
        if (auto* w = qobject_cast<MainWindow*>(m_view->window())) w->toast(tr("Vertical text cannot be edited here."));
        return;
    }
    m_editPage = page; m_editRun = run; m_editIsNew = false;
    const double sc = m_view->pageScale();
    m_editor = new InlineEditor(m_view->viewport(), false);
    QFont f = QApplication::font();
    f.setFamily(run.serif ? "Liberation Serif" : run.mono ? "Liberation Mono" : "Liberation Sans");
    f.setBold(run.bold); f.setItalic(run.italic);
    f.setPixelSize(qMax(6, int(run.size * sc)));
    m_editor->setFont(f);
    QRectF vr = m_view->toViewport(page, run.box).adjusted(-3, -3, 3, 3);
    vr.setWidth(qMax(vr.width() + 60, 120.0));
    m_editor->setGeometry(vr.toAlignedRect());
    m_editor->setPlainText(run.text);
    m_editor->moveCursor(QTextCursor::End);
    connect(m_editor, &InlineEditor::commitRequested, this, &EditTool::commitEditor);
    connect(m_editor, &InlineEditor::cancelled, this, &EditTool::cancelEditor);
    connect(m_editor, &QPlainTextEdit::textChanged, m_planTimer, qOverload<>(&QTimer::start));
    m_editor->show();
    m_editor->setFocus();
    setBadge(describe(run));
    m_view->updatePage(page);
}
void EditTool::startAddText(int page, const QPointF& pt) {
    m_editPage = page; m_editIsNew = true; m_addPoint = pt;
    const EditStyle& st = m_controller->style;
    double size = st.size > 0 ? st.size : 12;
    const double sc = m_view->pageScale();
    m_editor = new InlineEditor(m_view->viewport(), true);
    QFont f = QApplication::font();
    f.setFamily(st.fontMode == 2 ? "Liberation Serif" : st.fontMode == 3 ? "Liberation Mono" : "Liberation Sans");
    f.setBold(st.bold); f.setItalic(st.italic);
    f.setPixelSize(qMax(6, int(size * sc)));
    m_editor->setFont(f);
    QPointF vp = m_view->toViewport(page, pt);
    m_editor->setGeometry(QRect(vp.toPoint() - QPoint(2, 2), QSize(qMax(160, int(200 * sc)), int(size * sc * 3))));
    connect(m_editor, &InlineEditor::commitRequested, this, &EditTool::commitEditor);
    connect(m_editor, &InlineEditor::cancelled, this, &EditTool::cancelEditor);
    m_editor->show();
    m_editor->setFocus();
}
void EditTool::updatePlan() {
    if (!m_editor || m_editIsNew) return;
    try {
        m_plan = planRun(*m_controller->doc(), m_editRun, m_editor->toPlainText(), m_controller->style.toRunStyle());
        QString b = describe(m_editRun) + QStringLiteral(" · ") + (m_plan.reused ? tr("original font reused") : tr("font substituted by %1").arg(m_plan.fontName));
        if (m_plan.overflow) b += QStringLiteral(" · ") + tr("text is longer than the space available");
        setBadge(b);
        QPalette pal = m_editor->palette();
        pal.setColor(QPalette::Base, m_plan.overflow ? QColor(255, 240, 200) : QApplication::palette().color(QPalette::Base));
        pal.setColor(QPalette::Text, m_plan.overflow ? QColor(Qt::black) : QApplication::palette().color(QPalette::Text));
        m_editor->setPalette(pal);
        m_editor->setToolTip(m_plan.overflow ? tr("The new text is wider than the space available and may overlap other content.") : QString());
    } catch (...) {}
}
void EditTool::cancelEditor() {
    if (!m_editor) return;
    InlineEditor* e = m_editor; m_editor = nullptr;
    e->disconnect(this);
    e->deleteLater();
    m_view->viewport()->setFocus();
    m_view->updatePage(m_editPage);
}
void EditTool::commitEditor() {
    if (!m_editor || m_committing) return;
    m_committing = true;
    InlineEditor* e = m_editor; m_editor = nullptr;
    e->disconnect(this);
    const QString text = e->toPlainText();
    e->deleteLater();
    PdfDoc* d = m_controller->doc();
    auto* w = qobject_cast<MainWindow*>(m_view->window());
    const EditStyle& st = m_controller->style;
    try {
        if (m_editIsNew) {
            if (!text.trimmed().isEmpty()) {
                double size = st.size > 0 ? st.size : 12;
                QColor col = st.color.isValid() ? st.color : QColor(Qt::black);
                if (st.addAsFreeText) {
                    QFontMetricsF fm(QApplication::font());
                    double wd = 20; for (const QString& l : text.split('\n')) wd = qMax(wd, fm.horizontalAdvance(l) * size / fm.height() * 1.3);
                    addFreeText(*d, m_editPage, QRectF(m_addPoint, QSizeF(wd + 8, size * 1.4 * (text.count('\n') + 1) + 6)), text, size, col);
                } else {
                    addTextContent(*d, m_editPage, m_addPoint + QPointF(0, size * 0.9), text, st.spec(), size, col);
                }
                if (w) w->toast(tr("Text added"), [d] { d->undo(); });
            }
        } else if (text != m_editRun.text && !text.isEmpty()) {
            RunPlan pl = commitRun(*d, m_editRun, text, st.toRunStyle());
            setBadge(pl.reused ? tr("Text edited: original font reused") : tr("Text edited: font substituted by %1").arg(pl.fontName));
            if (w) w->toast(pl.reused ? tr("Text edited, original font kept") : tr("Text edited with the substitute font %1").arg(pl.fontName), [d] { d->undo(); });
        }
    } catch (const std::exception& ex) {
        if (w) w->error(tr("The text could not be changed."), QString::fromUtf8(ex.what()));
    }
    m_committing = false;
    m_runs.remove(m_editPage);
    m_view->viewport()->setFocus();
    m_view->updatePage(m_editPage);
}

// ------------------------------------------------------------------ images
void EditTool::clearImageSelection() {
    if (m_imgIdx < 0) return;
    m_imgIdx = -1; m_imgPage = -1;
    emit imageSelectionChanged();
}
void EditTool::deleteSelectedImage() {
    if (m_imgIdx < 0) return;
    PdfDoc* d = m_controller->doc(); int pg = m_imgPage, idx = m_imgIdx;
    try { d->edit(tr("Delete image"), [&] { deleteImage(*d, pg, idx); }, {pg}); }
    catch (const std::exception& ex) { if (auto* w = qobject_cast<MainWindow*>(m_view->window())) w->error(tr("The image could not be deleted."), QString::fromUtf8(ex.what())); }
    m_imgs.remove(pg);
    clearImageSelection();
    m_view->updatePage(pg);
}
static QString imageFilter() { return QObject::tr("Images (*.png *.jpg *.jpeg *.bmp *.gif *.tif *.tiff)"); }
void EditTool::replaceSelectedImage() {
    if (m_imgIdx < 0) return;
    QString f = QFileDialog::getOpenFileName(m_view, tr("Replace image"), {}, imageFilter());
    if (f.isEmpty()) return;
    PdfDoc* d = m_controller->doc(); int pg = m_imgPage, idx = m_imgIdx;
    try { d->edit(tr("Replace image"), [&] { replaceImage(*d, pg, idx, f); }, {pg}); }
    catch (const std::exception& ex) { if (auto* w = qobject_cast<MainWindow*>(m_view->window())) w->error(tr("The image could not be replaced."), QString::fromUtf8(ex.what())); }
    m_imgs.remove(pg);
    m_view->updatePage(pg);
}
void EditTool::extractSelectedImage() {
    if (m_imgIdx < 0) return;
    QString f = QFileDialog::getSaveFileName(m_view, tr("Extract image"), QStringLiteral("image.png"), tr("PNG image (*.png);;JPEG image (*.jpg)"));
    if (f.isEmpty()) return;
    QString err;
    auto* w = qobject_cast<MainWindow*>(m_view->window());
    if (!extractImage(*m_controller->doc(), m_imgPage, m_imgIdx, f, &err)) { if (w) w->error(tr("The image could not be extracted."), err); }
    else if (w) w->toast(tr("Image saved to %1").arg(QFileInfo(f).fileName()));
}
void EditTool::insertImage() {
    QString f = QFileDialog::getOpenFileName(m_view, tr("Insert image"), {}, imageFilter());
    if (f.isEmpty()) return;
    QFile file(f);
    if (!file.open(QIODevice::ReadOnly)) return;
    QByteArray data = file.readAll();
    QImageReader rd(f);
    QSize px = rd.size();
    if (!px.isValid() || px.isEmpty()) px = QSize(1, 1);
    PdfDoc* d = m_controller->doc();
    int pg = m_view->currentPage();
    QSizeF ps = d->pageSize(pg);
    double wd = qMin(ps.width() * 0.5, double(px.width()));
    double ht = wd * px.height() / px.width();
    if (ht > ps.height() * 0.6) { ht = ps.height() * 0.6; wd = ht * px.width() / px.height(); }
    QRectF r((ps.width() - wd) / 2, (ps.height() - ht) / 2, wd, ht);
    try { d->edit(tr("Insert image"), [&] { placeImage(*d, pg, data, r); }, {pg}); }
    catch (const std::exception& ex) { if (auto* w = qobject_cast<MainWindow*>(m_view->window())) w->error(tr("The image could not be inserted."), QString::fromUtf8(ex.what())); return; }
    m_imgs.remove(pg);
    if (m_kind == Kind::Image) {
        const auto& imgs = images(pg);
        if (!imgs.isEmpty()) { m_imgPage = pg; m_imgIdx = imgs.size() - 1; emit imageSelectionChanged(); }
    }
    m_view->updatePage(pg);
}

} // namespace folio::edit

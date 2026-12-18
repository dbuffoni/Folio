#include "features/annotate_minibar.h"
#include "ui/textselect.h"
#include <QTimer>

namespace folio::annot {

MiniBarController::MiniBarController(AnnotController* c, AnnotTool* t) : QObject(c), m_c(c), m_t(t) {
    connect(c->view(), &DocView::mouseReleased, this, [this] {
        QTimer::singleShot(0, this, [this] {
            auto* ts = m_c->page()->data<TextSelection>("text-selection");
            if (ts && ts->hasSelection() && !(m_t->active() && isMarkupTool(m_t->kind())) && m_c->selection().isEmpty()) place(); else hide();
        });
    });
    if (auto* ts = c->page()->data<TextSelection>("text-selection"))
        connect(ts, &TextSelection::changed, this, [this, ts] { if (!ts->hasSelection()) hide(); });
    connect(c->view(), &DocView::viewChanged, this, [this] { if (m_shown) place(); });
    connect(c->doc(), &PdfDoc::changed, this, [this] { hide(); });
}

void MiniBarController::place() {
    auto* ts = m_c->page()->data<TextSelection>("text-selection");
    if (!ts || !ts->hasSelection()) { hide(); return; }
    const auto pages = ts->pages();
    if (pages.isEmpty() || pages.first().rects.isEmpty() || pages.last().rects.isEmpty()) { hide(); return; }
    m_first = m_c->view()->toViewport(pages.first().page, pages.first().rects.first());
    m_last = m_c->view()->toViewport(pages.last().page, pages.last().rects.last());
    m_shown = true;
    emit changed();
}

void MiniBarController::apply(int kind) {
    static const Type types[] = {Type::Highlight, Type::Underline, Type::StrikeOut, Type::Squiggly};
    const Type ty = types[std::clamp(kind, 0, 3)];
    auto& st = StyleState::instance();
    m_c->applyMarkup(ty, ty == Type::Highlight ? st.markupColor : ty == Type::Squiggly ? QColor(22, 128, 60) : QColor(211, 47, 47), ty == Type::Highlight ? st.markupOpacity : 1.0);
    hide();
}

void MiniBarController::highlightAndComment() {
    auto& st = StyleState::instance();
    QVector<Spec> made;
    m_c->applyMarkup(Type::Highlight, st.markupColor, st.markupOpacity, {}, &made);
    hide();
    if (!made.isEmpty()) emit m_c->noteEditRequested(refOf(made.last()));
}
} // namespace folio::annot

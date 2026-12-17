#include "features/annotate_edit.h"
#include <QLocale>
#include <QTimer>
#include <algorithm>
#include <cmath>

namespace folio::annot {

QString TextEditors::qtFamilyFor(const QString& f) {
    if (f.startsWith("Liberation")) return f;
    if (f.startsWith("Times")) return QStringLiteral("Liberation Serif");
    if (f.startsWith("Courier")) return QStringLiteral("Liberation Mono");
    return QStringLiteral("Liberation Sans");
}

TextEditors::TextEditors(AnnotController* c) : QObject(c), m_c(c) {
    c->setEditors(this);
    connect(c, &AnnotController::editTextRequested, this, &TextEditors::startInline);
    connect(c, &AnnotController::noteEditRequested, this, &TextEditors::startNote);
    connect(c->view(), &DocView::viewChanged, this, [this] { if (m_inline || m_note) emit layoutChanged(); });
}

void TextEditors::commit() { if (m_inline) commitInline(); if (m_note) commitNote(); }

QRectF TextEditors::inlineRect() const { return m_c->view()->toViewport(m_spec.page, m_spec.rect); }
int TextEditors::inlinePixelSize() const { return std::max(4, int(std::round(m_spec.fontSize * m_c->view()->pageScale()))); }
QPointF TextEditors::notePos() const { return m_c->view()->toViewport(m_spec.page, QPointF(m_spec.rect.right(), m_spec.rect.bottom())); }

void TextEditors::startInline(const Spec& s, bool isNew) {
    commit();
    m_spec = s; m_new = isNew; m_inlineText = s.contents; m_inline = true;
    emit layoutChanged();
    emit inlineChanged();
}

void TextEditors::commitInline(bool refocus) {
    if (!m_inline) return;
    m_inline = false;
    const QString text = m_inlineText;
    emit inlineChanged();
    if (refocus) m_c->view()->forceActiveFocus();
    if (m_new) {
        if (text.trimmed().isEmpty()) return;
        Spec s = m_spec; s.contents = text;
        m_c->create(s.page, {s}, tr("Add text box"));
    } else if (text != m_spec.contents) {
        Spec s = m_spec; s.contents = text;
        m_c->replace({s}, tr("Edit text"));
    }
}

void TextEditors::cancelInline(bool refocus) {
    if (!m_inline) return;
    m_inline = false;
    emit inlineChanged();
    if (refocus) m_c->view()->forceActiveFocus();
}

void TextEditors::startNote(Ref r) {
    commit();
    Spec s;
    if (!m_c->find(r, &s)) return;
    m_spec = s; m_new = false;
    const QString who = s.author.isEmpty() ? tr("Unknown author") : s.author;
    const QDateTime when = s.modified.isValid() ? s.modified : s.created;
    m_noteHead = who + (when.isValid() ? QStringLiteral(" \u2014 ") + QLocale().toString(when, QLocale::ShortFormat) : QString());
    m_noteText = s.contents;
    m_note = true;
    emit layoutChanged();
    emit noteChanged();
}

void TextEditors::commitNote(bool refocus) {
    if (!m_note) return;
    m_note = false;
    const QString text = m_noteText;
    emit noteChanged();
    if (refocus) m_c->view()->forceActiveFocus();
    if (text != m_spec.contents) {
        Spec s;
        if (m_c->find({m_spec.page, m_spec.objNum}, &s)) { s.contents = text; m_c->replace({s}, tr("Edit comment")); }
    }
}

void TextEditors::deleteNote() {
    if (!m_note) return;
    m_note = false;
    emit noteChanged();
    m_c->view()->forceActiveFocus();
    m_c->deleteRefs({{m_spec.page, m_spec.objNum}});
}
} // namespace folio::annot

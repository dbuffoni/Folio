#include "features/annotate_edit.h"
#include <QApplication>
#include <QFrame>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QTextBlock>
#include <QTextOption>
#include <QVBoxLayout>

namespace folio::annot {

QString qtFamilyFor(const QString& f) {
    if (f.startsWith("Liberation")) return f;
    if (f.startsWith("Times")) return QStringLiteral("Liberation Serif");
    if (f.startsWith("Courier")) return QStringLiteral("Liberation Mono");
    return QStringLiteral("Liberation Sans");
}

TextEditors::TextEditors(AnnotController* c) : QObject(c), m_c(c) {
    connect(c, &AnnotController::editTextRequested, this, &TextEditors::startInline);
    connect(c, &AnnotController::noteEditRequested, this, &TextEditors::startNote);
    connect(c->view(), &DocView::viewChanged, this, &TextEditors::layoutInline);
}

void TextEditors::commit() { if (m_inline) finishInline(true); if (m_popup) finishNote(true); }

void TextEditors::startInline(const Spec& s, bool isNew) {
    commit();
    m_spec = s; m_new = isNew;
    auto* e = new QPlainTextEdit(m_c->view()->viewport());
    e->setObjectName("annot-inline-edit");
    e->setFrameShape(QFrame::Box);
    e->setLineWidth(1);
    e->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    e->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    e->document()->setDocumentMargin(3);
    QPalette pal = e->palette();                                   // document colours, not UI chrome
    pal.setColor(QPalette::Text, s.color);
    pal.setColor(QPalette::Base, s.fill.isValid() ? s.fill : QColor(Qt::white));
    e->setPalette(pal);
    e->setPlainText(s.contents);
    QTextOption o; o.setAlignment(s.align == 1 ? Qt::AlignHCenter : s.align == 2 ? Qt::AlignRight : Qt::AlignLeft);
    o.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    e->document()->setDefaultTextOption(o);
    e->installEventFilter(this);
    m_inline = e;
    layoutInline();
    e->show();
    e->setFocus();
    e->selectAll();
}

void TextEditors::layoutInline() {
    if (!m_inline) return;
    DocView* v = m_c->view();
    QRectF r = v->toViewport(m_spec.page, m_spec.rect);
    m_inline->setGeometry(r.toAlignedRect());
    QFont f(qtFamilyFor(m_spec.font));
    f.setPixelSize(std::max(4, int(std::round(m_spec.fontSize * v->pageScale()))));
    f.setBold(m_spec.bold); f.setItalic(m_spec.italic);
    m_inline->setFont(f);
}

void TextEditors::finishInline(bool save) {
    if (!m_inline || m_closing) return;
    m_closing = true;
    QString text = m_inline->toPlainText();
    m_inline->removeEventFilter(this);
    m_inline->hide();
    m_inline->deleteLater();
    m_inline.clear();
    m_closing = false;
    if (!save) return;
    if (m_new) {
        if (text.trimmed().isEmpty()) return;
        Spec s = m_spec; s.contents = text;
        m_c->create(s.page, {s}, tr("Add text box"));
    } else if (text != m_spec.contents) {
        Spec s = m_spec; s.contents = text;
        m_c->replace({s}, tr("Edit text"));
    }
}

void TextEditors::startNote(Ref r) {
    commit();
    Spec s;
    if (!m_c->find(r, &s)) return;
    m_spec = s; m_new = false;
    auto* f = new QFrame(m_c->view()->window(), Qt::Popup);
    f->setObjectName("annot-note-popup");
    f->setFrameShape(QFrame::StyledPanel);
    auto* lay = new QVBoxLayout(f);
    QString who = s.author.isEmpty() ? tr("Unknown author") : s.author;
    QDateTime when = s.modified.isValid() ? s.modified : s.created;
    auto* head = new QLabel(who + (when.isValid() ? QStringLiteral(" \u2014 ") + QLocale().toString(when, QLocale::ShortFormat) : QString()));
    head->setObjectName("annot-note-head");
    head->setForegroundRole(QPalette::PlaceholderText);
    lay->addWidget(head);
    auto* e = new QPlainTextEdit;
    e->setObjectName("annot-note-edit");
    e->setPlaceholderText(tr("Type a comment…"));
    e->setPlainText(s.contents);
    e->setMinimumSize(280, 110);
    e->installEventFilter(this);
    lay->addWidget(e);
    auto* del = new QPushButton(tr("Delete"));
    del->setToolTip(tr("Delete this annotation"));
    connect(del, &QPushButton::clicked, this, [this, r] { finishNote(false); m_c->deleteRefs({r}); });
    lay->addWidget(del, 0, Qt::AlignRight);
    f->installEventFilter(this);
    m_popup = f; m_noteEdit = e;
    QPointF vp = m_c->view()->toViewport(s.page, QPointF(s.rect.right(), s.rect.bottom()));
    f->move(m_c->view()->viewport()->mapToGlobal(vp.toPoint()));
    f->show();
    e->setFocus();
}

void TextEditors::finishNote(bool save) {
    if (!m_popup || m_closing) return;
    m_closing = true;
    QString text = m_noteEdit ? m_noteEdit->toPlainText() : QString();
    QPointer<QFrame> p = m_popup;
    m_popup->removeEventFilter(this);
    m_popup.clear();
    if (p) { p->hide(); p->deleteLater(); }
    m_closing = false;
    if (save && text != m_spec.contents) {
        Spec s;
        if (m_c->find({m_spec.page, m_spec.objNum}, &s)) { s.contents = text; m_c->replace({s}, tr("Edit comment")); }
    }
}

bool TextEditors::eventFilter(QObject* o, QEvent* e) {
    if (o == m_inline) {
        if (e->type() == QEvent::FocusOut) { QTimer::singleShot(0, this, [this] { if (m_inline && !m_inline->hasFocus()) finishInline(true); }); }
        else if (e->type() == QEvent::KeyPress) {
            auto* k = static_cast<QKeyEvent*>(e);
            if (k->key() == Qt::Key_Escape) { finishInline(false); return true; }
            if ((k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) && (k->modifiers() & Qt::ControlModifier)) { finishInline(true); return true; }
        }
    } else if (o == m_popup && e->type() == QEvent::Hide) {
        QTimer::singleShot(0, this, [this] { if (m_popup) finishNote(true); });
    } else if (o == m_noteEdit && e->type() == QEvent::KeyPress) {
        auto* k = static_cast<QKeyEvent*>(e);
        if ((k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) && (k->modifiers() & Qt::ControlModifier)) { finishNote(true); return true; }
    }
    return false;
}
} // namespace folio::annot

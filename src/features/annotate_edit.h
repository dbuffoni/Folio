// Text editing surfaces for annotations: inline free-text editor and the note (comment) popup.
#pragma once
#include "features/annotate_ctrl.h"
#include <QPlainTextEdit>
#include <QPointer>

class QFrame;
namespace folio::annot {

class TextEditors : public QObject {
    Q_OBJECT
public:
    explicit TextEditors(AnnotController* c);
    bool editing() const { return !m_inline.isNull() || !m_popup.isNull(); }
    void commit();                                   // commit whatever is open (also on focus loss)
private slots:
    void startInline(const Spec& s, bool isNew);
    void startNote(Ref r);
private:
    bool eventFilter(QObject* o, QEvent* e) override;
    void layoutInline();
    void finishInline(bool save);
    void finishNote(bool save);
    AnnotController* m_c;
    QPointer<QPlainTextEdit> m_inline;
    QPointer<QFrame> m_popup;
    QPointer<QPlainTextEdit> m_noteEdit;
    Spec m_spec;
    bool m_new = false;
    bool m_closing = false;
};

QString qtFamilyFor(const QString& pdfFamily);
} // namespace folio::annot

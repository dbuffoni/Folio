// Text editing surfaces for annotations: the inline free-text editor and the note (comment) popup.
// Logic lives here; the surfaces are QML canvas items (qml/annotate/AnnotEditors.qml) bound to these properties.
#pragma once
#include "features/annotate_ctrl.h"
#include <QColor>
#include <QPointF>
#include <QRectF>

namespace folio::annot {

class TextEditors : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool inlineActive READ inlineActive NOTIFY inlineChanged)
    Q_PROPERTY(QRectF inlineRect READ inlineRect NOTIFY layoutChanged)             // viewport px
    Q_PROPERTY(QString inlineText READ inlineText WRITE setInlineText NOTIFY inlineChanged)
    Q_PROPERTY(QString inlineFamily READ inlineFamily NOTIFY inlineChanged)
    Q_PROPERTY(int inlinePixelSize READ inlinePixelSize NOTIFY layoutChanged)
    Q_PROPERTY(bool inlineBold READ inlineBold NOTIFY inlineChanged)
    Q_PROPERTY(bool inlineItalic READ inlineItalic NOTIFY inlineChanged)
    Q_PROPERTY(int inlineAlign READ inlineAlign NOTIFY inlineChanged)              // 0 left, 1 centre, 2 right
    Q_PROPERTY(QColor inlineColor READ inlineColor NOTIFY inlineChanged)
    Q_PROPERTY(QColor inlineFill READ inlineFill NOTIFY inlineChanged)
    Q_PROPERTY(bool noteActive READ noteActive NOTIFY noteChanged)
    Q_PROPERTY(QString noteHead READ noteHead NOTIFY noteChanged)
    Q_PROPERTY(QString noteText READ noteText WRITE setNoteText NOTIFY noteChanged)
    Q_PROPERTY(QPointF notePos READ notePos NOTIFY layoutChanged)                  // viewport px
public:
    explicit TextEditors(AnnotController* c);
    bool editing() const { return m_inline || m_note; }
    void commit();                                   // commit whatever is open (also on focus loss)

    bool inlineActive() const { return m_inline; }
    QRectF inlineRect() const;
    QString inlineText() const { return m_inlineText; }
    void setInlineText(const QString& t) { m_inlineText = t; }
    QString inlineFamily() const { return qtFamilyFor(m_spec.font); }
    int inlinePixelSize() const;
    bool inlineBold() const { return m_spec.bold; }
    bool inlineItalic() const { return m_spec.italic; }
    int inlineAlign() const { return m_spec.align; }
    QColor inlineColor() const { return m_spec.color; }
    QColor inlineFill() const { return m_spec.fill.isValid() ? m_spec.fill : QColor(Qt::white); }
    bool noteActive() const { return m_note; }
    QString noteHead() const { return m_noteHead; }
    QString noteText() const { return m_noteText; }
    void setNoteText(const QString& t) { m_noteText = t; }
    QPointF notePos() const;

    Q_INVOKABLE void commitInline(bool refocus = false);
    Q_INVOKABLE void cancelInline(bool refocus = true);
    Q_INVOKABLE void commitNote(bool refocus = false);
    Q_INVOKABLE void deleteNote();

    static QString qtFamilyFor(const QString& pdfFamily);

signals:
    void inlineChanged();
    void noteChanged();
    void layoutChanged();
private slots:
    void startInline(const Spec& s, bool isNew);
    void startNote(Ref r);
private:
    AnnotController* m_c;
    Spec m_spec;
    QString m_inlineText, m_noteText, m_noteHead;
    bool m_inline = false, m_note = false, m_new = false;
};

inline QString qtFamilyFor(const QString& f) { return TextEditors::qtFamilyFor(f); }
} // namespace folio::annot

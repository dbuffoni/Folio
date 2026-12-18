// The floating mini toolbar shown over a text selection (highlight / underline / strikethrough / squiggly / comment).
// QML surface: qml/annotate/AnnotMiniBar.qml.
#pragma once
#include "features/annotate_ctrl.h"
#include "features/annotate_tools.h"
#include <QRectF>

namespace folio::annot {

class MiniBarController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool shown READ shown NOTIFY changed)
    Q_PROPERTY(QRectF firstLine READ firstLine NOTIFY changed)       // viewport px: the bar goes above this ...
    Q_PROPERTY(QRectF lastLine READ lastLine NOTIFY changed)         // ... or below this when there is no room
public:
    MiniBarController(AnnotController* c, AnnotTool* t);
    bool shown() const { return m_shown; }
    QRectF firstLine() const { return m_first; }
    QRectF lastLine() const { return m_last; }
    /// 0 highlight, 1 underline, 2 strikethrough, 3 squiggly
    Q_INVOKABLE void apply(int kind);
    Q_INVOKABLE void highlightAndComment();
signals:
    void changed();
private:
    void place();
    void hide() { if (m_shown) { m_shown = false; emit changed(); } }
    AnnotController* m_c;
    AnnotTool* m_t;
    bool m_shown = false;
    QRectF m_first, m_last;
};
} // namespace folio::annot

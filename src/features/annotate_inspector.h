// Inspector controller: the tool options (colour, width, opacity, font...) of the active tool, or the properties of the
// selected annotation(s). Edits are coalesced (300 ms) into one undo step. The QML side is qml/annotate/AnnotInspector.qml.
#pragma once
#include "features/annotate_ctrl.h"
#include "features/annotate_tools.h"
#include <QColor>
#include <QMap>
#include <QTimer>
#include <QVariantList>

namespace folio { class MainWindow; }
namespace folio::annot {

/// Apply a colour to the selection, or to the defaults of the active tool when nothing is selected.
void applyColour(AnnotController* c, AnnotTool* t, const QColor& col);
QString typeLabel(Type t);
QString typeIcon(Type t);
/// Opens the QML colour dialog; returns an invalid colour when cancelled.
QColor pickColour(MainWindow* w, const QColor& start, const QString& title);

class InspectorController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString info READ info NOTIFY changed)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY changed)
    Q_PROPERTY(bool showColour READ showColour NOTIFY changed)
    Q_PROPERTY(bool showFill READ showFill NOTIFY changed)
    Q_PROPERTY(bool showWidth READ showWidth NOTIFY changed)
    Q_PROPERTY(bool showDash READ showDash NOTIFY changed)
    Q_PROPERTY(bool showOpacity READ showOpacity NOTIFY changed)
    Q_PROPERTY(bool showFont READ showFont NOTIFY changed)
    Q_PROPERTY(bool showText READ showText NOTIFY changed)
    Q_PROPERTY(bool showLink READ showLink NOTIFY changed)
    Q_PROPERTY(QColor colour READ colour NOTIFY changed)
    Q_PROPERTY(bool fillOn READ fillOn NOTIFY changed)
    Q_PROPERTY(QColor fill READ fill NOTIFY changed)
    Q_PROPERTY(double width READ width NOTIFY changed)
    Q_PROPERTY(int opacityPct READ opacityPct NOTIFY changed)
    Q_PROPERTY(int dash READ dash NOTIFY changed)
    Q_PROPERTY(QString family READ family NOTIFY changed)
    Q_PROPERTY(QStringList families READ families CONSTANT)
    Q_PROPERTY(double fontSize READ fontSize NOTIFY changed)
    Q_PROPERTY(bool bold READ bold NOTIFY changed)
    Q_PROPERTY(bool italic READ italic NOTIFY changed)
    Q_PROPERTY(int align READ align NOTIFY changed)
    Q_PROPERTY(bool border READ border NOTIFY changed)
    Q_PROPERTY(QString text READ text NOTIFY changed)
    Q_PROPERTY(int linkKind READ linkKind NOTIFY changed)          // 0 web address, 1 page
    Q_PROPERTY(QString uri READ uri NOTIFY changed)
    Q_PROPERTY(int destPage READ destPage NOTIFY changed)           // 1-based
    Q_PROPERTY(int pageCount READ pageCount NOTIFY changed)
    Q_PROPERTY(QVariantList palette READ palette CONSTANT)
public:
    InspectorController(AnnotController* c, AnnotTool* t);
    void refresh();

    QString title() const { return m_title; }
    QString info() const { return m_info; }
    bool hasSelection() const { return !m_cur.isEmpty(); }
    bool showColour() const { return m_showColour; }
    bool showFill() const { return m_showFill; }
    bool showWidth() const { return m_showWidth; }
    bool showDash() const { return m_showDash; }
    bool showOpacity() const { return m_showOpacity; }
    bool showFont() const { return m_showFont; }
    bool showText() const { return m_showText; }
    bool showLink() const { return m_showLink; }
    QColor colour() const { return m_s.color; }
    bool fillOn() const { return m_s.fill.isValid(); }
    QColor fill() const { return m_s.fill.isValid() ? m_s.fill : QColor(255, 255, 160); }
    double width() const { return m_s.width; }
    int opacityPct() const { return int(std::round(m_s.opacity * 100)); }
    int dash() const { return int(m_s.dash); }
    QString family() const { return m_s.font; }
    QStringList families() const;
    double fontSize() const { return m_s.fontSize; }
    bool bold() const { return m_s.bold; }
    bool italic() const { return m_s.italic; }
    int align() const { return m_s.align; }
    bool border() const { return m_s.border; }
    QString text() const { return m_s.contents; }
    int linkKind() const { return m_s.destPage >= 0 ? 1 : 0; }
    QString uri() const { return m_s.uri; }
    int destPage() const { return std::max(1, m_s.destPage + 1); }
    int pageCount() const { return std::max(1, m_c->doc()->pageCount()); }
    QVariantList palette() const;

    Q_INVOKABLE void setColour(const QColor& c);
    Q_INVOKABLE void chooseColour();
    Q_INVOKABLE void setFillOn(bool on);
    Q_INVOKABLE void setFill(const QColor& c);
    Q_INVOKABLE void chooseFill();
    Q_INVOKABLE void setWidth(double v);
    Q_INVOKABLE void setOpacityPct(int v);
    Q_INVOKABLE void setDash(int i);
    Q_INVOKABLE void setFamily(const QString& f);
    Q_INVOKABLE void setFontSize(double v);
    Q_INVOKABLE void setBold(bool on);
    Q_INVOKABLE void setItalic(bool on);
    Q_INVOKABLE void setAlign(int a);
    Q_INVOKABLE void setBorder(bool on);
    Q_INVOKABLE void setText(const QString& t);
    Q_INVOKABLE void setLink(int kind, const QString& uri, int page);
    Q_INVOKABLE void deleteSelected() { m_c->deleteSelected(); }
    Q_INVOKABLE void duplicateSelected() { m_c->duplicateSelected(); }
    Q_INVOKABLE void flush();

signals:
    void changed();

private:
    void queue(const QString& key, std::function<void(Spec&)> fn, std::function<void(StyleState&)> defaults, int delayMs = 0);
    AnnotController* m_c;
    AnnotTool* m_t;
    QTimer m_timer;
    QMap<QString, std::function<void(Spec&)>> m_pending;
    QMap<QString, std::function<void(StyleState&)>> m_pendingDef;
    QVector<Spec> m_cur;
    Spec m_s;                                        // what the controls show
    QString m_title, m_info;
    bool m_showColour = true, m_showFill = false, m_showWidth = false, m_showDash = false, m_showOpacity = true, m_showFont = false, m_showText = false, m_showLink = false;
};
} // namespace folio::annot

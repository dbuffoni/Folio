#include "features/annotate_inspector.h"
#include "ui/mainwindow.h"
#include <QLocale>
#include <QSet>
#include <cmath>

namespace folio::annot {

QString typeLabel(Type t) {
    switch (t) {
    case Type::Highlight: return QObject::tr("Highlight");
    case Type::Underline: return QObject::tr("Underline");
    case Type::StrikeOut: return QObject::tr("Strikethrough");
    case Type::Squiggly: return QObject::tr("Squiggly");
    case Type::Text: return QObject::tr("Note");
    case Type::FreeText: return QObject::tr("Text box");
    case Type::Square: return QObject::tr("Rectangle");
    case Type::Circle: return QObject::tr("Ellipse");
    case Type::Line: return QObject::tr("Line");
    case Type::PolyLine: return QObject::tr("Polyline");
    case Type::Polygon: return QObject::tr("Polygon");
    case Type::Ink: return QObject::tr("Drawing");
    case Type::Link: return QObject::tr("Link");
    case Type::Stamp: return QObject::tr("Stamp");
    default: return QObject::tr("Other");
    }
}

QString typeIcon(Type t) {
    switch (t) {
    case Type::Highlight: return "highlighter";
    case Type::Underline: return "underline";
    case Type::StrikeOut: return "strikethrough";
    case Type::Squiggly: return "waves";
    case Type::Text: return "message-square";
    case Type::FreeText: return "type";
    case Type::Square: return "square";
    case Type::Circle: return "circle";
    case Type::Line: return "minus";
    case Type::PolyLine: case Type::Polygon: return "route";
    case Type::Ink: return "pencil";
    case Type::Link: return "link";
    default: return "square";
    }
}

void applyColour(AnnotController* c, AnnotTool* t, const QColor& col) {
    if (!c->selection().isEmpty()) { c->modifySelected([col](Spec& s) { if (s.type != Type::Link) s.color = col; }, QObject::tr("Change colour")); return; }
    auto& st = StyleState::instance();
    switch (t ? t->kind() : Tool::Select) {
    case Tool::Highlight: case Tool::Underline: case Tool::StrikeOut: case Tool::Squiggly: st.markupColor = col; break;
    case Tool::TextBox: st.textColor = col; break;
    case Tool::Pen: st.penColor = col; break;
    case Tool::Marker: st.markerColor = col; break;
    case Tool::Note: st.markupColor = col; break;
    default: st.strokeColor = col; st.markupColor = col; break;
    }
    emit st.changed();
}

QColor pickColour(MainWindow* w, const QColor& start, const QString& title) {
    const QVariantMap r = w->execDialog(QStringLiteral("annotate/AnnotColorDialog"), {{"initial", start}, {"title", title}});
    return r.value("accepted").toBool() ? r.value("color").value<QColor>() : QColor();
}

InspectorController::InspectorController(AnnotController* c, AnnotTool* t) : QObject(c), m_c(c), m_t(t) {
    m_timer.setSingleShot(true);
    m_timer.setInterval(300);
    connect(&m_timer, &QTimer::timeout, this, &InspectorController::flush);
    connect(c, &AnnotController::selectionChanged, this, &InspectorController::refresh);
    connect(c, &AnnotController::annotationsChanged, this, [this] { refresh(); });
    connect(&StyleState::instance(), &StyleState::changed, this, &InspectorController::refresh);
    connect(t, &AnnotTool::kindChanged, this, &InspectorController::refresh);
    refresh();
}

QStringList InspectorController::families() const { return freeTextFamilies(); }

QVariantList InspectorController::palette() const {
    QVariantList l;
    for (const QColor& c : markupPalette()) l << c;
    return l;
}

void InspectorController::queue(const QString& key, std::function<void(Spec&)> fn, std::function<void(StyleState&)> defaults, int delayMs) {
    m_pending[key] = fn; m_pendingDef[key] = defaults;
    fn(m_s);                                           // the controls follow immediately
    if (key != QLatin1String("text")) emit changed();
    if (delayMs <= 0) flush(); else m_timer.start(delayMs);
}

void InspectorController::flush() {
    m_timer.stop();
    if (m_pending.isEmpty()) return;
    auto pend = m_pending; auto pendDef = m_pendingDef;
    m_pending.clear(); m_pendingDef.clear();
    if (!m_c->selection().isEmpty()) {
        static const QSet<QString> fontKeys{"family", "size", "bold", "italic", "align", "border"};
        m_c->modifySelected([pend](Spec& s) {
            for (auto it = pend.begin(); it != pend.end(); ++it) {
                if (fontKeys.contains(it.key()) && s.type != Type::FreeText) continue;
                if (it.key() == QLatin1String("text") && s.type == Type::Link) continue;
                it.value()(s);
            }
        }, tr("Change annotation properties"));
    } else {
        auto& st = StyleState::instance();
        for (auto& f : pendDef) f(st);
        emit st.changed();
    }
}

void InspectorController::setColour(const QColor& c) { flush(); applyColour(m_c, m_t, c); refresh(); }
void InspectorController::chooseColour() {
    const QColor col = pickColour(m_c->page()->window(), m_s.color, tr("Choose colour"));
    if (col.isValid()) setColour(col);
}
void InspectorController::setFill(const QColor& col) {
    queue("fill", [col](Spec& s) { s.fill = col; }, [col](StyleState& st) { st.fill = col; st.textFill = col; });
}
void InspectorController::setFillOn(bool on) { setFill(on ? fill() : QColor()); }
void InspectorController::chooseFill() {
    const QColor col = pickColour(m_c->page()->window(), fill(), tr("Choose fill colour"));
    if (col.isValid()) setFill(col);
}
void InspectorController::setWidth(double v) { queue("width", [v](Spec& s) { s.width = v; }, [v](StyleState& st) { st.strokeWidth = v; st.penWidth = v; }, 300); }
void InspectorController::setOpacityPct(int v) { queue("opacity", [v](Spec& s) { s.opacity = v / 100.0; }, [v](StyleState& st) { st.opacity = v / 100.0; st.markupOpacity = v / 100.0; }, 300); }
void InspectorController::setDash(int i) { queue("dash", [i](Spec& s) { s.dash = Dash(i); }, [i](StyleState& st) { st.dash = Dash(i); }); }
void InspectorController::setFamily(const QString& f) { queue("family", [f](Spec& s) { s.font = f; }, [f](StyleState& st) { st.font = f; }); }
void InspectorController::setFontSize(double v) { queue("size", [v](Spec& s) { s.fontSize = v; }, [v](StyleState& st) { st.fontSize = v; }, 300); }
void InspectorController::setBold(bool on) { queue("bold", [on](Spec& s) { s.bold = on; }, [on](StyleState& st) { st.bold = on; }); }
void InspectorController::setItalic(bool on) { queue("italic", [on](Spec& s) { s.italic = on; }, [on](StyleState& st) { st.italic = on; }); }
void InspectorController::setAlign(int a) { queue("align", [a](Spec& s) { s.align = a; }, [a](StyleState& st) { st.align = a; }); }
void InspectorController::setBorder(bool on) { queue("border", [on](Spec& s) { s.border = on; }, [on](StyleState& st) { st.border = on; }); }
void InspectorController::setText(const QString& t) {
    if (m_cur.isEmpty() || t == m_s.contents) return;
    queue("text", [t](Spec& s) { s.contents = t; }, [](StyleState&) {}, 700);
}
void InspectorController::setLink(int kind, const QString& uri, int page) {
    const QString u = uri.trimmed();
    queue("link", [=](Spec& s) { if (s.type == Type::Link) { if (kind == 1) { s.destPage = page - 1; s.uri.clear(); } else { s.destPage = -1; s.uri = u; } } }, [](StyleState&) {});
}

void InspectorController::refresh() {
    if (!m_pending.isEmpty()) return;                  // do not overwrite an edit that is waiting to be applied
    m_cur = m_c->selectedSpecs();
    auto& st = StyleState::instance();
    const bool sel = !m_cur.isEmpty();
    Spec s;
    bool hasColour = true, hasFill = false, hasWidth = false, hasDash = false, hasOpacity = true, hasFont = false, hasText = false, hasLink = false;
    if (sel) {
        s = m_cur.first();
        const Type t = s.type;
        hasColour = t != Type::Link && t != Type::Stamp && t != Type::Other;
        hasFill = t == Type::Square || t == Type::Circle || t == Type::Polygon || t == Type::FreeText;
        hasWidth = isShape(t) || t == Type::Ink || (t == Type::FreeText && s.border);
        hasDash = t == Type::Square || t == Type::Circle || t == Type::Line || t == Type::PolyLine;
        hasOpacity = t != Type::Link;
        hasFont = t == Type::FreeText;
        hasText = t != Type::Link;
        hasLink = t == Type::Link;
        m_title = m_cur.size() == 1 ? typeLabel(t) : tr("%1 annotations").arg(m_cur.size());
        m_info = m_cur.size() == 1 ? tr("Author: %1\nModified: %2").arg(s.author.isEmpty() ? tr("unknown") : s.author, s.modified.isValid() ? QLocale().toString(s.modified, QLocale::ShortFormat) : tr("unknown")) : QString();
    } else {
        Tool k = m_t->kind();
        m_title = k == Tool::Select ? tr("Annotation defaults") : tr("New annotation");
        m_info = tr("Select an annotation to edit its properties. Changes here apply to new annotations.");
        s.color = st.strokeColor; s.opacity = st.opacity; s.width = st.strokeWidth; s.dash = st.dash; s.fill = st.fill;
        s.font = st.font; s.fontSize = st.fontSize; s.bold = st.bold; s.italic = st.italic; s.align = st.align; s.border = st.border;
        if (isMarkupTool(k) || k == Tool::Note) { s.color = st.markupColor; s.opacity = st.markupOpacity; }
        else if (k == Tool::TextBox) { s.color = st.textColor; s.fill = st.textFill; hasFill = true; hasFont = true; }
        else if (k == Tool::Pen) { s.color = st.penColor; s.width = st.penWidth; hasWidth = true; hasOpacity = false; }
        else if (k == Tool::Marker) { s.color = st.markerColor; s.width = st.markerWidth; s.opacity = st.markerOpacity; hasWidth = true; }
        else if (k == Tool::Rect || k == Tool::Ellipse) { hasFill = hasWidth = hasDash = true; }
        else if (k == Tool::Line || k == Tool::Arrow || k == Tool::PolyLine) { hasWidth = hasDash = true; }
        else if (k == Tool::Select) { hasFill = hasWidth = hasDash = true; }
        else if (k == Tool::Link) { hasColour = hasOpacity = false; }
    }
    m_s = s;
    if (m_s.font.isEmpty()) m_s.font = freeTextFamilies().value(0);
    m_showColour = hasColour; m_showFill = hasFill; m_showWidth = hasWidth; m_showDash = hasDash; m_showOpacity = hasOpacity;
    m_showFont = hasFont; m_showText = hasText && sel; m_showLink = hasLink;
    emit changed();
}
} // namespace folio::annot

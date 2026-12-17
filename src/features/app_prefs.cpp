#include "features/app_prefs.h"
#include "ui/settings.h"
#include <QApplication>
#include <QGuiApplication>
#include <QPalette>
#include <QStyle>
#include <QStyleFactory>
#include <QStandardPaths>

namespace folio::prefs {
namespace {
struct Original { QString style; QPalette palette; bool taken = false; };
Original& original() { static Original o; return o; }

QPalette darkPalette() {
    QPalette p;
    const QColor window(45, 45, 48), base(30, 30, 30), text(228, 228, 228), disabled(120, 120, 120), hl(61, 126, 214);
    p.setColor(QPalette::Window, window); p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, base); p.setColor(QPalette::AlternateBase, window);
    p.setColor(QPalette::ToolTipBase, QColor(60, 60, 64)); p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::Text, text); p.setColor(QPalette::Button, window); p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::BrightText, Qt::red); p.setColor(QPalette::Link, QColor(110, 170, 255));
    p.setColor(QPalette::Highlight, hl); p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::PlaceholderText, QColor(140, 140, 140));
    p.setColor(QPalette::Light, QColor(80, 80, 84)); p.setColor(QPalette::Midlight, QColor(62, 62, 66));
    p.setColor(QPalette::Mid, QColor(38, 38, 40)); p.setColor(QPalette::Dark, QColor(24, 24, 26)); p.setColor(QPalette::Shadow, Qt::black);
    for (auto r : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) p.setColor(QPalette::Disabled, r, disabled);
    return p;
}
QPalette lightPalette() {
    QPalette p;
    p.setColor(QPalette::Window, QColor(240, 240, 241)); p.setColor(QPalette::WindowText, QColor(30, 30, 30));
    p.setColor(QPalette::Base, Qt::white); p.setColor(QPalette::AlternateBase, QColor(245, 245, 246));
    p.setColor(QPalette::ToolTipBase, QColor(255, 255, 220)); p.setColor(QPalette::ToolTipText, Qt::black);
    p.setColor(QPalette::Text, QColor(30, 30, 30)); p.setColor(QPalette::Button, QColor(240, 240, 241)); p.setColor(QPalette::ButtonText, QColor(30, 30, 30));
    p.setColor(QPalette::Link, QColor(0, 90, 200)); p.setColor(QPalette::Highlight, QColor(48, 140, 198)); p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::PlaceholderText, QColor(120, 120, 120));
    p.setColor(QPalette::Light, Qt::white); p.setColor(QPalette::Midlight, QColor(227, 227, 228));
    p.setColor(QPalette::Mid, QColor(160, 160, 160)); p.setColor(QPalette::Dark, QColor(120, 120, 124)); p.setColor(QPalette::Shadow, QColor(105, 105, 105));
    for (auto r : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) p.setColor(QPalette::Disabled, r, QColor(150, 150, 150));
    return p;
}
}

Theme theme() {
    const QString v = settings::store().value("theme", "system").toString();
    return v == "light" ? Theme::Light : (v == "dark" ? Theme::Dark : Theme::System);
}

void applyTheme() {
    if (!qobject_cast<QApplication*>(QCoreApplication::instance())) return;
    Original& o = original();
    if (!o.taken) { o.style = QApplication::style()->objectName(); o.palette = QApplication::palette(); o.taken = true; }
    switch (theme()) {
    case Theme::System:
        if (QApplication::style()->objectName() != o.style) QApplication::setStyle(QStyleFactory::create(o.style));
        QApplication::setPalette(o.palette);
        break;
    case Theme::Light:
    case Theme::Dark:
        if (QApplication::style()->objectName().compare("fusion", Qt::CaseInsensitive) != 0) QApplication::setStyle(QStyleFactory::create("Fusion"));
        QApplication::setPalette(theme() == Theme::Dark ? darkPalette() : lightPalette());
        break;
    }
}

void setTheme(Theme t) {
    settings::store().setValue("theme", t == Theme::Light ? "light" : (t == Theme::Dark ? "dark" : "system"));
    settings::store().sync();
    applyTheme();
}

QString units() { const QString u = settings::store().value("units", "mm").toString(); return (u == "in" || u == "pt") ? u : "mm"; }

QString author() {
    QString a = settings::store().value("author").toString();
    if (!a.isEmpty()) return a;
    a = qEnvironmentVariable("USER");
    if (a.isEmpty()) a = qEnvironmentVariable("USERNAME");
    if (a.isEmpty()) a = QStandardPaths::displayName(QStandardPaths::HomeLocation);
    return a;
}

QString defaultZoom() { return settings::store().value("view/defaultZoom", "width").toString(); }
int recoveryInterval() { return std::max(1, settings::store().value("recovery/interval", 30).toInt()); }
int readingMode() { return std::clamp(settings::store().value("view/reading", 0).toInt(), 0, 3); }
void setReadingMode(int m) { settings::store().setValue("view/reading", m); }

void resetToDefaults() {
    auto& s = settings::store();
    for (const char* k : {"theme", "author", "units", "view/defaultZoom", "recovery/interval", "view/reading", "print/scale"}) s.remove(k);
    s.sync();
    applyTheme();
}

bool interactiveStartup() {
    if (qEnvironmentVariable("FOLIO_STARTUP_DIALOGS") == "1") return true;
    if (qEnvironmentVariableIsSet("FOLIO_NO_DIALOGS")) return false;
    const QString plat = QGuiApplication::platformName();
    return plat != "offscreen" && plat != "minimal" && plat != "minimalegl";
}
}

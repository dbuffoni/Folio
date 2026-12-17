#include "features/app_prefs.h"
#include "ui/settings.h"
#include "ui/theme.h"
#include "ui/themestate.h"
#include <QApplication>
#include <QGuiApplication>
#include <QPalette>
#include <QStyle>
#include <QStyleFactory>
#include <QStandardPaths>

namespace ui_theme = folio::theme;
namespace folio::prefs {
namespace {
struct Original { QString style; QPalette palette; bool taken = false; };
Original& original() { static Original o; return o; }

}

Theme theme() {
    QString v = settings::store().value("theme", "system").toString();
    if (qEnvironmentVariableIsSet("FOLIO_THEME")) v = qEnvironmentVariable("FOLIO_THEME");
    return v == "light" ? Theme::Light : (v == "dark" ? Theme::Dark : Theme::System);
}

void applyTheme() {
    if (!qobject_cast<QApplication*>(QCoreApplication::instance())) return;
    Original& o = original();
    if (!o.taken) { o.style = QApplication::style()->objectName(); o.palette = QApplication::palette(); o.taken = true; }
    // One look everywhere: Fusion metrics + Folio's palette. "System" follows the platform's light/dark preference.
    if (QApplication::style()->objectName().compare("fusion", Qt::CaseInsensitive) != 0) QApplication::setStyle(QStyleFactory::create("Fusion"));
    const bool dark = theme() == Theme::Dark || (theme() == Theme::System && ui_theme::platformPrefersDark(o.palette));
    QApplication::setPalette(ui_theme::palette(dark));
    ThemeState::instance().setDark(dark);
    qApp->setStyleSheet(ui_theme::styleSheet(QApplication::palette()));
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

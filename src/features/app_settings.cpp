#include "features/app_settings.h"
#include "features/app_prefs.h"
#include "features/app_recovery.h"
#include "ui/feature.h"
#include "ui/mainwindow.h"
#include "ui/settings.h"

namespace folio {
SettingsController::SettingsController(MainWindow* w, QObject* parent) : QObject(parent), m_win(w) { setObjectName("settings"); }

QString SettingsController::theme() const { return prefs::theme() == prefs::Theme::Light ? "light" : (prefs::theme() == prefs::Theme::Dark ? "dark" : "system"); }
QString SettingsController::zoom() const { return prefs::defaultZoom(); }
QString SettingsController::units() const { return prefs::units(); }
QString SettingsController::author() const { return prefs::author(); }
int SettingsController::recovery() const { return prefs::recoveryInterval(); }
int SettingsController::reading() const { return prefs::readingMode(); }

void SettingsController::setTheme(const QString& t) {
    if (t == theme()) return;
    prefs::setTheme(t == "light" ? prefs::Theme::Light : (t == "dark" ? prefs::Theme::Dark : prefs::Theme::System));
    emit changed();
}
void SettingsController::setZoom(const QString& z) {
    if (z.isEmpty() || z == zoom()) return;
    settings::store().setValue("view/defaultZoom", z); settings::store().sync();
    emit changed();
}
void SettingsController::setUnits(const QString& u) {
    if ((u != "mm" && u != "in" && u != "pt") || u == units()) return;
    settings::store().setValue("units", u); settings::store().sync();
    emit changed();
}
void SettingsController::setAuthor(const QString& a) {
    const QString t = a.trimmed();
    if (t.isEmpty()) settings::store().remove("author"); else settings::store().setValue("author", t);
    settings::store().sync();
    emit changed();
}
void SettingsController::setRecovery(int s) {
    s = std::clamp(s, 5, 600);
    if (s == recovery()) return;
    settings::store().setValue("recovery/interval", s); settings::store().sync();
    if (m_win) for (DocumentPage* p : m_win->pages()) if (auto* rc = p->data<RecoveryController>("app-recovery")) rc->setInterval(s);
    emit changed();
}
void SettingsController::applyReading(int m) {
    static const char* ids[] = {"normal", "dark", "sepia", "contrast"};
    QAction* a = m_win ? m_win->action(QStringLiteral("view.reading.%1").arg(ids[m])) : nullptr;
    if (a && a->isEnabled()) a->trigger();                      // recolours every open document
    else { prefs::setReadingMode(m); if (a) a->setChecked(true); }   // no document open: new documents pick the mode up
}
void SettingsController::setReading(int m) {
    m = std::clamp(m, 0, 3);
    if (m == reading()) return;
    // the View area owns the reading-mode actions (they recolour every open document); fall back to storing the value
    applyReading(m);
    emit changed();
}

bool SettingsController::resetToDefaults() {
    if (m_win && !m_win->confirm(tr("Reset to defaults"), tr("Reset all settings to their defaults? Your recent files are kept."), tr("Reset"))) return false;
    prefs::resetToDefaults();
    if (m_win) for (DocumentPage* p : m_win->pages()) if (auto* rc = p->data<RecoveryController>("app-recovery")) rc->setInterval(prefs::recoveryInterval());
    applyReading(0);
    emit changed();
    return true;
}

namespace settingsui {
void show(MainWindow& w) {
    SettingsController c(&w);
    w.execDialog("app/AppSettingsDialog", {}, &c);
}
}

class AppSettings : public Feature {
public:
    const char* id() const override { return "app-settings"; }
    void install(MainWindow& w) override {
        prefs::applyTheme();      // stored theme at start-up
        auto* a = w.addCommand("edit.settings", QObject::tr("&Settings…"), "settings", QKeySequence(Qt::CTRL | Qt::Key_Comma), w.menu("edit"), false);
        QObject::connect(a, &QAction::triggered, &w, [&w] { settingsui::show(w); });
    }
};
FOLIO_FEATURE(AppSettings)
} // namespace folio

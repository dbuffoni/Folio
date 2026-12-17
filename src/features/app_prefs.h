// Application preferences (FR-APP-10) stored in settings::store(), plus the theme switch.
// Keys: theme (system|light|dark), author, units (mm|in|pt), view/defaultZoom (width|page|actual|<percent>),
// recovery/interval (seconds), view/reading (0 normal, 1 dark, 2 sepia, 3 high contrast).
#pragma once
#include <QString>

namespace folio::prefs {
enum class Theme { System, Light, Dark };
Theme theme();
void setTheme(Theme t);                    // stores and applies live
void applyTheme();                         // apply the stored theme (call once at start-up)
QString units();                           // "mm" (default), "in" or "pt"
QString author();                          // default: the OS user name
QString defaultZoom();                     // "width" (default), "page", "actual" or a percentage like "125"
int recoveryInterval();                    // seconds, default 30
int readingMode();
void setReadingMode(int m);
/// Remove every key written by the settings dialog (recent files are kept).
void resetToDefaults();
/// False under tests (offscreen platform or FOLIO_NO_DIALOGS) so start-up never opens modal dialogs;
/// FOLIO_STARTUP_DIALOGS=1 forces them on.
bool interactiveStartup();
}

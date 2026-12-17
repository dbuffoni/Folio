// Help: six-slide tutorial (FR-APP-17), About dialog, keyboard shortcut cheat sheet (FR-APP-17). The dialogs are QML
// (qml/app/AppTutorialDialog.qml, AppAboutDialog.qml, AppShortcutsDialog.qml); this file supplies their data.
#pragma once
#include <QString>
#include <QVariantList>

namespace folio {
class MainWindow;

QString aboutText();                       // rich-text body of the About dialog (licences, versions)
bool tutorialDone();
void setTutorialDone();
QVariantList tutorialSlides();             // [{icon, title, body, tags[]}], always 6
/// Cheat sheet rows [{text, shortcut}] built from every registered command with a shortcut plus the fixed mouse/scroll keys.
QVariantList shortcutRows(MainWindow& w);
}

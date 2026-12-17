// Folio look: one restrained palette (light + dark), Fusion metrics and a palette-derived style sheet.
// Nothing here hard-codes a widget colour: the style sheet is generated from the active palette.
#pragma once
#include <QPalette>
#include <QString>

namespace folio::theme {
QPalette palette(bool dark);
/// Style sheet derived from `pal` (call after QApplication::setPalette).
QString styleSheet(const QPalette& pal);
/// Brand accent for the current palette (`#2563eb` light, `#6b9bff` dark).
QColor accent(const QPalette& pal);
bool isDark(const QPalette& pal);
/// Whether the platform currently prefers a dark scheme (from the palette the platform gave us).
bool platformPrefersDark(const QPalette& platform);
}

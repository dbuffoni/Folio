// Helpers shared by the quality tests (layout, perf, single instance).
#pragma once
#include <QDir>
#include <QImage>
#include <QString>
#include <QWidget>
#include <cstdlib>

namespace quality {
/// Directory for screenshots: $FOLIO_SHOTS_DIR, else a temp folder. Created on demand.
QString shotsDir();
/// Save `w->grab()` as <shotsDir>/<name>.png; returns the image (null when saving failed).
QImage shot(QWidget* w, const QString& name);
/// Resident set size of this process in MB (from /proc/self/status), -1 if unknown.
double rssMB();
/// Budget multiplier for slow machines: $FOLIO_PERF_SCALE (default 1).
double perfScale();
}

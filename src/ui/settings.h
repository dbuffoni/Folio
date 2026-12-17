#pragma once
#include <QDir>
#include <QSettings>
#include <QString>
#include <QStringList>

namespace folio::settings {
/// Per-user data folder (SQLite, recovery snapshots). `FOLIO_DATA_DIR` overrides it (tests).
QString dataDir();
QSettings& store();                                    // application settings (QSettings, INI under dataDir()/config)
struct Recent { QString path; qint64 opened = 0; int page = 0; double zoom = 0; };
QList<Recent> recentFiles();
void addRecent(const QString& path, int page = 0, double zoom = 0);
void removeRecent(const QString& path);
void clearRecent();
}

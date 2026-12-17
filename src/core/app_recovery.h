// Auto-recovery snapshots (FR-APP-06): plain files in <dataDir>/recovery, written atomically.
#pragma once
#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>

namespace folio::recovery {
struct Entry {
    QString id;
    QString originalPath;   // empty for a document that was never saved
    QString title;
    QDateTime saved;
    QString file;           // snapshot path
    qint64 size = 0;
};
QString dirFor(const QString& dataDir);
QString newId();
/// Atomic: temp file + rename. Returns false on any I/O error.
bool write(const QString& dir, const QString& id, const QByteArray& pdf, const QString& originalPath, const QString& title);
/// Snapshots found on disk, newest first. Entries whose PDF is missing or empty are removed.
QList<Entry> list(const QString& dir);
QByteArray read(const Entry& e);
void remove(const QString& dir, const QString& id);
}

#include "core/app_recovery.h"
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QUuid>

namespace folio::recovery {
QString dirFor(const QString& dataDir) { return dataDir + QStringLiteral("/recovery"); }
QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }

bool write(const QString& dir, const QString& id, const QByteArray& pdf, const QString& originalPath, const QString& title) {
    if (pdf.isEmpty() || id.isEmpty()) return false;
    QDir().mkpath(dir);
    QSaveFile f(dir + "/" + id + ".pdf");
    if (!f.open(QIODevice::WriteOnly) || f.write(pdf) != pdf.size() || !f.commit()) return false;
    QJsonObject o{{"path", originalPath}, {"title", title}, {"saved", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}};
    QSaveFile m(dir + "/" + id + ".json");
    if (!m.open(QIODevice::WriteOnly)) return false;
    m.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
    return m.commit();
}

QList<Entry> list(const QString& dir) {
    QList<Entry> out;
    const QDir d(dir);
    for (const QFileInfo& fi : d.entryInfoList({"*.json"}, QDir::Files)) {
        Entry e; e.id = fi.completeBaseName();
        e.file = d.filePath(e.id + ".pdf");
        QFile f(fi.filePath());
        QJsonObject o;
        if (f.open(QIODevice::ReadOnly)) o = QJsonDocument::fromJson(f.readAll()).object();
        QFileInfo pdf(e.file);
        if (!pdf.exists() || pdf.size() == 0) { remove(dir, e.id); continue; }
        e.originalPath = o.value("path").toString();
        e.title = o.value("title").toString();
        e.saved = QDateTime::fromString(o.value("saved").toString(), Qt::ISODate).toLocalTime();
        if (!e.saved.isValid()) e.saved = pdf.lastModified();
        e.size = pdf.size();
        out << e;
    }
    std::sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) { return a.saved > b.saved; });
    return out;
}

QByteArray read(const Entry& e) { QFile f(e.file); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }

void remove(const QString& dir, const QString& id) {
    QFile::remove(dir + "/" + id + ".pdf");
    QFile::remove(dir + "/" + id + ".json");
}
}

#include "ui/settings.h"
#include <QDateTime>
#include <QFileInfo>
#include <QStandardPaths>

namespace folio::settings {
QString dataDir() {
    QString d = qEnvironmentVariable("FOLIO_DATA_DIR");
    if (d.isEmpty()) d = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(d);
    return d;
}
QSettings& store() {
    static QSettings* s = new QSettings(dataDir() + QStringLiteral("/folio.ini"), QSettings::IniFormat);
    return *s;
}
QList<Recent> recentFiles() {
    QList<Recent> out;
    int n = store().beginReadArray("recent");
    for (int i = 0; i < n; ++i) {
        store().setArrayIndex(i);
        Recent r; r.path = store().value("path").toString(); r.opened = store().value("opened").toLongLong();
        r.page = store().value("page").toInt(); r.zoom = store().value("zoom").toDouble();
        out << r;
    }
    store().endArray();
    return out;
}
static void writeRecent(const QList<Recent>& l) {
    store().remove("recent");
    store().beginWriteArray("recent", int(l.size()));
    for (int i = 0; i < l.size(); ++i) {
        store().setArrayIndex(i);
        store().setValue("path", l[i].path); store().setValue("opened", l[i].opened);
        store().setValue("page", l[i].page); store().setValue("zoom", l[i].zoom);
    }
    store().endArray();
    store().sync();
}
void addRecent(const QString& path, int page, double zoom) {
    auto l = recentFiles();
    QString abs = QFileInfo(path).absoluteFilePath();
    l.removeIf([&](const Recent& r) { return r.path == abs; });
    l.prepend({abs, QDateTime::currentSecsSinceEpoch(), page, zoom});
    while (l.size() > 24) l.removeLast();
    writeRecent(l);
}
void removeRecent(const QString& path) { auto l = recentFiles(); l.removeIf([&](const Recent& r) { return r.path == path; }); writeRecent(l); }
void clearRecent() { writeRecent({}); }
}

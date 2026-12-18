#include "quality_helpers.h"
#include <QFile>
#include <QQuickWindow>
#include <QStandardPaths>
#include <QTextStream>

namespace quality {
QString shotsDir() {
    static QString dir;
    if (dir.isEmpty()) {
        dir = qEnvironmentVariable("FOLIO_SHOTS_DIR");
        if (dir.isEmpty()) dir = QDir::tempPath() + QStringLiteral("/folio-shots");
        QDir().mkpath(dir);
    }
    return dir;
}
QImage shot(QQuickWindow* w, const QString& name) {
    const QImage img = w->grabWindow();
    // FOLIO_THEME=light|dark names the files <name>-<theme>.png so both themes can share one folder
    const QString theme = qEnvironmentVariable("FOLIO_THEME");
    if (!img.isNull()) img.save(shotsDir() + QLatin1Char('/') + name + (theme.isEmpty() ? QString() : QLatin1Char('-') + theme) + QStringLiteral(".png"));
    return img;
}
double rssMB() {
    QFile f(QStringLiteral("/proc/self/status"));
    if (!f.open(QIODevice::ReadOnly)) return -1;
    // /proc files report size 0: atEnd()/readLine() are unreliable, read everything at once
    const QList<QByteArray> lines = f.readAll().split('\n');
    for (const QByteArray& l : lines)
        if (l.startsWith("VmRSS:")) return l.mid(6).trimmed().split(' ').value(0).toDouble() / 1024.0;
    return -1;
}
double perfScale() {
    bool ok = false;
    const double s = qEnvironmentVariable("FOLIO_PERF_SCALE", "1").toDouble(&ok);
    return ok && s > 0 ? s : 1.0;
}
}

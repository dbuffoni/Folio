#include "ui/platformselect.h"
#include <QDir>
#include <QFileInfo>
#include <QLibrary>
#include <QLibraryInfo>

namespace folio::platformselect {

QString choose(const Env& env, const std::function<bool(const QString&)>& pluginExists) {
    if (!env.qpaPlatform.isEmpty()) return {};
    const bool wayland = !env.waylandDisplay.isEmpty() || env.sessionType == QLatin1String("wayland");
    if (!wayland) return {};
    const bool haveX = !env.x11Display.isEmpty() && pluginExists(QStringLiteral("platforms/libqxcb.so"));
    const bool haveWaylandPlugin = pluginExists(QStringLiteral("platforms/libqwayland-egl.so")) || pluginExists(QStringLiteral("platforms/libqwayland-generic.so"));
    // EGL surfaces need the client buffer integration; without it Qt Quick cannot initialise its GL RHI on Wayland.
    const bool haveBuffers = pluginExists(QStringLiteral("wayland-graphics-integration-client/"));
    if (haveWaylandPlugin && haveBuffers) return haveX ? QStringLiteral("wayland;xcb") : QStringLiteral("wayland");
    return haveX ? QStringLiteral("xcb") : QString();
}

void apply() {
    QStringList dirs;
    for (const QString& d : qEnvironmentVariable("QT_PLUGIN_PATH").split(QDir::listSeparator(), Qt::SkipEmptyParts)) dirs << d;
    dirs << QLibraryInfo::path(QLibraryInfo::PluginsPath);
    // a relocated (AppImage) Qt keeps its plugins next to the binary: <prefix>/bin/folio -> <prefix>/plugins
    const QString exe = QFileInfo(QStringLiteral("/proc/self/exe")).canonicalFilePath();
    if (!exe.isEmpty()) dirs << QFileInfo(exe).absolutePath() + QStringLiteral("/../plugins");
    auto exists = [&dirs](const QString& rel) {
        for (const QString& d : dirs) {
            if (rel.endsWith(QLatin1Char('/'))) {
                // the buffer integration must also load: a missing dependency would abort Qt Quick later (seen on Fedora)
                const QDir dir(d + QLatin1Char('/') + rel);
                for (const QString& f : dir.entryList({QStringLiteral("*.so")}, QDir::Files))
                    if (f.contains(QLatin1String("egl")) && QLibrary(dir.filePath(f)).load()) return true;
            } else if (QFileInfo::exists(d + QLatin1Char('/') + rel)) return true;
        }
        return false;
    };
    const Env env{qEnvironmentVariable("QT_QPA_PLATFORM"), qEnvironmentVariable("WAYLAND_DISPLAY"), qEnvironmentVariable("DISPLAY"),
                  qEnvironmentVariable("XDG_SESSION_TYPE")};
    const QString p = choose(env, exists);
    if (!p.isEmpty()) qputenv("QT_QPA_PLATFORM", p.toUtf8());
}

}

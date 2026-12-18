// Picks the Qt platform plugin before QApplication exists, so that a Wayland session whose Qt cannot create GL
// surfaces (typical of a bundled Qt without the Wayland client buffer integration) falls back to XWayland instead of
// aborting in RHI initialisation. An explicit QT_QPA_PLATFORM is always respected.
#pragma once
#include <QString>
#include <QStringList>
#include <functional>

namespace folio::platformselect {

struct Env {
    QString qpaPlatform;      // QT_QPA_PLATFORM
    QString waylandDisplay;   // WAYLAND_DISPLAY
    QString x11Display;       // DISPLAY
    QString sessionType;      // XDG_SESSION_TYPE
};

/// Value to set in QT_QPA_PLATFORM, or an empty string to leave Qt's own choice alone.
/// `pluginExists(relativePath)` tells whether "<plugins>/<relativePath>" (a file, or any file when it ends in '/') exists.
QString choose(const Env& env, const std::function<bool(const QString&)>& pluginExists);

/// Reads the environment and the plugin directories of this installation and exports QT_QPA_PLATFORM when needed.
void apply();

}

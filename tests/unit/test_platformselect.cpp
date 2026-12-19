// Platform plugin choice at start-up: a Wayland session without the Qt Wayland client buffer integration must fall back
// to XWayland instead of aborting (bug "AppImage crash on Wayland").
#include "ui/platformselect.h"
#include <QtTest>
using namespace folio::platformselect;

class TestPlatformSelect : public QObject {
    Q_OBJECT
    static std::function<bool(const QString&)> has(QStringList l) { return [l](const QString& r) { return l.contains(r); }; }
    const QStringList full{"platforms/libqxcb.so", "platforms/libqwayland-egl.so", "wayland-graphics-integration-client/"};
private slots:
    void explicitPlatformIsRespected() { QCOMPARE(choose({"offscreen", "wayland-0", ":0", "wayland"}, has(full)), QString()); }
    void x11SessionIsLeftAlone() { QCOMPARE(choose({"", "", ":0", "x11"}, has(full)), QString()); }
    void waylandWithBufferIntegrationKeepsWaylandAndFallsBack() { QCOMPARE(choose({"", "wayland-0", ":0", "wayland"}, has(full)), QString("wayland;xcb")); }
    void waylandWithoutBufferIntegrationUsesXcb() {
        QCOMPARE(choose({"", "wayland-0", ":0", "wayland"}, has({"platforms/libqxcb.so", "platforms/libqwayland-egl.so"})), QString("xcb"));
    }
    void waylandWithoutWaylandPluginUsesXcb() { QCOMPARE(choose({"", "wayland-0", ":0", ""}, has({"platforms/libqxcb.so"})), QString("xcb")); }
    void noXwaylandLeavesQtAlone() { QCOMPARE(choose({"", "wayland-0", "", "wayland"}, has({"platforms/libqwayland-egl.so"})), QString()); }
    void waylandOnlyWhenNoXcb() {
        QCOMPARE(choose({"", "wayland-0", "", "wayland"}, has({"platforms/libqwayland-egl.so", "wayland-graphics-integration-client/"})), QString("wayland"));
    }
};
QTEST_APPLESS_MAIN(TestPlatformSelect)
#include "test_platformselect.moc"

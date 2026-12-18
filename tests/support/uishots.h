// Helpers for tests that drive the real Qt Quick shell offscreen.
#pragma once
#include "ui/mainwindow.h"
#include "ui/themestate.h"
#include <QDir>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QQuickWindow>
#include <QSet>
#include <functional>
#include <QTest>

namespace uishots {
/// Resize, let QML and the tile renderer settle, grab the window.
inline QImage shoot(folio::MainWindow& w, QSize size, int settleMs = 400) {
    w.resize(size.width(), size.height());
    QTest::qWait(settleMs);
    if (auto* p = w.current()) for (int i = 0; i < 150 && p->view()->pendingTiles() > 0; ++i) QTest::qWait(20);
    QTest::qWait(150);
    return w.window()->grabWindow();
}
inline bool looksPainted(const QImage& img) {
    if (img.isNull() || img.width() < 100) return false;
    QSet<QRgb> colours;
    for (int y = 0; y < img.height(); y += 7) for (int x = 0; x < img.width(); x += 7) colours.insert(img.pixel(x, y));
    return colours.size() > 8;
}
inline QString shotsDir() { return qEnvironmentVariable("FOLIO_SHOTS_DIR"); }
inline void save(const QImage& img, const QString& name) {
    const QString d = shotsDir();
    if (d.isEmpty()) return;
    QDir().mkpath(d);
    img.save(d + QLatin1Char('/') + name + QStringLiteral(".png"));
}
} // namespace uishots

// ---- driving the QML UI from Qt Test --------------------------------------------------------------
#include <QQuickItem>
namespace uitest {
/// Item with objectName `name` anywhere under the window's content item (first match), or nullptr.
inline QQuickItem* find(folio::MainWindow& w, const QString& name) {
    // walk the visual tree: items created by Repeater/Loader delegates have no QObject parent chain to the window
    std::function<QQuickItem*(QQuickItem*)> rec = [&](QQuickItem* it) -> QQuickItem* {
        if (it->objectName() == name) return it;
        for (QQuickItem* c : it->childItems()) if (QQuickItem* r = rec(c)) return r;
        return nullptr;
    };
    return rec(w.window()->contentItem());
}
inline QPoint centerOf(QQuickItem* it) { return it->mapToScene(QPointF(it->width() / 2, it->height() / 2)).toPoint(); }
/// Click the centre of an item (must be visible and enabled).
inline bool click(folio::MainWindow& w, const QString& name, Qt::MouseButton b = Qt::LeftButton) {
    QQuickItem* it = find(w, name);
    if (!it || !it->isVisible()) return false;
    QTest::mouseClick(w.window(), b, {}, centerOf(it));
    return true;
}
inline void settle(int ms = 120) { QTest::qWait(ms); }
}

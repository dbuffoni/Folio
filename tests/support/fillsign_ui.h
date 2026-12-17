// Test helpers for the Fill & Sign QML: search the visual tree (QQuickItem children), which also finds items created by
// Loaders and dialogs, where QObject::findChild does not.
#pragma once
#include "uishots.h"
#include <QQuickItem>

namespace fstest {
inline QQuickItem* findItem(QQuickItem* root, const QString& name) {
    if (!root) return nullptr;
    if (root->objectName() == name) return root;
    for (QQuickItem* c : root->childItems()) if (auto* r = findItem(c, name)) return r;
    return nullptr;
}
inline QQuickItem* find(folio::MainWindow& w, const QString& name) { return findItem(w.window()->contentItem(), name); }
/// Item that exists and is visible (all ancestors too).
inline QQuickItem* vis(folio::MainWindow& w, const QString& name) {
    QQuickItem* it = find(w, name);
    return it && it->isVisible() && it->width() > 0 ? it : nullptr;
}
inline bool click(folio::MainWindow& w, const QString& name, Qt::MouseButton b = Qt::LeftButton) {
    QQuickItem* it = vis(w, name);
    if (!it) return false;
    QTest::mouseClick(w.window(), b, {}, uitest::centerOf(it));
    return true;
}
}

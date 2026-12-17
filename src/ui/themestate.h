// Whether the UI is dark (Light/Dark/System preference + platform), exposed to QML as the `ThemeState` singleton.
// Colours and metrics live in qml/Theme.qml.
#pragma once
#include <QObject>
#include <QQmlEngine>

namespace folio {
class ThemeState : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool dark READ dark NOTIFY darkChanged)
    QML_SINGLETON
    QML_ELEMENT
public:
    static ThemeState& instance();
    static ThemeState* create(QQmlEngine*, QJSEngine*) { auto* t = &instance(); QQmlEngine::setObjectOwnership(t, QQmlEngine::CppOwnership); return t; }
    bool dark() const { return m_dark; }
    void setDark(bool d) { if (d != m_dark) { m_dark = d; emit darkChanged(); } }
signals:
    void darkChanged();
private:
    bool m_dark = false;
};
}

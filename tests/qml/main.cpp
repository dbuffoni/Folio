// Qt Quick Test runner: every tests/qml/tst_*.qml runs against the real Folio.Ui module (qml/*.qml), offscreen.
#include "ui/iconprovider.h"
#include "ui/qmlregister.h"
#include <QQmlEngine>
#include <QtQuickTest>

class Setup : public QObject {
    Q_OBJECT
public:
    Setup() { folio::registerQmlTypes(); }
public slots:
    void qmlEngineAvailable(QQmlEngine* e) { e->addImportPath(QStringLiteral("qrc:/qt/qml")); e->addImageProvider(QStringLiteral("icon"), new folio::IconProvider); }
};
QUICK_TEST_MAIN_WITH_SETUP(folio_qml, Setup)
#include "main.moc"

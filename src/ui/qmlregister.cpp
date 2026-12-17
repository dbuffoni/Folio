#include "ui/qmlregister.h"
#include "ui/actionlist.h"
#include "ui/docview.h"
#include "ui/mainwindow.h"
#include "ui/themestate.h"
#include <QQmlEngine>
#include <QQuickStyle>

namespace folio {
void registerQmlTypes() {
    static bool done = false;
    if (done) return;
    done = true;
    QQuickStyle::setStyle(QStringLiteral("Basic"));
    qmlRegisterType<DocView>("Folio.Ui", 1, 0, "DocView");
    qmlRegisterUncreatableType<ActionList>("Folio.Ui", 1, 0, "ActionList", QStringLiteral("created in C++"));
    qmlRegisterUncreatableType<ProgressTask>("Folio.Ui", 1, 0, "ProgressTask", QStringLiteral("created in C++"));
    qmlRegisterUncreatableType<DocumentPage>("Folio.Ui", 1, 0, "DocumentPage", QStringLiteral("created in C++"));
    qmlRegisterSingletonInstance("Folio.Ui", 1, 0, "ThemeState", &ThemeState::instance());
}
}

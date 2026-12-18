// Security: properties editor, hidden data, passwords, redaction (FR-SEC-01..04, 12). Dialogs are QML (qml/app/App*Dialog.qml).
#pragma once

namespace folio {
class MainWindow;
namespace sec {
void showMetadata(MainWindow& w);
void removeMetadata(MainWindow& w);
void showHidden(MainWindow& w);
void showPassword(MainWindow& w, bool remove);
void showRedactApply(MainWindow& w);
}
}

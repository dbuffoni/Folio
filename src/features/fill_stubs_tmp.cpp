#include "features/fill_ctl.h"
namespace folio::fillsign {
QString createSignatureDialog(QWidget*, const QString&) { return {}; }
sign::Art artFor(const sign::SignatureRec&) { return {}; }
void manageSignaturesDialog(QWidget*) {}
bool showVisualSignatureNote(QWidget*) { return true; }
void editProfilesDialog(QWidget*) {}
QWidget* createAutofillPanel(FillController*) { return nullptr; }
void createTextStampDialog(QWidget*) {}
void manageStampsDialog(QWidget*) {}
void beginSignature(FillController*, const QString&) {}
void beginStamp(FillController*, const sign::Art&, const QString&, const QString&) {}
}
namespace folio::fillsign {
void installSignActions(MainWindow&, QToolBar*) {}
void installProfileActions(MainWindow&, QToolBar*) {}
}

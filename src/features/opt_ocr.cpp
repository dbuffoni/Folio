// OCR entry point (FR-OCR): not available in this build.
#include "features/edit_ui.h"
#include <QMessageBox>
namespace folio::opt {
void showOcr(MainWindow& w) {
    QMessageBox::information(&w, QObject::tr("Recognise text (OCR)"), QObject::tr("Text recognition is not available in this build."));
}
}

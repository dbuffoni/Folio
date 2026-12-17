// Dialogs and panes of the edit / optimise / security areas (declarations shared by the feature files).
#pragma once
#include "ui/mainwindow.h"

namespace folio::edit {
void showFindReplace(MainWindow& w);
void showWatermark(MainWindow& w);
void showHeaderFooter(MainWindow& w);
} // namespace folio::edit
namespace folio::sec {
void showMetadata(MainWindow& w);
void removeMetadata(MainWindow& w);
void showHidden(MainWindow& w);
void showPassword(MainWindow& w, bool remove);
void showRedactApply(MainWindow& w);
}
namespace folio::opt {
void showCompress(MainWindow& w);
void showTables(MainWindow& w, int page, const QRectF& area);
void showOcr(MainWindow& w);
bool runOcr(MainWindow& w, DocumentPage* page, const QList<int>& pages, const QStringList& langs, int dpi);
}

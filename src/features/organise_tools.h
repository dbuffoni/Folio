// Entry points of the dialogs implemented in merge_*, split_* and organise_export_ui.cpp.
#pragma once
#include <QStringList>

namespace folio {
class MainWindow;
class DocumentPage;

void showMergeWizard(MainWindow& w, const QStringList& files = {});
void showSplitWizard(MainWindow& w, DocumentPage* source = nullptr);
void showImagesToPdf(MainWindow& w, const QStringList& files = {});
void showExportImages(MainWindow& w, DocumentPage* source = nullptr);
} // namespace folio

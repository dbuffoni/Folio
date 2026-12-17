// Table extraction (FR-OPT-12), ported from the TypeScript heuristics: ruled grids first, else alignment and gaps.
#pragma once
#include "core/pdfdoc.h"
#include <QStringList>
#include <optional>

namespace folio::opt {

struct TableWord { QString text; QRectF rect; };      // page space (y down)
using Rows = QVector<QStringList>;
struct TableResult { Rows rows; bool ruled = false; QRectF bounds; };

QVector<TableWord> wordsOf(PdfDoc& d, int page, bool* skippedRotated = nullptr);
QVector<QRectF> pageRules(PdfDoc& d, int page);
std::optional<TableResult> detectTable(const QVector<TableWord>& words, const QRectF& area, const QVector<QRectF>& rules);
/// area empty = whole page.
std::optional<TableResult> extractTable(PdfDoc& d, int page, const QRectF& area, bool* skippedRotated = nullptr);

QString toCsv(const Rows& rows, QChar delimiter = ',', bool bom = false);
QString toTsv(const Rows& rows);

// grid editing
Rows square(const Rows& r);
Rows setCell(const Rows& r, int row, int col, const QString& v);
Rows mergeColumns(const Rows& r, int col);
Rows splitColumn(const Rows& r, int col);
Rows deleteRow(const Rows& r, int row);
Rows deleteColumn(const Rows& r, int col);

} // namespace folio::opt

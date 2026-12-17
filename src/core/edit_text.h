// Text editing services (FR-EDT-01..06, 09, 10): runs, replace, add text, whiteout, watermark, header/footer.
#pragma once
#include "core/edit_content.h"
#include <QColor>
#include <QDate>
#include <optional>

namespace folio::edit {

struct TextRun {
    int page = -1;
    QString text;
    QRectF box;                   // page space
    QPointF origin;               // baseline start, page space
    double size = 12;
    QString fontName;             // cleaned (no subset prefix)
    QRgb color = 0xff000000;
    bool bold = false, italic = false, serif = false, mono = false;
    bool horizontal = true;       // editable: horizontal writing mode (any rotation of the line)
    double angle = 0;             // direction of the baseline in page space, degrees clockwise
    QVector<QRectF> charBoxes;
    bool valid() const { return page >= 0 && !text.isEmpty(); }
};
/// All text lines of a page (GUI thread; not for the paint path).
QVector<TextRun> textRuns(PdfDoc& d, int page);
/// True if the page has no selectable text but has images (scanned page).
bool looksScanned(PdfDoc& d, int page);

struct RunStyle {
    bool forceFont = false;       // use `font` instead of the original
    FontSpec font;
    double size = 0;              // 0 = original
    QColor color;                 // invalid = original
    double charSpacing = 0;
};
struct RunPlan {
    bool reused = false;          // original font reused
    QString fontName;             // font that will be used
    double width = 0;             // points
    double available = 0;        // points until margin / next text
    bool overflow = false;
};
/// Decide font and measure the new text without changing anything.
RunPlan planRun(PdfDoc& d, const TextRun& run, const QString& newText, const RunStyle& st);
/// One undo step: removes the original glyphs and writes `newText` (reusing the original font when its glyphs allow).
RunPlan commitRun(PdfDoc& d, const TextRun& run, const QString& newText, const RunStyle& st, const QString& label = {});

/// Add text as page content (baseline-left point in page space, '\n' = new line).
void addTextContent(PdfDoc& d, int page, const QPointF& baseline, const QString& text, const FontSpec& f, double size, const QColor& c);
/// Add text as FreeText annotation.
void addFreeText(PdfDoc& d, int page, const QRectF& rect, const QString& text, double size, const QColor& c);

/// Page colour around `r` (ring just outside the rectangle), for the cover tool.
QColor samplePageColor(PdfDoc& d, int page, const QRectF& r);
/// Cover `r` with `color`; with removeUnder also removes text and images fully covered. One undo step.
void whiteout(PdfDoc& d, int page, const QRectF& r, const QColor& color, bool removeUnder);

// ---- find & replace (FR-EDT-09)
struct ReplaceHit { int page; int line; QRectF box; QString before, after; bool needsFontChange = false; };
QVector<ReplaceHit> findReplacePreview(PdfDoc& d, const QString& find, const QString& with, bool caseSensitive, bool wholeWord);
/// Apply the accepted hits (one undo step). Returns the number replaced.
int applyReplace(PdfDoc& d, const QString& find, const QString& with, bool caseSensitive, bool wholeWord, const QVector<ReplaceHit>& accepted);

// ---- watermark and header/footer (FR-EDT-10)
struct WatermarkOpts {
    QString text; QString imageFile;
    FontSpec font; double size = 64; QColor color = QColor(128, 128, 128);
    double opacity = 0.3, rotation = 45;
    enum Pos { Center, TopLeft, TopCenter, TopRight, BottomLeft, BottomCenter, BottomRight } pos = Center;
    double imageScale = 0.5;      // fraction of page width
    double margin = 36;
    QList<int> pages;             // empty = all
};
void addWatermark(PdfDoc& d, const WatermarkOpts& o);
struct HeaderFooterOpts {
    QString headerLeft, headerCenter, headerRight, footerLeft, footerCenter, footerRight;
    FontSpec font; double size = 10; QColor color = Qt::black;
    double margin = 36;
    QList<int> pages; int firstNumber = 1;
    QString fileName; QDate date;
};
QString expandTokens(const QString& tpl, int page, int pages, const QString& name, const QDate& date, int firstNumber = 1);
void addHeaderFooter(PdfDoc& d, const HeaderFooterOpts& o);

} // namespace folio::edit

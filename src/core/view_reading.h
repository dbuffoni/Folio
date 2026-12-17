// Reading-mode tone post-processing (FR-VIEW-07). Pure QImage code, safe on any thread.
#pragma once
#include <QImage>
#include <QString>

namespace folio::view {
enum Tone { ToneNone = 0, ToneSepia = 1, ToneHighContrast = 2 };
/// In-place on a Format_RGB32 / ARGB32 image. Sepia multiplies by a warm paper colour (colours survive, white becomes
/// cream); high contrast pushes every channel through a steep curve so text is black and paper is white.
void applyTone(QImage& img, int tone);
}

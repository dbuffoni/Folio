#include "core/view_reading.h"
#include <algorithm>
#include <array>

namespace folio::view {
void applyTone(QImage& img, int tone) {
    if (tone == ToneNone || img.isNull()) return;
    if (img.format() != QImage::Format_RGB32 && img.format() != QImage::Format_ARGB32) img = img.convertToFormat(QImage::Format_RGB32);
    std::array<uchar, 256> lr{}, lg{}, lb{};
    for (int v = 0; v < 256; ++v) {
        if (tone == ToneSepia) {
            lr[v] = uchar(v * 244 / 255); lg[v] = uchar(v * 232 / 255); lb[v] = uchar(v * 206 / 255);
        } else {
            int o = v <= 80 ? 0 : (v >= 175 ? 255 : (v - 80) * 255 / 95);
            lr[v] = lg[v] = lb[v] = uchar(o);
        }
    }
    const int w = img.width(), h = img.height();
    for (int y = 0; y < h; ++y) {
        QRgb* line = reinterpret_cast<QRgb*>(img.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const QRgb c = line[x];
            line[x] = qRgba(lr[qRed(c)], lg[qGreen(c)], lb[qBlue(c)], qAlpha(c));
        }
    }
}
}

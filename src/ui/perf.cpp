#include "ui/perf.h"
#include <QStringList>
#include <algorithm>

namespace folio::perf {
LatencyMeter& LatencyMeter::instance() { static LatencyMeter m; return m; }

void LatencyMeter::begin(const char* kind) {
    if (m_pending) return;               // keep the oldest unpainted input
    m_pending = true; m_pendingKind = QString::fromLatin1(kind); m_timer.start();
}
void LatencyMeter::done() {
    if (!m_pending) return;
    record(m_pendingKind, m_timer.nsecsElapsed() / 1e6);
    m_pending = false;
}
void LatencyMeter::record(const QString& kind, double ms) {
    auto& v = m_samples[kind];
    v.push_back(ms);
    if (v.size() > 5000) v.remove(0, 1000);
}
Stats LatencyMeter::stats(const QString& kind) const {
    Stats s;
    auto v = m_samples.value(kind);
    if (v.isEmpty()) return s;
    std::sort(v.begin(), v.end());
    s.count = int(v.size());
    s.p50 = v[v.size() / 2];
    s.p95 = v[std::min<qsizetype>(v.size() - 1, qsizetype(v.size() * 0.95))];
    s.max = v.back();
    double sum = 0; for (double d : v) sum += d; s.mean = sum / v.size();
    return s;
}
QStringList LatencyMeter::kinds() const { return m_samples.keys(); }
void LatencyMeter::reset() { m_samples.clear(); m_pending = false; }
QString LatencyMeter::report() const {
    QString r;
    for (const auto& k : kinds()) {
        auto s = stats(k);
        r += QStringLiteral("%1: n=%2 p50=%3ms p95=%4ms max=%5ms\n").arg(k).arg(s.count).arg(s.p50, 0, 'f', 1).arg(s.p95, 0, 'f', 1).arg(s.max, 0, 'f', 1);
    }
    return r;
}
}

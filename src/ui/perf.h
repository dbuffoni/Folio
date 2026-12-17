// Input-to-paint latency meter. Responsiveness is the reason for the Qt port, so it is measured, not assumed.
// Views call begin("scroll") when an input event arrives and done() after the next paint has finished; the
// meter keeps the samples per kind. Tests and the profiler overlay (Ctrl+Alt+Shift+P) read them.
#pragma once
#include <QElapsedTimer>
#include <QHash>
#include <QMap>
#include <QString>
#include <QVector>

namespace folio::perf {
struct Stats { int count = 0; double p50 = 0, p95 = 0, max = 0, mean = 0; };

class LatencyMeter {
public:
    static LatencyMeter& instance();
    void begin(const char* kind);
    void done();                         // call at the end of a paintEvent
    void record(const QString& kind, double ms);
    Stats stats(const QString& kind) const;
    QStringList kinds() const;
    void reset();
    QString report() const;              // multi-line, human readable
private:
    QElapsedTimer m_timer;
    QString m_pendingKind;
    bool m_pending = false;
    QMap<QString, QVector<double>> m_samples;
};
}

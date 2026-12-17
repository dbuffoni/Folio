#include "core/view_search.h"
#include <QElapsedTimer>
#include <QHash>
#include <QMutexLocker>
#include <QThread>

namespace folio::view {
namespace {
void appendNormalised(QChar c, int index, QString& t, QVector<int>& map) {
    static const QHash<char16_t, const char*> lig = {{0xFB00, "ff"}, {0xFB01, "fi"}, {0xFB02, "fl"}, {0xFB03, "ffi"}, {0xFB04, "ffl"}, {0xFB05, "st"}, {0xFB06, "st"}};
    if (c == QChar(0x00A0) || c == QChar(0x202F) || c == QChar(0x2009)) { t += ' '; map << index; return; }
    if (c == QChar(0x00AD)) return;   // soft hyphen
    auto it = lig.constFind(c.unicode());
    if (it != lig.constEnd()) { for (const char* p = *it; *p; ++p) { t += QChar(*p); map << index; } return; }
    t += c; map << index;
}
}

QVector<SearchHit> searchPage(const PdfDoc& doc, int page, const SearchOptions& o) {
    QVector<SearchHit> hits;
    if (o.needle.isEmpty()) return hits;
    QString needle;
    { QVector<int> dummy; for (QChar c : o.needle) appendNormalised(c, 0, needle, dummy); }
    const Qt::CaseSensitivity cs = o.caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive;
    for (const TextLine& ln : doc.textLines(page)) {
        QString t; QVector<int> map;
        for (int i = 0; i < ln.chars.size(); ++i) appendNormalised(ln.chars[i].ch, i, t, map);
        int from = 0;
        while ((from = t.indexOf(needle, from, cs)) >= 0) {
            const int to = from + int(needle.size());
            const bool ok = !o.wholeWord || ((from == 0 || !t[from - 1].isLetterOrNumber()) && (to >= t.size() || !t[to].isLetterOrNumber()));
            if (ok) {
                SearchHit h; h.page = page;
                for (int i = from; i < to; ++i) h.rect = h.rect.united(ln.chars[map[i]].box);
                const int b0 = std::max(0, from - 36), a1 = std::min<int>(t.size(), to + 56);
                h.before = (b0 > 0 ? QStringLiteral("…") : QString()) + t.mid(b0, from - b0).simplified();
                if (!h.before.isEmpty() && t.mid(b0, from - b0).endsWith(' ')) h.before += ' ';
                h.match = t.mid(from, to - from);
                h.after = t.mid(to, a1 - to).simplified();
                if (t.mid(to, 1) == QStringLiteral(" ") && !h.after.isEmpty()) h.after.prepend(' ');
                if (a1 < t.size()) h.after += QStringLiteral("…");
                hits.push_back(h);
            }
            from = std::max(to, from + 1);
        }
    }
    return hits;
}

SearchRunner::SearchRunner(PdfDoc* doc, QObject* parent) : QObject(parent), m_doc(doc) {
    qRegisterMetaType<QVector<folio::view::SearchHit>>("QVector<folio::view::SearchHit>");
    qRegisterMetaType<QVector<SearchHit>>();
}

SearchRunner::~SearchRunner() { cancel(); if (m_job) QMutexLocker l(&m_job->run); }

void SearchRunner::cancel() {
    if (m_job) m_job->cancel = true;
    ++m_id;                    // late deliveries from the old job are ignored
    m_running = false;
}

void SearchRunner::start(const SearchOptions& o, int startPage) {
    cancel();
    if (o.needle.isEmpty()) return;
    m_src = sourceFor(*m_doc, &m_src);
    auto job = std::make_shared<Job>();
    m_job = job;
    m_running = true;
    const int id = m_id;
    const DocSource src = m_src;
    const int total = m_doc->pageCount();
    QPointer<SearchRunner> self(this);
    runAsync([=] {
        QMutexLocker run(&job->run);
        auto post = [&](auto fn) { if (self) QMetaObject::invokeMethod(self.data(), fn, Qt::QueuedConnection); };
        bool cancelled = false;
        std::unique_ptr<PdfDoc> d(src.open());
        if (d) {
            QElapsedTimer tick; tick.start();
            for (int k = 0; k < total; ++k) {
                if (job->cancel) { cancelled = true; break; }
                const int page = (startPage + k) % total;
                QVector<SearchHit> h;
                try { h = searchPage(*d, page, o); } catch (const std::exception& e) { qWarning("search page %d failed: %s", page, e.what()); }
                if (!h.isEmpty()) post([=] { if (self) self->onPage(id, h); });
                if (tick.elapsed() > 40 || k + 1 == total) { tick.restart(); post([=] { if (self) self->onProgress(id, k + 1, total); }); }
            }
        } else cancelled = true;
        post([=] { if (self) self->onFinished(id, cancelled); });
    });
}

void SearchRunner::onPage(int id, const QVector<SearchHit>& hits) { if (id == m_id) emit pageHits(id, hits); }
void SearchRunner::onProgress(int id, int done, int total) { if (id == m_id) emit progress(id, done, total); }
void SearchRunner::onFinished(int id, bool cancelled) { if (id != m_id) return; m_running = false; emit finished(id, cancelled); }
}

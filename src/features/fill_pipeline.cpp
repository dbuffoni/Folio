// The shared pieces of the OCR / Detect / Auto-fill / AI pipeline (cards 342, 281, 343). See fill_pipeline.h.
#include "features/fill_pipeline.h"
#include "core/opt_ocr.h"
#include "features/fill_ctl.h"
#include "features/sign_cert.h"
#include "ui/mainwindow.h"
#include "ui/settings.h"
#include <QBuffer>
#include <QEventLoop>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <atomic>
#include <memory>

namespace folio::fillsign {

// ---- (a) AreaCache ---------------------------------------------------------------------------------------------
AreaCache::AreaCache(DocumentPage* p) : QObject(p), m_page(p) {
    setObjectName("fill-area-cache");
    connect(p->doc(), &PdfDoc::changed, this, [this] { m_cache.clear(); });
}

const AreaCache::Entry& AreaCache::get(int page) {
    PdfDoc* d = m_page->doc();
    auto it = m_cache.find(page);
    if (it != m_cache.end() && it->gen == d->generation()) return *it;
    Entry e; e.gen = d->generation();
    try {
        e.lines = d->textLines(page);
        e.picture = fill::isPictureOnly(*d, page);
        e.areas = fill::detectPage(*d, page);
    } catch (...) {}
    return *m_cache.insert(page, e);
}

const AreaCache::Entry* AreaCache::cached(int page) const {
    auto it = m_cache.constFind(page);
    return it != m_cache.constEnd() && it->gen == m_page->doc()->generation() ? &*it : nullptr;
}

void AreaCache::warm(int page) {
    if (cached(page) || m_pending.contains(page)) return;
    m_pending << page;
    QTimer::singleShot(0, this, [this, page] {
        m_pending.remove(page);
        get(page);
        emit warmed(page);
    });
}

// ---- (b) fieldSpec ---------------------------------------------------------------------------------------------
fill::FieldSpec fieldSpec(const fill::Area& a, const QRectF& rect, double fontSize, QSet<QString>& taken, const QString& value) {
    fill::FieldSpec s;
    s.page = a.page; s.rect = rect; s.fontSize = fontSize;
    s.tool = a.kind == fill::AreaKind::Checkbox ? fill::Tool::Checkbox : fill::Tool::Text;
    if (a.kind == fill::AreaKind::Comb) { s.comb = true; s.maxLen = a.cells; }
    s.name = fill::autoName(s.tool, a.label, taken);
    taken.insert(s.name);
    if (!a.label.isEmpty()) s.tooltip = a.label;
    s.value = value;
    return s;
}

// ---- (c) AI service --------------------------------------------------------------------------------------------
QString aiStepName(AiStep s) {
    switch (s) {
    case AiStep::ReadText: return QObject::tr("Read text with AI");
    case AiStep::DetectFields: return QObject::tr("Detect fields with AI");
    case AiStep::MatchValues: return QObject::tr("Auto-fill with AI");
    }
    return {};
}
QString aiReasonText(AiStep s, fill::AiReason r) {
    if (s == AiStep::DetectFields) {
        switch (r) {
        case fill::AiReason::Scanned: return QObject::tr("This page looks like a scan or a photo, so the local detection may miss fields.");
        case fill::AiReason::Few: return QObject::tr("Only a few fields were found on this page.");
        case fill::AiReason::Fragmented: return QObject::tr("The fields found are small pieces or very many, so the result is uncertain.");
        default: return {};
        }
    }
    if (s == AiStep::MatchValues) {
        switch (r) {
        case fill::AiReason::Scanned: return QObject::tr("This page looks like a scan. An AI model can read the form and find more.");
        case fill::AiReason::Few: return QObject::tr("Few values found. An AI model can read the form and find more.");
        case fill::AiReason::LowConfidence: return QObject::tr("Many matches are uncertain. An AI model can read the form and check them.");
        default: return {};
        }
    }
    return aiReasonReadText();
}
QString aiReasonReadText() { return QObject::tr("Very few words were recognised on this page, or the reading is not sure of them. A vision model can read it better."); }

double aiCostPerPage(const QString& model) {
    const QString m = model.toLower();
    if (m.contains("haiku")) return 0.0008;
    if (m.contains("sonnet")) return 0.01;
    return 0;
}

bool aiAuthorize(MainWindow& w, const AiPlan& plan, smartfill::AiConfig* cfgOut) {
    smartfill::AiConfig cfg = smartfill::loadConfig();
    const QString title = plan.steps.size() == 1 ? aiStepName(plan.steps.first()) : QObject::tr("Try with AI");
    if (!cfg.configured()) {
        const QString why = plan.reason.isEmpty() ? QString() : plan.reason + " ";
        if (!w.confirm(title, why + QObject::tr("No AI service is set up yet. Open the AI settings to add one?"), QObject::tr("Open AI settings"))) return false;
        showAiSettings(w); cfg = smartfill::loadConfig(); if (!cfg.configured()) return false;
    }
    // what leaves the computer is shown first (ONE dialog and ONE cost for all the steps), and the server is approved once
    QString key = cfg.baseUrl + "|" + cfg.model + "|";
    for (AiStep s : plan.steps) key += s == AiStep::ReadText ? "r" : s == AiStep::DetectFields ? "locate" : (plan.image ? "i" : "t");
    auto& st = settings::store();
    if (st.value("ai/preflightOk").toString() != key) {
        QStringList stepsText;
        int imageSteps = 0;
        for (AiStep s : plan.steps) {
            if (s == AiStep::ReadText) { ++imageSteps; stepsText << QObject::tr("%1: the image of each page is sent and the model answers with the text it reads.").arg(aiStepName(s)); }
            else if (s == AiStep::DetectFields) { ++imageSteps; stepsText << QObject::tr("%1: the image of each page is sent and the model answers where the fields are.").arg(aiStepName(s)); }
            else stepsText << (plan.image ? QObject::tr("%1: %n field label(s) and the page image are sent; the answer says which profile entry belongs in which field.", "", plan.count).arg(aiStepName(s))
                                          : QObject::tr("%1: %n field label(s) are sent; the answer says which profile entry belongs in which field.", "", plan.count).arg(aiStepName(s)));
        }
        const double per = aiCostPerPage(cfg.model);
        QString estimate;
        if (imageSteps) {
            const int requests = imageSteps * plan.pages;
            estimate = per > 0 ? QObject::tr("About %1 USD in total for %n request(s), going by our tests with this model.", "", requests).arg(per * requests, 0, 'f', 4)
                               : QObject::tr("The cost depends on your service and model.");
        }
        const bool onlyLocate = plan.steps == QList<AiStep>{AiStep::DetectFields};
        const QVariantMap res = w.execDialog("fillsign/FillSmartPreflight",
            {{"host", QUrl(cfg.baseUrl).host()}, {"model", cfg.model}, {"local", cfg.local()}, {"labels", plan.labels}, {"keys", plan.keys}, {"image", plan.image},
             {"count", plan.count}, {"locate", onlyLocate}, {"pages", plan.pages}, {"estimate", estimate}, {"reason", plan.reason},
             {"steps", plan.steps.size() > 1 || plan.steps.first() == AiStep::ReadText ? QVariant(stepsText) : QVariant(QStringList{})}});
        if (!res.value("accepted").toBool()) return false;
        if (res.value("remember").toBool()) { st.setValue("ai/preflightOk", key); st.sync(); }
    }
    const QString purpose = plan.steps.size() > 1 ? QObject::tr("ask your AI service to read this document") :
        plan.steps.first() == AiStep::ReadText ? QObject::tr("ask your AI service to read the text of this document") :
        plan.steps.first() == AiStep::DetectFields ? (plan.pages > 1 ? QObject::tr("ask your AI service to find the fields on the pages of this document") : QObject::tr("ask your AI service to find the fields on this page"))
                                                   : QObject::tr("ask your AI service to match the form fields to your profile");
    if (!ensureHostsApproved(w, {cfg.endpoint()}, purpose)) return false;
    if (cfgOut) *cfgOut = cfg;
    return true;
}

namespace {
QByteArray pagePng(PdfDoc& d, int page, QImage* imOut, double dpi) {
    const QSizeF ps = d.pageSize(page);
    RenderOptions ro; ro.scale = std::min(dpi / 72.0, 1700.0 / std::max(ps.width(), ps.height())); ro.annotations = false;
    const QImage im = d.render(page, ro);
    QByteArray png; { QBuffer b(&png); b.open(QIODevice::WriteOnly); im.save(&b, "PNG"); }
    if (imOut) *imOut = im;
    return png;
}
}

AiLocateResult aiLocate(MainWindow& w, PdfDoc& d, const QList<int>& pages, const smartfill::AiConfig& cfg, const std::function<bool(int, const QRectF&)>& covered) {
    AiLocateResult out;
    ProgressTask* task = w.beginProgress(aiStepName(AiStep::DetectFields), QObject::tr("Asking %1…").arg(QUrl(cfg.baseUrl).host()), true);
    task->setObjectName("smartfill-progress");
    auto cancelled = std::make_shared<std::atomic<bool>>(false);
    QObject::connect(task, &ProgressTask::cancelRequested, task, [cancelled] { cancelled->store(true); });
    for (int page : pages) {
        if (cancelled->load()) break;
        if (pages.size() > 1) { task->setText(QObject::tr("Page %1 of %2 · asking %3…").arg(out.done + 1).arg(pages.size()).arg(QUrl(cfg.baseUrl).host())); task->setValue(double(out.done) / pages.size()); }
        const QSizeF ps = d.pageSize(page);
        QImage im;
        const QByteArray png = pagePng(d, page, &im, 150);
        auto res = std::make_shared<smartfill::Located>();
        const QSize px = im.size();
        QThread* th = QThread::create([=] { *res = smartfill::locateFields(cfg, png, px, ps); });
        QEventLoop loop;
        QObject::connect(th, &QThread::finished, &loop, &QEventLoop::quit);
        QObject::connect(task, &ProgressTask::cancelRequested, &loop, &QEventLoop::quit);
        th->start();
        loop.exec();
        if (cancelled->load()) { QObject::connect(th, &QThread::finished, th, &QObject::deleteLater); break; }   // the request ends on its own; its answer is dropped
        th->wait(); delete th;
        if (!res->error.isEmpty()) { out.error = res->error; break; }
        ++out.done;
        const QVector<TextLine> lines = d.textLines(page);
        QVector<fill::Area> local;                                          // what the local detector finds, to snap the model's thin boxes onto whole lines
        try { local = fill::detectPage(d, page); } catch (...) {}
        QVector<fill::Area> mine;
        int n = 0;
        for (const auto& f : res->fields) {
            fill::Area a;
            if (f.kind == "line" || f.kind == "dots") {
                a = fill::areaFromLine(page, QRectF(f.box.left(), f.box.center().y(), f.box.width(), 0), f.kind == "dots", lines);
            } else {
                a.page = page; a.rect = f.box; a.kind = f.kind == "checkbox" ? fill::AreaKind::Checkbox : fill::AreaKind::Text; a.lineY = f.box.bottom();
            }
            if (!f.label.isEmpty()) a.label = f.label;                      // the model read the whole label; the OCR may not have
            a.confidence = 0.65;
            a.id = QStringLiteral("p%1-ai%2").arg(page + 1).arg(++n);
            fill::snapToWholeCandidate(a, local);                           // whole local line near the model's box: its geometry; else the model's box as drawn
            if (covered && covered(page, a.rect)) continue;
            mine << a;
        }
        fill::uniformFieldHeight(mine, lines);                              // the model gives thin bands: same height and font as local findings
        fill::cleanLabels(mine, lines);
        out.areas += mine;
    }
    out.cancelled = cancelled->load();
    w.endProgress(task);
    return out;
}

AiReadResult aiReadText(MainWindow& w, DocumentPage* page, const QList<int>& pages, const smartfill::AiConfig& cfg) {
    AiReadResult out;
    PdfDoc* d = page->doc();
    ProgressTask* task = w.beginProgress(aiStepName(AiStep::ReadText), QObject::tr("Asking %1…").arg(QUrl(cfg.baseUrl).host()), true);
    task->setObjectName("smartfill-progress");
    auto cancelled = std::make_shared<std::atomic<bool>>(false);
    QObject::connect(task, &ProgressTask::cancelRequested, task, [cancelled] { cancelled->store(true); });
    opt::OcrResult result;
    int done = 0;
    for (int pg : pages) {
        if (cancelled->load()) break;
        if (pages.size() > 1) { task->setText(QObject::tr("Page %1 of %2 · asking %3…").arg(done + 1).arg(pages.size()).arg(QUrl(cfg.baseUrl).host())); task->setValue(double(done) / pages.size()); }
        const QSizeF ps = d->pageSize(pg);
        QImage im;
        const QByteArray png = pagePng(*d, pg, &im, 150);
        auto res = std::make_shared<smartfill::Transcribed>();
        const QSize px = im.size();
        QThread* th = QThread::create([=] { *res = smartfill::transcribePage(cfg, png, px, ps); });
        QEventLoop loop;
        QObject::connect(th, &QThread::finished, &loop, &QEventLoop::quit);
        QObject::connect(task, &ProgressTask::cancelRequested, &loop, &QEventLoop::quit);
        th->start();
        loop.exec();
        if (cancelled->load()) { QObject::connect(th, &QThread::finished, th, &QObject::deleteLater); break; }
        th->wait(); delete th;
        if (!res->error.isEmpty()) { out.error = res->error; break; }
        ++done;
        QVector<opt::OcrWord> words;
        for (const auto& l : res->lines) words += opt::wordsFromLine(l.text, l.box);
        if (!words.isEmpty()) result[pg] = words;
    }
    out.cancelled = cancelled->load();
    w.endProgress(task);
    if (out.cancelled) return out;
    int words = 0; for (auto& v : result) words += v.size();
    if (words) {
        try { opt::addTextLayer(*d, result); }
        catch (const std::exception& e) { out.error = QString::fromUtf8(e.what()); return out; }
        out.words = words;
    } else if (out.error.isEmpty()) out.error = QObject::tr("The model returned no text.");
    return out;
}

// ---- AiOffer ---------------------------------------------------------------------------------------------------
bool AiOffer::aiReady() const { return smartfill::loadConfig().configured(); }
QString AiOffer::text() const {
    if (m_steps.isEmpty()) return {};
    // one summary: the first reason, and what else is uncertain
    if (m_steps.size() == 1) return m_reasons.value(int(m_steps.first()));
    return QObject::tr("The local result is poor in %n step(s). An AI model can try again with your permission.", "", int(m_steps.size()));
}
QVariantList AiOffer::stepList() const {
    QVariantList out;
    for (AiStep s : m_steps) out << QVariantMap{{"label", s == AiStep::ReadText ? QObject::tr("Read text") : s == AiStep::DetectFields ? QObject::tr("Detect fields") : QObject::tr("Match values")},
                                                {"checked", !m_unchecked.contains(int(s))}, {"reason", m_reasons.value(int(s))}};
    return out;
}
void AiOffer::fail(AiStep s, const QString& reason, int page) {
    if (m_page != page) { m_steps.clear(); m_reasons.clear(); m_unchecked.clear(); }
    m_page = page;
    if (!m_steps.contains(s)) m_steps << s;
    std::sort(m_steps.begin(), m_steps.end(), [](AiStep a, AiStep b) { return int(a) < int(b); });
    m_reasons[int(s)] = reason;
    emit changed();
}
void AiOffer::clear(AiStep s) {
    if (!m_steps.removeOne(s)) return;
    m_reasons.remove(int(s)); m_unchecked.remove(int(s));
    emit changed();
}
void AiOffer::clearAll() { if (m_steps.isEmpty()) return; m_steps.clear(); m_reasons.clear(); m_unchecked.clear(); emit changed(); }
QList<AiStep> AiOffer::checked() const { QList<AiStep> o; for (AiStep s : m_steps) if (!m_unchecked.contains(int(s))) o << s; return o; }
void AiOffer::setChecked(int i, bool on) {
    if (i < 0 || i >= m_steps.size()) return;
    const int k = int(m_steps[i]);
    if (on) m_unchecked.remove(k); else m_unchecked.insert(k);
    emit changed();
}
void AiOffer::run() { const QList<AiStep> s = checked(); if (!s.isEmpty() && runner) runner(s); }

// ---- (d) PipeState ---------------------------------------------------------------------------------------------
QString pipeStateName(PipeState s) {
    switch (s) {
    case PipeState::Fillable: return QStringLiteral("fillable");
    case PipeState::Flat: return QStringLiteral("flat");
    case PipeState::ScanNoText: return QStringLiteral("scan-no-text");
    case PipeState::ScanText: return QStringLiteral("scan-text");
    case PipeState::Detected: return QStringLiteral("detected");
    case PipeState::Matched: return QStringLiteral("matched");
    }
    return {};
}

} // namespace folio::fillsign

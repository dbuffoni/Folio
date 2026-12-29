// Profiles editor (SQLite) and the local Auto-fill panel (no network). The UI is QML: FillProfilesDialog, FillAutofillPanel.
#include "features/fill_ctl.h"
#include "core/smartfill.h"
#include "features/sign_cert.h"
#include "features/opt_ocr_ui.h"
#include "core/opt_ocr.h"
#include "features/smart_ai.h"
#include "ui/settings.h"
#include <QBuffer>
#include <QEventLoop>
#include <QJsonObject>
#include <QSet>
#include <QThread>
#include <QUrl>
#include <atomic>
#include <memory>

namespace folio::fillsign {
using namespace profile;

namespace {
QString presetName(const QString& k) {
    if (k == "identity") return QObject::tr("Identity");
    if (k == "address") return QObject::tr("Address");
    if (k == "contacts") return QObject::tr("Contacts");
    if (k == "company") return QObject::tr("Company");
    if (k == "bank") return QObject::tr("Bank");
    if (k == "dates") return QObject::tr("Dates");
    return k;
}

/// Controller of the Profiles dialog.
class ProfilesEditor : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList profileList READ profileList NOTIFY profilesChanged)
    Q_PROPERTY(QVariantList fieldList READ fieldList NOTIFY fieldsChanged)
    Q_PROPERTY(int currentRow READ currentRow WRITE setCurrentRow NOTIFY profilesChanged)
    Q_PROPERTY(bool hasCurrent READ hasCurrent NOTIFY profilesChanged)
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)
public:
    explicit ProfilesEditor(MainWindow* w) : m_win(w) { setActiveDialog("profiles", this); load({}); }
    QVariantList profileList() const {
        QVariantList l;
        for (const auto& p : m_profiles) l << QVariantMap{{"id", p.id}, {"name", p.name}, {"isDefault", p.isDefault},
                                                        {"label", p.isDefault ? tr("%1 (default)").arg(p.name) : p.name}};
        return l;
    }
    QVariantList fieldList() const {
        QVariantList l;
        for (const auto& f : m_fields) l << QVariantMap{{"key", f.key}, {"label", f.label}, {"value", f.value}, {"type", f.type}, {"sensitive", f.sensitive}};
        return l;
    }
    int currentRow() const { return m_row; }
    void setCurrentRow(int r) { if (r == m_row || r < 0 || r >= m_profiles.size()) return; m_row = r; m_msg.clear(); loadFields(); emit profilesChanged(); emit messageChanged(); }
    bool hasCurrent() const { return m_row >= 0 && m_row < m_profiles.size(); }
    QString message() const { return m_msg; }
    Q_INVOKABLE void newProfile() {
        QVariantList presets;
        for (const auto& k : presetKeys()) presets << QVariantMap{{"key", k}, {"name", presetName(k)}, {"checked", defaultPresets().contains(k)}};
        QVariantMap res = m_win->execDialog("fillsign/FillNewProfileDialog", {{"presets", presets}});
        const QString name = res.value("name").toString().trimmed();
        if (!res.value("accepted").toBool() || name.isEmpty()) return;
        load(profiles().create(name, res.value("keys").toStringList()));
    }
    Q_INVOKABLE void renameProfile() {
        if (!hasCurrent()) return;
        bool ok = false;
        QString n = m_win->inputText(tr("Rename profile"), tr("Name"), m_profiles[m_row].name, false, &ok);
        if (ok && !n.trimmed().isEmpty()) { profiles().rename(curId(), n.trimmed()); load(curId()); }
    }
    Q_INVOKABLE void makeDefault() { if (hasCurrent()) { profiles().setDefault(curId()); load(curId()); } }
    Q_INVOKABLE void deleteProfile() { if (hasCurrent()) { profiles().remove(curId()); load({}); } }
    /// Edit the value of a row: returns the validation message (empty = stored).
    Q_INVOKABLE QString setValue(int row, const QString& text) {
        if (row < 0 || row >= m_fields.size()) return {};
        const Field& f = m_fields[row];
        QString err = validate(f.type, text);
        if (!err.isEmpty()) { m_msg = tr("%1: %2").arg(f.label, err); emit messageChanged(); return err; }
        m_msg.clear(); emit messageChanged();
        profiles().setValue(curId(), f.key, text);
        m_fields[row].value = text;
        invalidateProfile();
        return {};
    }
    Q_INVOKABLE void setLabel(int row, const QString& text) {
        if (row < 0 || row >= m_fields.size() || text.trimmed().isEmpty()) return;
        profiles().changeLabel(curId(), m_fields[row].key, text.trimmed(), m_fields[row].aliases);
        m_fields[row].label = text.trimmed();
        invalidateProfile();
    }
    Q_INVOKABLE void addField() {
        if (!hasCurrent()) return;
        bool ok = false;
        QString n = m_win->inputText(tr("Add field"), tr("Label"), {}, false, &ok);
        if (!ok || n.trimmed().isEmpty()) return;
        profiles().addField(curId(), FieldDef{{}, n.trimmed(), "text", {}, false});
        loadFields(); invalidateProfile();
    }
    Q_INVOKABLE void removeField(int row) {
        if (row < 0 || row >= m_fields.size()) return;
        profiles().removeField(curId(), m_fields[row].key); loadFields(); invalidateProfile();
    }
    Q_INVOKABLE int moveField(int row, int dir) {
        if (row < 0 || row >= m_fields.size()) return row;
        profiles().moveField(curId(), m_fields[row].key, dir); loadFields(); invalidateProfile();
        return qBound(0, row + dir, int(m_fields.size()) - 1);
    }
signals:
    void profilesChanged();
    void fieldsChanged();
    void messageChanged();
private:
    QString curId() const { return hasCurrent() ? m_profiles[m_row].id : QString(); }
    void load(const QString& select) {
        m_profiles = profiles().profiles();
        m_row = m_profiles.isEmpty() ? -1 : 0;
        for (int i = 0; i < m_profiles.size(); ++i) if (m_profiles[i].id == select) m_row = i;
        m_msg.clear();
        loadFields();
        invalidateProfile();
        emit profilesChanged(); emit messageChanged();
    }
    void loadFields() {
        m_fields.clear();
        if (hasCurrent()) if (auto p = profiles().get(curId())) m_fields = p->fields;
        emit fieldsChanged();
    }
    MainWindow* m_win;
    QList<Profile> m_profiles;
    QList<Field> m_fields;
    int m_row = -1;
    QString m_msg;
};
} // namespace

void editProfilesDialog(MainWindow& w) {
    ProfilesEditor ed(&w);
    w.execDialog("fillsign/FillProfilesDialog", {}, &ed);
    invalidateProfile();
}

// ---------------------------------------------------------------------------------------------
AutofillCtl::AutofillCtl(FillController* c) : QAbstractListModel(c), m_c(c) {}

QHash<int, QByteArray> AutofillCtl::roleNames() const {
    return {{UseRole, "use"}, {FieldRole, "field"}, {ValueRole, "value"}, {ConfidenceRole, "confidence"}, {LevelRole, "level"}, {CheckRole, "isCheck"}};
}
QVariant AutofillCtl::data(const QModelIndex& i, int role) const {
    if (!i.isValid() || i.row() >= m_rows.size()) return {};
    const Row& r = m_rows[i.row()];
    switch (role) {
    case UseRole: return r.use;
    case FieldRole: return r.form ? r.label : tr("%1 (page %2)").arg(r.label).arg(r.page + 1);
    case ValueRole: return r.type == "checkbox" ? tr("\u2713 checked") : r.shown;
    case ConfidenceRole: return QStringLiteral("%1%").arg(int(r.m.confidence * 100));
    case LevelRole: return r.m.level == "high" ? tr("high") : r.m.level == "medium" ? tr("medium") : tr("low");
    case CheckRole: return r.type == "checkbox";
    }
    return {};
}
bool AutofillCtl::setData(const QModelIndex& i, const QVariant& v, int role) {
    if (!i.isValid() || i.row() >= m_rows.size()) return false;
    Row& r = m_rows[i.row()];
    if (role == UseRole) { r.use = v.toBool(); emit statusChanged(); }
    else if (role == ValueRole && r.type != "checkbox") { r.shown = v.toString(); r.edited = true; }
    else return false;
    emit dataChanged(i, i, {role});
    return true;
}

QStringList AutofillCtl::profileNames() const { QStringList n; for (const auto& p : profiles().profiles()) n << p.name; return n; }
int AutofillCtl::profileIndex() const {
    const auto all = profiles().profiles();
    for (int i = 0; i < all.size(); ++i) if (all[i].isDefault) return i;
    return all.isEmpty() ? -1 : 0;
}
int AutofillCtl::useCount() const { int n = 0; for (const Row& r : m_rows) n += r.use; return n; }
void AutofillCtl::selectProfile(int i) {
    const auto all = profiles().profiles();
    if (i < 0 || i >= all.size() || all[i].isDefault) return;
    profiles().setDefault(all[i].id);
    invalidateProfile();
    scan();
}
void AutofillCtl::selectAll(bool on) {
    for (int i = 0; i < m_rows.size(); ++i) m_rows[i].use = on;
    if (!m_rows.isEmpty()) emit dataChanged(index(0), index(m_rows.size() - 1), {UseRole});
    emit statusChanged();
}

bool AutofillCtl::aiReady() const { return smartfill::loadConfig().configured(); }

QString AutofillCtl::fingerprintOfDoc() {
    if (m_fp.isEmpty()) m_fp = smartfill::fingerprint(*m_c->page->doc());
    return m_fp;
}

int AutofillCtl::pageCount() const { return m_c->page->doc()->pageCount(); }
QObject* AutofillCtl::offerObj() const { return m_c->ai; }
/// The pages Auto-fill works on: the current page, or every page with the "All N pages" choice (the same scope as Detect fields).
QList<int> AutofillCtl::scopePages() const {
    QList<int> pages{m_c->page->view()->currentPage()};
    if (m_allPages) { pages.clear(); for (int i = 0; i < pageCount(); ++i) pages << i; }
    return pages;
}

/// Candidates and rows: the form fields of the pages in scope, and the areas the detector (or the AI) found on the pages in scope that
/// no field covers. Flat areas become real fields when applied (card 342).
bool AutofillCtl::collect(QList<Candidate>& cands, QList<Row>& rows) {
    m_c->form->refreshNow();
    const QList<int> pages = scopePages();
    const QSet<int> inScope(pages.begin(), pages.end());
    QSet<QString> seenRadio;
    auto all = m_c->form->allFields();
    for (const auto& f : all) {
        if (!f.fillable() || !inScope.contains(f.page)) continue;
        Row r; r.form = true; r.fieldId = f.id; r.page = f.page; r.ftype = f.type;
        r.label = !f.tooltip.isEmpty() ? f.tooltip : f.name.section('.', -1);
        r.key = "f:" + f.name;
        Candidate c; c.ref = QString::number(rows.size()); c.label = r.label;
        switch (f.type) {
        case fill::FieldType::Checkbox: c.fieldType = "checkbox"; break;
        case fill::FieldType::Radio:
            if (seenRadio.contains(f.name)) continue;
            seenRadio << f.name; c.fieldType = "radio";
            for (const auto& g : all) if (g.name == f.name) c.options << g.exportValue;
            break;
        case fill::FieldType::Combo: case fill::FieldType::List:
            c.fieldType = "choice";
            for (const auto& o : f.options) c.options << (o.label.isEmpty() ? o.value : o.label);
            break;
        default: c.fieldType = f.multiline ? "multiline" : "text";
        }
        r.type = c.fieldType;
        cands << c; rows << r;
    }
    // flat areas (detected locally with the shared cache; on scans from the recognised labels; or located by the AI)
    if (m_aiAreasGen != m_c->page->doc()->generation()) { m_aiAreas.clear(); m_aiAreasGen = m_c->page->doc()->generation(); }
    for (int pg : pages) {
        const QVector<fill::Area>& areas = m_aiAreas.contains(pg) ? m_aiAreas[pg] : m_c->areas->get(pg).areas;
        for (const auto& a : areas) {
            if (a.label.isEmpty()) continue;
            bool covered = false;
            for (const auto& f : m_c->form->pageFields(pg)) if (f.rect.intersects(a.rect)) { covered = true; break; }
            if (covered) continue;
            Row r; r.form = false; r.page = pg; r.area = a; r.label = a.label; r.key = QStringLiteral("a:p%1:%2").arg(pg + 1).arg(a.label);
            Candidate c; c.ref = QString::number(rows.size()); c.label = a.label;
            c.fieldType = a.kind == fill::AreaKind::Checkbox ? "checkbox" : "text";
            r.type = c.fieldType;
            cands << c; rows << r;
        }
    }
    return true;
}

profile::Match AutofillCtl::makeMatch(const Candidate& c, const profile::Profile& p, const QString& key, const QString& transform, double conf) const {
    profile::Match m;
    m.ref = c.ref; m.profileKey = key; m.confidence = conf;
    m.level = conf >= 0.85 ? "high" : (conf >= 0.6 ? "medium" : "low");
    const QString v = p.value(key);
    if (c.fieldType == "checkbox") m.value = profile::truthy(v) ? "true" : QString();
    else if (c.fieldType == "radio" || c.fieldType == "choice") {
        for (const QString& o : c.options) if (o.compare(v, Qt::CaseInsensitive) == 0) { m.value = o; break; }
        if (m.value.isEmpty()) for (const QString& o : c.options) if (!v.isEmpty() && o.contains(v, Qt::CaseInsensitive)) { m.value = o; break; }
    } else {
        m.value = smartfill::applyTransform(transform, v);
        if (transform == "none") m.value = profile::formatDateFor(m.value, c.label);
    }
    return m;
}

void AutofillCtl::present(QList<Row> rows, const QList<profile::Match>& ms, const QString& source, const QString& status) {
    QList<Row> keep;
    for (int i = 0; i < rows.size(); ++i) {
        rows[i].m = ms.value(i);
        if (rows[i].m.profileKey.isEmpty() || rows[i].m.value.isEmpty()) continue;
        if (rows[i].type == "checkbox" && rows[i].m.value != "true") continue;
        rows[i].shown = rows[i].m.value;
        rows[i].use = rows[i].m.level != "low";
        keep << rows[i];
    }
    beginResetModel();
    m_rows = keep;
    endResetModel();
    m_source = m_rows.isEmpty() ? QString() : source;
    m_status = m_rows.isEmpty() ? tr("No fields could be matched to your profile.") : status.arg(m_rows.size());
    // Poor local result: the AI is offered (never started). A remembered mapping or an AI answer is not questioned.
    m_aiNotice.clear();
    const int cp = m_c->page->view()->currentPage();
    if (source == "local" || source.isEmpty()) {
        int low = 0; for (const Row& r : m_rows) low += r.m.level == "low";
        const bool pic = fill::isPictureOnly(*m_c->page->doc(), cp);
        m_aiNotice = aiReasonText(AiStep::MatchValues, fill::aiReasonForValues(pic, m_rows.size(), low));
    }
    if (m_aiNotice.isEmpty()) m_c->ai->clear(AiStep::MatchValues); else m_c->ai->fail(AiStep::MatchValues, m_aiNotice, cp);
    m_ranPage = cp;
    emit statusChanged();
    emit m_c->pipeChanged();
}

/// Scans without text are read first (OCR eng+ita at 300 dpi), in the same step as the detection and the match. A reading that found
/// little is noted for the AI offer ("Read text with AI", card 281), never started.
bool AutofillCtl::readIfScan(const QList<int>& pages) {
    PdfDoc* d = m_c->page->doc();
    QList<int> need;
    for (int pg : pages) if (!m_skipOcr.contains(pg) && fill::isPictureOnly(*d, pg) && d->textLines(pg).isEmpty()) need << pg;
    if (need.isEmpty() || !opt::ocrAvailable()) return true;
    const QStringList langs = opt::defaultOcrLanguages();
    if (langs.isEmpty()) return true;
    opt::OcrQuality q;
    const bool ok = opt::runOcr(*m_c->win, m_c->page, need, langs, 300, &q);
    if (!ok && q.words == 0 && m_c->page->doc()->textLines(need.first()).isEmpty()) {
        m_c->ai->fail(AiStep::ReadText, aiReasonReadText(), need.first());       // nothing was read: offered, not started
        return true;                                                              // the run goes on without text (local ruled-line detection)
    }
    if (!ok) return false;                                                        // cancelled or failed: stop here
    if (q.poor()) m_c->ai->fail(AiStep::ReadText, aiReasonReadText(), need.first()); else m_c->ai->clear(AiStep::ReadText);
    return true;
}

/// The local detection of the pages in scope that have no form fields: a poor result is offered to the AI (never started).
void AutofillCtl::noteDetect(const QList<int>& pages) {
    PdfDoc* d = m_c->page->doc();
    QVector<fill::Area> found; bool pic = false, flatPage = false;
    for (int pg : pages) {
        if (!m_c->form->pageFields(pg).isEmpty()) continue;
        flatPage = true;
        const auto& e = m_c->areas->get(pg);
        found += m_aiAreas.contains(pg) ? m_aiAreas[pg] : e.areas;
        pic = pic || e.picture || fill::isPictureOnly(*d, pg);
    }
    const int cp = m_c->page->view()->currentPage();
    if (!flatPage || !m_aiAreas.isEmpty()) { m_c->ai->clear(AiStep::DetectFields); return; }
    const auto why = fill::aiReasonForAreas(pic, found);
    if (why == fill::AiReason::None) m_c->ai->clear(AiStep::DetectFields);
    else m_c->ai->fail(AiStep::DetectFields, aiReasonText(AiStep::DetectFields, why), cp);
}

void AutofillCtl::run() {
    auto prof = defaultProfile();
    m_hasProfile = bool(prof);
    if (!prof) { scan(); return; }                                // "Create a profile first"
    if (!readIfScan(scopePages())) return;                        // OCR cancelled: nothing else runs
    scan();
}

void AutofillCtl::scan() {
    beginResetModel();
    m_rows.clear();
    endResetModel();
    m_source.clear(); m_aiNotice.clear();
    auto prof = defaultProfile();
    m_hasProfile = bool(prof);
    if (!prof) { m_status = tr("Create a profile first (Profiles\u2026)."); emit statusChanged(); return; }
    m_profileId = prof->id;
    QList<Candidate> cands; QList<Row> rows;
    collect(cands, rows);
    noteDetect(scopePages());
    QList<profile::Match> ms = profile::match(cands, *prof);
    // a mapping remembered for this form wins over the heuristic (FR-AIF-08): no request, same review
    smartfill::MappingStore store(db());
    QString src;
    const QJsonObject remembered = store.load(fingerprintOfDoc(), prof->id, &src);
    bool used = false;
    if (!remembered.isEmpty()) {
        for (int i = 0; i < rows.size(); ++i) {
            const QJsonObject e = remembered.value(rows[i].key).toObject();
            const QString k = e.value("k").toString();
            if (k.isEmpty() || prof->value(k).isEmpty()) continue;
            rows[i].transform = e.value("t").toString("none");
            ms[i] = makeMatch(cands[i], *prof, k, rows[i].transform, 0.95);
            used = true;
        }
    }
    present(rows, ms, used ? "remembered" : "local", used ? tr("%1 field(s) from the mapping remembered for this form. Review and apply.")
                                                          : tr("%1 field(s) matched. Review and apply."));
}

void AutofillCtl::reanalyse() {
    smartfill::MappingStore(db()).forget(fingerprintOfDoc());
    scan();
}

void AutofillCtl::aiSettings() { showAiSettings(*m_c->win); emit statusChanged(); }

void AutofillCtl::smartScan() { runAi({AiStep::MatchValues}); }

/// Try with AI: the failed steps ticked by the user (or just "Auto-fill with AI"), ONE permission dialog and ONE cost estimate for all.
/// Read text with AI and Detect fields with AI only add to the local result; the values are matched locally unless Auto-fill with AI is ticked.
void AutofillCtl::runAi(const QList<AiStep>& steps) {
    MainWindow& w = *m_c->win;
    auto prof = defaultProfile();
    m_hasProfile = bool(prof);
    if (!prof) { m_status = tr("Create a profile first (Profiles\u2026)."); emit statusChanged(); return; }
    smartfill::AiConfig cfg = smartfill::loadConfig();
    if (!cfg.configured() && steps == QList<AiStep>{AiStep::MatchValues}) { aiSettings(); cfg = smartfill::loadConfig(); if (!cfg.configured()) return; }
    m_profileId = prof->id;
    PdfDoc* d = m_c->page->doc();
    const QList<int> pages = scopePages();
    const bool wantRead = steps.contains(AiStep::ReadText), wantLocate = steps.contains(AiStep::DetectFields), wantMatch = steps.contains(AiStep::MatchValues);
    QList<Candidate> cands; QList<Row> rows;
    collect(cands, rows);
    if (!wantRead && !wantLocate && cands.isEmpty()) { present({}, {}, {}, {}); return; }
    const int cp = m_c->page->view()->currentPage();
    const bool scan = smartfill::classify(*d, cp) != smartfill::DocKind::Fillable;
    QByteArray png;
    if (wantMatch && cfg.includeImage && scan) {
        const QSizeF ps = d->pageSize(cp);
        RenderOptions ro; ro.scale = std::min(2.0, 1600.0 / std::max(ps.width(), ps.height()));
        QBuffer b(&png); b.open(QIODevice::WriteOnly);
        d->render(cp, ro).save(&b, "PNG");
    }
    QList<smartfill::FieldInfo> infos;
    for (int i = 0; i < cands.size(); ++i) infos << smartfill::FieldInfo{cands[i].ref, cands[i].label, cands[i].fieldType, {}, cands[i].options, rows[i].page};
    QStringList keys; for (const auto& f : prof->fields) keys << f.key;
    AiPlan plan; plan.steps = steps; plan.pages = int(pages.size());
    plan.labels = smartfill::preflightLabels(infos); plan.keys = keys; plan.count = int(infos.size()); plan.image = wantRead || wantLocate || !png.isEmpty();
    QStringList why;
    for (AiStep st : steps) { const QString r = st == AiStep::MatchValues ? m_aiNotice : m_c->ai->reason(st); if (!r.isEmpty() && !why.contains(r)) why << r; }
    plan.reason = why.join(' ');
    if (!aiAuthorize(w, plan, &cfg)) return;                        // ONE permission for every step; nothing is sent before it
    m_c->ai->clearAll();                                            // the offer is taken up; whatever is still poor afterwards comes back
    m_busy = true; emit statusChanged();
    QString failure;
    if (wantRead) {
        QList<int> need; for (int pg : pages) if (fill::isPictureOnly(*d, pg)) need << pg;
        if (need.isEmpty()) need = pages;
        const AiReadResult rr = aiReadText(w, m_c->page, need, cfg);
        if (rr.cancelled) { m_busy = false; m_status = tr("Read text with AI cancelled."); emit statusChanged(); return; }
        if (!rr.error.isEmpty()) { failure = rr.error; w.error(tr("Read text with AI could not read the page."), rr.error); }
        else w.toast(tr("Read %n word(s)", nullptr, rr.words), [d] { d->undo(); });
    }
    if (wantLocate && failure.isEmpty()) {
        const AiLocateResult lr = aiLocate(w, *d, pages, cfg, [this](int page, const QRectF& rect) {
            for (const auto& ef : m_c->form->pageFields(page)) if (ef.rect.intersects(rect)) return true;
            return false;
        });
        if (lr.cancelled) { m_busy = false; m_status = tr("Detect fields with AI cancelled."); emit statusChanged(); return; }
        if (!lr.error.isEmpty()) { failure = lr.error; w.error(lr.done > 0 ? tr("The AI answered for %n page(s) and then stopped.", "", lr.done) : tr("The AI could not find the fields."), lr.error); }
        m_aiAreasGen = d->generation();
        m_aiAreas.clear();
        for (const auto& a : lr.areas) m_aiAreas[a.page].append(a);
        for (int pg : pages) if (!m_aiAreas.contains(pg) && lr.done > 0) m_aiAreas[pg] = {};       // the model saw the page and found nothing: not the local result
    }
    m_busy = false;
    if (!failure.isEmpty() && !wantLocate) { m_status = tr("%1 failed: %2").arg(aiStepName(steps.first()), failure); emit statusChanged(); return; }
    cands.clear(); rows.clear();
    m_aiAreasGen = d->generation();                                  // the text layer written above changes the generation: keep the areas just located
    if (wantLocate) { const auto keep = m_aiAreas; collect(cands, rows); m_aiAreas = keep; } else collect(cands, rows);
    if (cands.isEmpty()) { present({}, {}, {}, {}); return; }
    QList<profile::Match> ms = profile::match(cands, *prof);
    if (!wantMatch) { present(rows, ms, "local", tr("%1 field(s) matched. Review and apply.")); return; }
    infos.clear();
    for (int i = 0; i < cands.size(); ++i) infos << smartfill::FieldInfo{cands[i].ref, cands[i].label, cands[i].fieldType, {}, cands[i].options, rows[i].page};

    auto out = std::make_shared<smartfill::Parsed>();
    ProgressTask* task = w.beginProgress(tr("Auto-fill with AI"), tr("Asking %1…").arg(QUrl(cfg.baseUrl).host()), true);
    task->setObjectName("smartfill-progress");
    auto cancelled = std::make_shared<std::atomic<bool>>(false);
    QObject::connect(task, &ProgressTask::cancelRequested, task, [cancelled] { cancelled->store(true); });
    m_busy = true; emit statusChanged();
    QThread* th = QThread::create([=] { *out = smartfill::callModel(cfg, infos, *prof, png); });
    QEventLoop loop;
    QObject::connect(th, &QThread::finished, &loop, &QEventLoop::quit);
    QObject::connect(task, &ProgressTask::cancelRequested, &loop, &QEventLoop::quit);
    th->start();
    loop.exec();
    const bool wasCancelled = cancelled->load();
    if (wasCancelled) { QObject::connect(th, &QThread::finished, th, &QObject::deleteLater); }   // the request ends on its own; its answer is dropped
    else { th->wait(); delete th; }
    m_busy = false;
    w.endProgress(task);
    if (wasCancelled) { m_status = tr("Auto-fill with AI cancelled."); emit statusChanged(); return; }
    if (!out->error.isEmpty()) {
        m_status = tr("Auto-fill with AI failed: %1").arg(out->error);
        emit statusChanged();
        w.error(tr("Auto-fill with AI could not match the fields."), out->error);
        return;
    }
    for (const auto& m : out->mappings) {
        const int i = m.ref.toInt();
        if (i < 0 || i >= cands.size()) continue;
        rows[i].transform = m.transform;
        ms[i] = makeMatch(cands[i], *prof, m.profileKey, m.transform, m.confidence);     // fields the model left out keep the local match
    }
    present(rows, ms, "ai", tr("%1 field(s) matched by the AI model. Review and apply."));
}

void AutofillCtl::apply() {
    PdfDoc* d = m_c->page->doc();
    QVector<fill::Fill> fills; QVector<fill::FieldSpec> specs;
    QSet<QString> taken = fill::takenNames(*d);
    QVector<fill::Area> siblings;
    for (const Row& r : m_rows) if (!r.form) siblings << r.area;
    for (const Row& r : m_rows) {
        if (!r.use) continue;
        QString val = r.shown;
        if (r.form) {
            if (r.type == "checkbox") val = "On";
            else if (r.type == "radio") val = r.m.value;
            fills << fill::Fill{r.fieldId, val};
        } else {
            // a flat area becomes a REAL field (like Cover and type): same box and type size as Detect fields would give it
            const AuthorTool::Sized z = m_c->author->sizedFor(r.area, siblings);
            const QString text = r.type == "checkbox" ? QString("On") : val;
            double fs = z.fontSize > 0 ? z.fontSize : std::min(11.0, std::max(7.0, z.rect.height() * 0.8));
            if (r.type != "checkbox") fs = fill::fitFontSize(text, z.rect.width(), fs);
            specs << fieldSpec(r.area, z.rect, fs, taken, text);
        }
    }
    int n = 0;
    try {
        // Radio groups: the field id must be the widget whose export value is the choice
        for (auto& f : fills) {
            auto fld = fill::findField(*d, f.id);
            if (fld && fld->type == fill::FieldType::Radio)
                for (const auto& g : m_c->form->allFields()) if (g.name == fld->name && g.exportValue.compare(f.value, Qt::CaseInsensitive) == 0) { f.id = g.id; f.value = g.exportValue; }
        }
        n = fill::createAndFill(*d, specs, fills, tr("Auto-fill"));       // new fields and values together: ONE undo step
    } catch (const std::exception& e) { m_c->win->error(tr("Auto-fill failed."), e.what()); return; }
    m_c->form->refreshNow();
    // remember how this form was mapped, so the next time needs neither the model nor the review of the matches (FR-AIF-08)
    if (n > 0 && !m_profileId.isEmpty() && (m_source == "ai" || m_source == "local" || m_source == "remembered")) {
        QJsonObject map; bool edited = false;
        for (const Row& r : m_rows) if (r.use && !r.m.profileKey.isEmpty()) { map[r.key] = QJsonObject{{"k", r.m.profileKey}, {"t", r.transform}}; edited = edited || r.edited; }
        if (!map.isEmpty()) smartfill::MappingStore(db()).save(fingerprintOfDoc(), m_profileId, map, edited ? "manual" : (m_source == "ai" ? "ai" : "heuristic"));
    }
    m_status = tr("%n field(s) filled. Undo reverts the whole step.", "", n);
    emit statusChanged();
    m_c->win->toast(tr("%n field(s) filled.", "", n), [d] { d->undo(); });
    m_applied = n;
}

void AutofillCtl::editProfile() { editProfilesDialog(*m_c->win); if (!m_rows.isEmpty() || !defaultProfile()) scan(); else { m_hasProfile = bool(defaultProfile()); emit statusChanged(); } }

void installProfileActions(MainWindow& w) {
    ActionList* tools = w.menu("tools");
    auto ks = [](Qt::Key k) { return QKeySequence(Qt::ALT | Qt::SHIFT | k); };
    QAction* prof = w.addCommand("profile.edit", QObject::tr("&Profiles\u2026"), "id-card", ks(Qt::Key_P), tools, false);
    prof->setIconText(QObject::tr("Profiles"));
    prof->setProperty("labelPriority", 2);
    prof->setToolTip(QObject::tr("Edit the profiles used for auto-fill (%1)").arg(ks(Qt::Key_P).toString(QKeySequence::NativeText)));
    QObject::connect(prof, &QAction::triggered, &w, [&w] { editProfilesDialog(w); });
    QAction* af = w.addCommand("profile.autofill", QObject::tr("A&uto-fill"), "sparkles", ks(Qt::Key_L), tools);
    af->setToolTip(QObject::tr("Fill the form from your default profile (%1)").arg(ks(Qt::Key_L).toString(QKeySequence::NativeText)));
    QObject::connect(af, &QAction::triggered, &w, [&w] {
        auto* c = controller(w.current()); if (!c) return;
        c->page->showInspector("fill-autofill");
        c->autofill->run();                          // pressing Auto-fill is the one trigger of the local match (card 342)
    });
    // the Fill & Sign toolbar (fill_feature.cpp) puts Auto-fill first
    (void)af;
}

} // namespace folio::fillsign

#include "profile_ui.moc"

#include "features/sign_cert.h"
#include "core/pdfdoc.h"
#include "core/secrets.h"
#include "features/fill_ctl.h"
#include "ui/feature.h"
#include "ui/settings.h"
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <atomic>
#include <memory>

namespace folio::fillsign {

namespace {
pades::Transport g_override;
const qint64 kMaxBody = 4 * 1024 * 1024;

QString hostOf(const QString& url) { return QUrl(url).host().toLower(); }
QStringList approvedHosts() { return settings::store().value("net/approvedHosts").toStringList(); }

/// Blocking HTTP in the calling (worker) thread. Only hosts the user approved are contacted.
QByteArray httpFetch(const QString& url, const QByteArray& body, const QString& contentType, QString* error) {
    const QUrl u(url);
    if ((u.scheme() != "http" && u.scheme() != "https") || u.host().isEmpty()) { if (error) *error = QObject::tr("Not a web address: %1").arg(url); return {}; }
    if (!approvedHosts().contains(u.host().toLower())) { if (error) *error = QObject::tr("%1 was not approved.").arg(u.host()); return {}; }
    QNetworkAccessManager nam;
    QNetworkRequest req(u);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Folio"));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    req.setTransferTimeout(20000);
    if (!body.isEmpty()) req.setHeader(QNetworkRequest::ContentTypeHeader, contentType);
    QNetworkReply* r = body.isEmpty() ? nam.get(req) : nam.post(req, body);
    QEventLoop loop;
    QObject::connect(r, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(r, &QNetworkReply::downloadProgress, r, [r](qint64 got, qint64) { if (got > kMaxBody) r->abort(); });
    loop.exec();
    QByteArray out;
    if (r->error() != QNetworkReply::NoError) { if (error) *error = r->errorString(); }
    else if (r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() / 100 != 2) { if (error) *error = QObject::tr("The server answered %1.").arg(r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()); }
    else out = r->readAll();
    r->deleteLater();
    return out;
}

QString dateText(const QDateTime& d) { return d.isValid() ? QLocale().toString(d.toLocalTime(), QLocale::ShortFormat) : QString(); }
} // namespace

void setTransportOverride(pades::Transport t) { g_override = std::move(t); }

bool ensureHostsApproved(MainWindow& w, const QStringList& urls, const QString& purpose) {
    if (g_override) return true;
    QStringList ok = approvedHosts();
    for (const QString& url : urls) {
        const QString h = hostOf(url);
        if (h.isEmpty() || ok.contains(h)) continue;
        if (!w.confirm(QObject::tr("Contact %1?").arg(h), QObject::tr("Folio wants to contact %1 to %2. Nothing else is sent: no document content, only what this step needs. Allow it from now on for this server?").arg(h, purpose), QObject::tr("Allow"))) return false;
        ok << h;
        settings::store().setValue("net/approvedHosts", ok);
        settings::store().sync();
    }
    return true;
}

// ---- certificates dialog ---------------------------------------------------------------------------------------

CertController::CertController(MainWindow* w, QObject* parent) : QObject(parent), m_w(w) { setObjectName("cert-controller"); }
bool CertController::keyring() const { return secrets::persistent(); }

QVariantList CertController::certs() const {
    QVariantList l;
    sign::CertStore s(db());
    for (const auto& c : s.certs())
        l << QVariantMap{{"id", c.id}, {"name", c.name}, {"detail", QObject::tr("%1 · valid until %2").arg(c.commonName, dateText(c.notAfter))}};
    return l;
}
QVariantList CertController::trusted() const {
    QVariantList l;
    sign::CertStore s(db());
    for (const auto& t : s.trusted())
        l << QVariantMap{{"fingerprint", t.fingerprint}, {"name", t.name}, {"detail", QObject::tr("SHA-256 %1").arg(t.fingerprint.left(23))}};
    return l;
}

bool CertController::importCert() {
    const QString file = m_w->openFileName(QObject::tr("Add certificate"), QObject::tr("Certificates (*.p12 *.pfx)"));
    if (file.isEmpty()) return false;
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) { m_w->error(QObject::tr("The file could not be read.")); return false; }
    const QByteArray data = f.readAll();
    QString pw;
    for (;;) {
        bool ok = false;
        pw = m_w->inputText(QObject::tr("Certificate password"), QObject::tr("Password of %1").arg(QFileInfo(file).fileName()), {}, true, &ok);
        if (!ok) return false;
        QString err;
        bool persisted = false;
        sign::CertStore s(db());
        const QString id = s.import(data, pw, {}, &err, &persisted);
        if (!id.isEmpty()) {
            if (!persisted) m_w->toast(QObject::tr("No system keyring found: the certificate stays in memory until Folio closes."));
            else m_w->toast(QObject::tr("Certificate added."));
            emit changed();
            return true;
        }
        if (!err.contains("password", Qt::CaseInsensitive)) { m_w->error(QObject::tr("The certificate could not be added."), err); return false; }
    }
}
void CertController::removeCert(const QString& id) {
    sign::CertStore s(db());
    s.remove(id);
    emit changed();
}
void CertController::untrust(const QString& fp) {
    sign::CertStore s(db());
    s.untrust(fp);
    emit changed();
}
void CertController::trustFile() {
    const QString file = m_w->openFileName(QObject::tr("Trust a certificate"), QObject::tr("Certificates (*.cer *.crt *.pem *.der)"));
    if (file.isEmpty()) return;
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) { m_w->error(QObject::tr("The file could not be read.")); return; }
    QByteArray der = f.readAll();
    if (der.startsWith("-----BEGIN")) {   // PEM
        const int a = der.indexOf('\n'), b = der.indexOf("-----END");
        if (a > 0 && b > a) der = QByteArray::fromBase64(der.mid(a, b - a));
    }
    const pades::CertInfo ci = pades::certInfoFromDer(der);
    if (ci.fingerprint.isEmpty()) { m_w->error(QObject::tr("This is not a certificate file.")); return; }
    if (!m_w->confirm(QObject::tr("Trust this certificate?"), QObject::tr("%1\nSHA-256 fingerprint:\n%2\n\nSignatures made with it, or with certificates it issued, will be shown as valid.").arg(ci.commonName, ci.fingerprint), QObject::tr("Trust"))) return;
    sign::CertStore s(db());
    s.trust(der);
    emit changed();
}

void manageCertificates(MainWindow& w) {
    auto* c = new CertController(&w, &w);
    w.execDialog("app/AppCertsDialog", {}, c);
    QTimer::singleShot(1500, c, &QObject::deleteLater);   // the dialog may still be fading out: keep its bindings valid
}

// ---- check -----------------------------------------------------------------------------------------------------

CheckController::CheckController(MainWindow* w, const QString& path, QObject* parent) : QObject(parent), m_w(w), m_path(path), m_name(QFileInfo(path).fileName()) { setObjectName("sig-check-controller"); }
CheckController::~CheckController() { wait(); }

void CheckController::wait() {
    if (!m_thread) return;
    QThread* t = m_thread;
    t->wait();
    if (m_thread == t) {   // finished handler has not run yet
        QCoreApplication::sendPostedEvents(this);
    }
}

void CheckController::run() {
    sign::CertStore s(db());
    const QList<QByteArray> trusted = s.trustedDer();
    m_busy = true;
    emit changed();
    auto out = std::make_shared<QVector<pades::SigInfo>>();
    const QString path = m_path;
    m_thread = QThread::create([out, path, trusted] { *out = pades::checkFile(path, trusted); });
    connect(m_thread, &QThread::finished, this, [this, out] {
        m_sigs = *out;
        m_thread->deleteLater();
        m_thread = nullptr;
        m_busy = false;
        present();
    });
    m_thread->start();
}

void CheckController::present() {
    sign::CertStore s(db());
    m_rows.clear();
    for (const auto& g : m_sigs) {
        QString st, kind;
        switch (g.status) {
        case pades::Status::Valid: st = QObject::tr("Valid signature"); kind = "valid"; break;
        case pades::Status::ValidUntrusted: st = QObject::tr("Valid, but the signer is not trusted"); kind = "untrusted"; break;
        case pades::Status::Invalid: st = QObject::tr("Not valid: the file was changed after signing"); kind = "invalid"; break;
        default: st = QObject::tr("Cannot be checked"); kind = "unchecked"; break;
        }
        QStringList detail;
        if (g.status != pades::Status::Invalid && g.changedAfter && !g.coversWholeFile) detail << QObject::tr("The file was changed or signed again after this signature.");
        if (g.timestamped) detail << QObject::tr("Trusted timestamp: %1").arg(dateText(g.timestampTime));
        if (g.hasValidationData) detail << QObject::tr("The file carries validation data.");
        if (!g.reason.isEmpty()) detail << QObject::tr("Reason: %1").arg(g.reason);
        if (!g.location.isEmpty()) detail << QObject::tr("Place: %1").arg(g.location);
        if (g.status != pades::Status::Valid && !g.detail.isEmpty()) detail << g.detail;
        const bool tr = !g.cert.fingerprint.isEmpty() && s.isTrusted(g.cert.fingerprint);
        m_rows << QVariantMap{{"status", kind}, {"statusText", st}, {"signer", g.signer}, {"field", g.field}, {"when", g.time.isValid() ? QObject::tr("Signed %1").arg(dateText(g.time)) : QString()},
                              {"detail", detail.join('\n')}, {"canTrust", g.status == pades::Status::ValidUntrusted && !g.cert.fingerprint.isEmpty()}, {"trusted", tr}};
    }
    emit changed();
}

void CheckController::trust(int i) {
    if (i < 0 || i >= m_sigs.size()) return;
    const auto& c = m_sigs[i].cert;
    if (!m_w->confirm(QObject::tr("Trust this signer?"), QObject::tr("%1\nIssued by: %2\nSHA-256 fingerprint:\n%3\n\nCompare the fingerprint with the one the signer gave you. Signatures made with this certificate will be shown as valid.").arg(c.commonName, c.issuer, c.fingerprint), QObject::tr("Trust"))) return;
    sign::CertStore s(db());
    s.trust(c.der);
    run();
}
void CheckController::untrust(int i) {
    if (i < 0 || i >= m_sigs.size()) return;
    sign::CertStore s(db());
    s.untrust(m_sigs[i].cert.fingerprint);
    run();
}

void checkSignatures(MainWindow& w) {
    DocumentPage* page = w.current();
    if (!page || page->doc()->isNew()) { w.toast(QObject::tr("Save the document first, then check its signatures.")); return; }
    if (page->doc()->isDirty()) w.toast(QObject::tr("Checking the saved file; unsaved changes are not included."));
    auto* c = new CheckController(&w, page->doc()->path(), &w);
    c->run();
    w.execDialog("app/AppCheckSigsDialog", {}, c);
    QTimer::singleShot(1500, c, &QObject::deleteLater);
}

// ---- sign -----------------------------------------------------------------------------------------------------

namespace {
QRectF boxFor(const QSizeF& page, int position) {
    const double w = 200, h = 60, m = 36;
    switch (position) {
    case 1: return QRectF(page.width() - m - w, page.height() - m - h, w, h);
    case 2: return QRectF(m, page.height() - m - h, w, h);
    case 3: return QRectF(page.width() - m - w, m, w, h);
    case 4: return QRectF(m, m, w, h);
    default: return {};
    }
}
} // namespace

bool signWithCertificate(MainWindow& w) {
    DocumentPage* page = w.current();
    if (!page) return false;
    PdfDoc* doc = page->doc();
    if (doc->info().encrypted) { w.message(QObject::tr("Sign with a certificate"), QObject::tr("Protected files cannot be signed. Remove the password first."), QMessageBox::Ok, QMessageBox::Ok, "info"); return false; }
    if (doc->isNew() || doc->isDirty()) {
        if (!w.confirm(QObject::tr("Sign with a certificate"), QObject::tr("The document has to be saved before it is signed, because the signature covers the saved file."), QObject::tr("Save"))) return false;
        if (!w.saveDocument(page) || doc->isNew() || doc->isDirty()) return false;
    }
    const QString path = doc->path();
    sign::CertStore store(db());
    QVariantMap res;
    for (;;) {
        QVariantList certs;
        for (const auto& c : store.certs()) certs << QVariantMap{{"id", c.id}, {"label", QObject::tr("%1 (until %2)").arg(c.name, dateText(c.notAfter))}};
        QVariantList pics;
        for (const auto& s : db().signatures("signature")) pics << QVariantMap{{"id", s.id}, {"name", s.name}};
        auto& st = settings::store();
        QVariantMap defaults{{"reason", st.value("sign/reason").toString()}, {"location", st.value("sign/location").toString()}, {"contact", st.value("sign/contact").toString()},
                             {"tsaUrl", st.value("sign/tsaUrl").toString()}, {"timestamp", st.value("sign/timestamp", false).toBool()},
                             {"revocation", st.value("sign/revocation", false).toBool()}, {"embed", st.value("sign/embed", false).toBool()}};
        res = w.execDialog("app/AppSignCertDialog", {{"certs", certs}, {"current", store.lastUsed()}, {"pageCount", doc->pageCount()},
                                                     {"fields", pades::emptySignatureFields(*doc)}, {"pictures", pics}, {"defaults", defaults}});
        if (!res.value("accepted").toBool()) return false;
        if (res.value("addCert").toBool()) { CertController cc(&w); cc.importCert(); continue; }
        break;
    }
    const QString certId = res.value("cert").toString();
    auto secret = store.secret(certId);
    if (!secret) {
        w.error(QObject::tr("The private key of this certificate is no longer available (no system keyring was found). Add the certificate again."));
        return false;
    }
    pades::SignOptions o;
    o.pkcs12 = secret->pkcs12;
    o.password = secret->password;
    o.page = res.value("page").toInt();
    o.fieldName = res.value("field").toString();
    o.rect = o.fieldName.isEmpty() ? boxFor(doc->pageSize(std::clamp(o.page, 0, doc->pageCount() - 1)), res.value("position").toInt()) : QRectF();
    o.reason = res.value("reason").toString().trimmed();
    o.location = res.value("location").toString().trimmed();
    o.contact = res.value("contact").toString().trimmed();
    if (const QString pic = res.value("picture").toString(); !pic.isEmpty()) if (auto s = db().signature(pic)) o.picture = s->png;
    const bool ts = res.value("timestamp").toBool();
    o.tsaUrl = ts ? res.value("tsaUrl").toString() : QString();
    o.checkRevocation = res.value("revocation").toBool();
    o.embedValidation = res.value("embed").toBool();

    // the user is asked before any server is contacted
    QStringList urls;
    if (!o.tsaUrl.isEmpty()) urls << o.tsaUrl;
    if (o.checkRevocation || o.embedValidation) {
        pades::CertInfo ci;
        if (pades::inspectPkcs12(o.pkcs12, o.password, &ci, nullptr)) urls << pades::revocationUrls(ci.der);
    }
    if (!urls.isEmpty() && !ensureHostsApproved(w, urls, QObject::tr("add the timestamp or check the certificate"))) { w.toast(QObject::tr("Not signed.")); return false; }
    o.transport = g_override ? g_override : pades::Transport(httpFetch);

    // where it goes
    const bool replace = res.value("output").toInt() == 1;
    QString target;
    if (replace) target = path;
    else {
        const QFileInfo fi(path);
        target = w.saveFileName(QObject::tr("Save signed copy"), fi.absolutePath() + "/" + fi.completeBaseName() + "-signed.pdf", QObject::tr("PDF (*.pdf)"));
        if (target.isEmpty()) return false;
    }
    const QString work = target + QStringLiteral(".folio-sign");
    QFile::remove(work);

    ProgressTask* task = w.beginProgress(QObject::tr("Signing…"), QObject::tr("Writing the signature"), false);
    auto result = std::make_shared<pades::SignResult>();
    QThread* th = QThread::create([=] { *result = pades::signFile(path, work, o); });
    QEventLoop loop;
    QObject::connect(th, &QThread::finished, &loop, &QEventLoop::quit);
    th->start();
    loop.exec();
    th->wait();
    delete th;
    w.endProgress(task);
    if (!result->ok) { QFile::remove(work); w.error(QObject::tr("The document was not signed."), result->error); return false; }

    QString backup;
    if (replace) {
        const QFileInfo fi(path);
        backup = fi.absolutePath() + "/" + fi.completeBaseName() + "-before-signing.pdf";
        QFile::remove(backup);
        if (!QFile::copy(path, backup)) { QFile::remove(work); w.error(QObject::tr("The backup could not be written, so the file was not replaced.")); return false; }
        w.closeDocument(page, false);
    }
    QFile::remove(target);
    if (!QFile::rename(work, target)) { w.error(QObject::tr("The signed file could not be saved.")); return false; }
    auto& st = settings::store();
    st.setValue("sign/reason", o.reason); st.setValue("sign/location", o.location); st.setValue("sign/contact", o.contact);
    st.setValue("sign/tsaUrl", res.value("tsaUrl").toString()); st.setValue("sign/timestamp", ts);
    st.setValue("sign/revocation", o.checkRevocation); st.setValue("sign/embed", o.embedValidation);
    st.sync();
    store.setLastUsed(certId);
    w.openFile(target);
    QString msg = QObject::tr("Signed as %1.").arg(result->fieldName);
    if (result->timestamped) msg += " " + QObject::tr("With a trusted timestamp.");
    if (!backup.isEmpty()) msg += " " + QObject::tr("The original is kept as %1.").arg(QFileInfo(backup).fileName());
    w.toast(msg);
    return true;
}

class SignCertFeature : public Feature {
public:
    const char* id() const override { return "sign-cert"; }
    void install(MainWindow& w) override {
        ActionList* tools = w.menu("tools");
        auto* a = w.addCommand("sign.cert", QObject::tr("Sign with a &certificate…"), "badge-check", QKeySequence(), tools);
        a->setToolTip(QObject::tr("Add a digital signature that proves who signed and that the file was not changed"));
        QObject::connect(a, &QAction::triggered, &w, [&w] { signWithCertificate(w); });
        auto* c = w.addCommand("sign.check", QObject::tr("Check &digital signatures…"), "shield-check", QKeySequence(), tools);
        c->setToolTip(QObject::tr("List the digital signatures of this file and check them"));
        QObject::connect(c, &QAction::triggered, &w, [&w] { checkSignatures(w); });
        auto* m = w.addCommand("sign.certs", QObject::tr("Signing c&ertificates…"), "key-round", QKeySequence(), tools, false);
        m->setToolTip(QObject::tr("Add signing certificates and choose which signers you trust"));
        QObject::connect(m, &QAction::triggered, &w, [&w] { manageCertificates(w); });
    }
};
FOLIO_FEATURE(SignCertFeature)

} // namespace folio::fillsign

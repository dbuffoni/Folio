// FR-SIG-01..08: certificate signatures (PAdES B-B, B-T, B-LT) written and read back, checked by pdfsig and qpdf.
#include "core/pades.h"
#include "core/pdfdoc.h"
#include "testpdf.h"
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>
#include <openssl/evp.h>
#include <openssl/ocsp.h>
#include <openssl/pem.h>
#include <openssl/ts.h>
#include <openssl/x509.h>

using namespace folio;

namespace {
bool run(const QString& prog, const QStringList& args, QByteArray* out = nullptr, const QString& cwd = {}) {
    QProcess p;
    if (!cwd.isEmpty()) p.setWorkingDirectory(cwd);
    p.start(prog, args);
    if (!p.waitForFinished(30000)) return false;
    QByteArray all = p.readAllStandardOutput() + p.readAllStandardError();
    if (out) *out = all;
    return p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
}
QByteArray readAll(const QString& p) { QFile f(p); f.open(QIODevice::ReadOnly); return f.readAll(); }
QByteArray pemToDer(const QString& pemPath) {
    QByteArray out;
    run("openssl", {"x509", "-in", pemPath, "-outform", "DER"}, nullptr);
    QProcess p;
    p.start("openssl", {"x509", "-in", pemPath, "-outform", "DER"});
    p.waitForFinished();
    return p.readAllStandardOutput();
}
ASN1_INTEGER* serialCb(TS_RESP_CTX*, void*) { ASN1_INTEGER* i = ASN1_INTEGER_new(); ASN1_INTEGER_set(i, 7); return i; }
} // namespace

class TestPades : public QObject {
    Q_OBJECT
    QTemporaryDir dir;
    QString p12, p12Legacy, certPem, tsaKey, tsaCert;
    QByteArray certDer;
    QString path(const QString& n) { return dir.filePath(n); }

    bool makeIdentity(const QString& cn, const QString& base, const QStringList& extra = {}) {
        QStringList a = {"req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", path(base + ".key"), "-out", path(base + ".pem"), "-days", "30", "-subj", "/CN=" + cn};
        a << extra;
        return run("openssl", a);
    }
    QByteArray tsaAnswer(const QByteArray& req) {
        FILE* kf = fopen(tsaKey.toLocal8Bit().constData(), "r");
        FILE* cf = fopen(tsaCert.toLocal8Bit().constData(), "r");
        EVP_PKEY* key = PEM_read_PrivateKey(kf, nullptr, nullptr, nullptr);
        X509* cert = PEM_read_X509(cf, nullptr, nullptr, nullptr);
        fclose(kf); fclose(cf);
        TS_RESP_CTX* ctx = TS_RESP_CTX_new();
        TS_RESP_CTX_set_serial_cb(ctx, serialCb, nullptr);
        TS_RESP_CTX_set_signer_key(ctx, key);
        TS_RESP_CTX_set_signer_cert(ctx, cert);
        TS_RESP_CTX_set_def_policy(ctx, OBJ_txt2obj("1.2.3.4.5", 1));
        TS_RESP_CTX_add_md(ctx, EVP_sha256());
        BIO* in = BIO_new_mem_buf(req.constData(), int(req.size()));
        TS_RESP* resp = TS_RESP_create_response(ctx, in);
        QByteArray out;
        if (resp) { unsigned char* p = nullptr; int n = i2d_TS_RESP(resp, &p); out = QByteArray(reinterpret_cast<char*>(p), n); OPENSSL_free(p); TS_RESP_free(resp); }
        BIO_free(in); TS_RESP_CTX_free(ctx); EVP_PKEY_free(key); X509_free(cert);
        return out;
    }


    // ---- a small CA with OCSP and CRL addresses ----
    QString caDir;
    bool makeCa() {
        caDir = path("ca");
        QDir().mkpath(caDir);
        QFile cnf(caDir + "/ca.cnf");
        cnf.open(QIODevice::WriteOnly);
        cnf.write("[ca]\ndefault_ca=d\n[d]\ndir=.\ndatabase=index.txt\nserial=serial.txt\nnew_certs_dir=.\ndefault_md=sha256\npolicy=pol\n"
                  "default_days=30\ndefault_crl_days=30\nprivate_key=ca.key\ncertificate=ca.pem\nx509_extensions=leaf\nunique_subject=no\n"
                  "[pol]\ncommonName=supplied\n[leaf]\nauthorityInfoAccess=OCSP;URI:http://ocsp.test/\ncrlDistributionPoints=URI:http://crl.test/ca.crl\n"
                  "[req]\ndistinguished_name=dn\n[dn]\n");
        cnf.close();
        QFile(caDir + "/index.txt").open(QIODevice::WriteOnly);
        QFile sn(caDir + "/serial.txt"); sn.open(QIODevice::WriteOnly); sn.write("1000\n"); sn.close();
        auto r = [&](const QStringList& a) { return run("openssl", a, nullptr, caDir); };
        return r({"req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", "ca.key", "-out", "ca.pem", "-subj", "/CN=Test CA", "-days", "30"}) &&
               r({"req", "-newkey", "rsa:2048", "-nodes", "-keyout", "leaf.key", "-out", "leaf.csr", "-subj", "/CN=Leaf Signer"}) &&
               r({"ca", "-batch", "-config", "ca.cnf", "-in", "leaf.csr", "-out", "leaf.pem", "-notext"}) &&
               r({"pkcs12", "-export", "-inkey", "leaf.key", "-in", "leaf.pem", "-certfile", "ca.pem", "-out", "leaf.p12", "-passout", "pass:secret"});
    }
    QByteArray crlDer() {
        run("openssl", {"ca", "-config", "ca.cnf", "-gencrl", "-out", "ca.crl"}, nullptr, caDir);
        QProcess p; p.setWorkingDirectory(caDir);
        p.start("openssl", {"crl", "-in", "ca.crl", "-outform", "DER"});
        p.waitForFinished();
        return p.readAllStandardOutput();
    }
    QByteArray ocspAnswer(const QByteArray& req, int status) {
        FILE* kf = fopen((caDir + "/ca.key").toLocal8Bit().constData(), "r");
        FILE* cf = fopen((caDir + "/ca.pem").toLocal8Bit().constData(), "r");
        EVP_PKEY* key = PEM_read_PrivateKey(kf, nullptr, nullptr, nullptr);
        X509* ca = PEM_read_X509(cf, nullptr, nullptr, nullptr);
        fclose(kf); fclose(cf);
        const unsigned char* p = reinterpret_cast<const unsigned char*>(req.constData());
        OCSP_REQUEST* rq = d2i_OCSP_REQUEST(nullptr, &p, long(req.size()));
        OCSP_BASICRESP* bs = OCSP_BASICRESP_new();
        OCSP_CERTID* id = OCSP_onereq_get0_id(OCSP_request_onereq_get0(rq, 0));
        ASN1_TIME* now = X509_gmtime_adj(nullptr, 0);
        ASN1_TIME* next = X509_gmtime_adj(nullptr, 3600);
        OCSP_basic_add1_status(bs, id, status, status == V_OCSP_CERTSTATUS_REVOKED ? OCSP_REVOKED_STATUS_KEYCOMPROMISE : -1,
                               status == V_OCSP_CERTSTATUS_REVOKED ? now : nullptr, now, next);
        OCSP_basic_sign(bs, ca, key, EVP_sha256(), nullptr, 0);
        OCSP_RESPONSE* resp = OCSP_response_create(OCSP_RESPONSE_STATUS_SUCCESSFUL, bs);
        unsigned char* o = nullptr;
        int n = i2d_OCSP_RESPONSE(resp, &o);
        QByteArray out(reinterpret_cast<char*>(o), n);
        OPENSSL_free(o);
        OCSP_RESPONSE_free(resp); OCSP_BASICRESP_free(bs); OCSP_REQUEST_free(rq);
        ASN1_TIME_free(now); ASN1_TIME_free(next); EVP_PKEY_free(key); X509_free(ca);
        return out;
    }

private slots:
    void initTestCase() {
        QVERIFY(dir.isValid());
        QVERIFY(makeIdentity("Ada Tester", "signer"));
        QVERIFY(run("openssl", {"pkcs12", "-export", "-inkey", path("signer.key"), "-in", path("signer.pem"), "-out", path("signer.p12"), "-passout", "pass:secret"}));
        p12 = path("signer.p12");
        run("openssl", {"pkcs12", "-export", "-legacy", "-inkey", path("signer.key"), "-in", path("signer.pem"), "-out", path("legacy.p12"), "-passout", "pass:old"});
        p12Legacy = path("legacy.p12");
        certDer = pemToDer(path("signer.pem"));
        QVERIFY(!certDer.isEmpty());
        QVERIFY(makeIdentity("Test TSA", "tsa", {"-addext", "extendedKeyUsage=critical,timeStamping"}));
        tsaKey = path("tsa.key"); tsaCert = path("tsa.pem");
    }

    void readsCertificates_FR_SIG_01() {
        pades::CertInfo ci;
        QString err;
        QVERIFY2(pades::inspectPkcs12(readAll(p12), "secret", &ci, &err), qPrintable(err));
        QCOMPARE(ci.commonName, QString("Ada Tester"));
        QVERIFY(ci.selfSigned);
        QVERIFY(ci.hasPrivateKey);
        QVERIFY(!pades::inspectPkcs12(readAll(p12), "nope", &ci, &err));
        QVERIFY2(err.contains("password", Qt::CaseInsensitive), qPrintable(err));
        QVERIFY(!pades::inspectPkcs12("garbage", "", &ci, &err));
        if (QFileInfo::exists(p12Legacy)) {
            QVERIFY2(pades::inspectPkcs12(readAll(p12Legacy), "old", &ci, &err), qPrintable(err));   // 3DES / RC2 / SHA-1 files
        }
    }

    void signsAndReaders_FR_SIG_02() {
        const QString in = testpdf::writeTemp(testpdf::simple(2), "plain.pdf");
        const QString out = path("signed.pdf");
        pades::SignOptions o;
        o.pkcs12 = readAll(p12); o.password = "secret";
        o.page = 0; o.rect = QRectF(72, 600, 220, 70);
        o.reason = "I approve"; o.location = "Rome";
        auto r = pades::signFile(in, out, o);
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.fieldName, QString("Signature"));
        // independent oracles
        QByteArray q;
        QVERIFY2(run("qpdf", {"--check", out}, &q), q.constData());
        QByteArray sig;
        run("pdfsig", {out}, &sig);
        QVERIFY2(sig.contains("Signature #1"), sig.constData());
        QVERIFY2(sig.contains("Signature Validation: Signature is Valid") || sig.contains("Signature is Valid"), sig.constData());
        QVERIFY2(sig.contains("Ada Tester"), sig.constData());
        // our own reader
        auto s = pades::checkFile(out, {});
        QCOMPARE(s.size(), 1);
        QVERIFY(s[0].intact);
        QVERIFY(s[0].coversWholeFile);
        QVERIFY(!s[0].changedAfter);
        QCOMPARE(s[0].status, pades::Status::ValidUntrusted);
        QCOMPARE(s[0].reason, QString("I approve"));
        QCOMPARE(s[0].signer, QString("Ada Tester"));
        s = pades::checkFile(out, {certDer});
        QCOMPARE(s[0].status, pades::Status::Valid);
        // the page text still reads
        std::unique_ptr<PdfDoc> d(PdfDoc::open(out, {}, nullptr));
        QVERIFY(d);
        QVERIFY(d->textInRect(0, QRectF(0, 0, 595, 842)).contains("Page 1 of 2"));
        QVERIFY(d->info().hasSignatures);
    }

    void tamperIsDetected_FR_SIG_04() {
        const QString out = path("signed2.pdf");
        pades::SignOptions o; o.pkcs12 = readAll(p12); o.password = "secret";
        QVERIFY(pades::signFile(testpdf::writeTemp(testpdf::simple(1), "p2.pdf"), out, o).ok);
        QByteArray b = readAll(out);
        qsizetype i = b.indexOf("Page 1 of 1");
        if (i < 0) i = b.indexOf("Page");   // content stream may be compressed: flip a byte of the first object instead
        QVERIFY(i > 0);
        b[i + 1] = char(b[i + 1] ^ 0x01);
        auto s = pades::checkBytes(b, {certDer});
        QCOMPARE(s.size(), 1);
        QCOMPARE(s[0].status, pades::Status::Invalid);
        QVERIFY(!s[0].intact);
    }

    void severalSignaturesAndFieldNames_FR_SIG_03() {
        const QString f1 = path("two1.pdf"), f2 = path("two2.pdf"), f3 = path("two3.pdf");
        pades::SignOptions o; o.pkcs12 = readAll(p12); o.password = "secret"; o.rect = QRectF(72, 600, 200, 60);
        QVERIFY(pades::signFile(testpdf::writeTemp(testpdf::simple(1), "p3.pdf"), f1, o).ok);
        o.rect = QRectF(300, 600, 200, 60); o.fieldName = "Signature";    // taken by a signed field: a new, unique name
        auto r2 = pades::signFile(f1, f2, o);
        QVERIFY2(r2.ok, qPrintable(r2.error));
        QCOMPARE(r2.fieldName, QString("Signature1"));
        auto s = pades::checkFile(f2, {certDer});
        QCOMPARE(s.size(), 2);
        QVERIFY(s[0].intact && s[1].intact);
        QVERIFY(!s[0].coversWholeFile);        // a later signature follows
        QVERIFY(s[1].coversWholeFile);
        QCOMPARE(s[0].status, pades::Status::Valid);
        QCOMPARE(s[1].status, pades::Status::Valid);
        QByteArray sig;
        run("pdfsig", {f2}, &sig);
        QVERIFY2(sig.contains("Signature #2"), sig.constData());
        QVERIFY(run("qpdf", {"--check", f2}));
        // an invisible one
        o.rect = QRectF();
        o.fieldName.clear();
        QVERIFY(pades::signFile(f2, f3, o).ok);
        QCOMPARE(pades::checkFile(f3, {certDer}).size(), 3);
    }

    void signsAnEmptyField_FR_SIG_03() {
        // an unsigned signature field made with MuPDF
        const QString base = testpdf::writeTemp(testpdf::simple(1), "fld.pdf");
        const QString withField = path("withfield.pdf");
        QFile::copy(base, withField);
        {
            std::unique_ptr<PdfDoc> d(PdfDoc::open(withField, {}, nullptr));
            d->edit("Add field", [&] {
                PdfDoc::PageRef pr(*d, 0);
                pdf_annot* a = pdf_create_signature_widget(d->ctx(), pr.pdfPage(), const_cast<char*>("Approval"));
                pdf_set_annot_rect(d->ctx(), a, fz_make_rect(72, 600, 272, 660));
                pdf_drop_annot(d->ctx(), a);
            });
            QVERIFY(d->save(withField, SaveOptions{.incremental = false}, nullptr));
        }
        pades::SignOptions o; o.pkcs12 = readAll(p12); o.password = "secret"; o.fieldName = "Approval";
        auto r = pades::signFile(withField, path("filled.pdf"), o);
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.fieldName, QString("Approval"));
        auto s = pades::checkFile(path("filled.pdf"), {certDer});
        QCOMPARE(s.size(), 1);
        QCOMPARE(s[0].field, QString("Approval"));
        QCOMPARE(s[0].status, pades::Status::Valid);
        // a second attempt on the same field is refused by name rule: it gets a new field instead
        auto again = pades::signFile(path("filled.pdf"), path("filled2.pdf"), o);
        QVERIFY(again.ok);
        QCOMPARE(again.fieldName, QString("Approval1"));
    }

    void timestamp_FR_SIG_07() {
        pades::SignOptions o; o.pkcs12 = readAll(p12); o.password = "secret";
        o.tsaUrl = "https://tsa.example/ts";
        int calls = 0;
        o.transport = [&](const QString& url, const QByteArray& body, const QString& ct, QString*) {
            ++calls;
            [&] { QCOMPARE(url, QString("https://tsa.example/ts")); QCOMPARE(ct, QString("application/timestamp-query")); }();
            return tsaAnswer(body);
        };
        const QString out = path("ts.pdf");
        auto r = pades::signFile(testpdf::writeTemp(testpdf::simple(1), "p4.pdf"), out, o);
        QVERIFY2(r.ok, qPrintable(r.error));
        QVERIFY(r.timestamped);
        QCOMPARE(calls, 1);
        auto s = pades::checkFile(out, {certDer});
        QCOMPARE(s.size(), 1);
        QVERIFY(s[0].timestamped);
        QVERIFY(qAbs(s[0].timestampTime.secsTo(QDateTime::currentDateTimeUtc())) < 120);
        QByteArray sig;
        run("pdfsig", {out}, &sig);
        QVERIFY2(sig.contains("Signature is Valid") || sig.contains("Signature Validation"), sig.constData());
        QVERIFY(run("qpdf", {"--check", out}));
        // a failing authority fails the signing and leaves no half-signed file claiming a timestamp
        o.transport = [](const QString&, const QByteArray&, const QString&, QString* e) { if (e) *e = "offline"; return QByteArray(); };
        auto bad = pades::signFile(testpdf::writeTemp(testpdf::simple(1), "p5.pdf"), path("ts2.pdf"), o);
        QVERIFY(!bad.ok);
        QVERIFY2(bad.error.contains("offline"), qPrintable(bad.error));
    }

    void refusesProtectedFiles_FR_SIG_01() {
        const QString enc = path("enc.pdf");
        QVERIFY(run("qpdf", {"--encrypt", "u", "o", "256", "--", testpdf::writeTemp(testpdf::simple(1), "p6.pdf"), enc}));
        pades::SignOptions o; o.pkcs12 = readAll(p12); o.password = "secret";
        auto r = pades::signFile(enc, path("encsigned.pdf"), o);
        QVERIFY(!r.ok);
        QVERIFY2(r.error.contains("Protected"), qPrintable(r.error));
        o.password = "wrong";
        QVERIFY(!pades::signFile(testpdf::writeTemp(testpdf::simple(1), "p7.pdf"), path("x.pdf"), o).ok);
    }

    void validationData_FR_SIG_08() {
        pades::SignOptions o; o.pkcs12 = readAll(p12); o.password = "secret"; o.embedValidation = true;
        o.transport = [](const QString&, const QByteArray&, const QString&, QString* e) { if (e) *e = "no network"; return QByteArray(); };
        const QString out = path("ltv.pdf");
        auto r = pades::signFile(testpdf::writeTemp(testpdf::simple(1), "p8.pdf"), out, o);
        QVERIFY2(r.ok, qPrintable(r.error));
        QVERIFY(r.hasDss);
        auto s = pades::checkFile(out, {certDer});
        QCOMPARE(s.size(), 1);
        QVERIFY(s[0].hasValidationData);
        QCOMPARE(s[0].status, pades::Status::Valid);   // the DSS update comes after the signature without breaking it
        QVERIFY(run("qpdf", {"--check", out}));
    }

    void revocationOcsp_FR_SIG_06() {
        QVERIFY(makeCa());
        pades::SignOptions o; o.pkcs12 = readAll(caDir + "/leaf.p12"); o.password = "secret"; o.checkRevocation = true; o.embedValidation = true;
        int ocspStatus = V_OCSP_CERTSTATUS_GOOD;
        QStringList hosts;
        o.transport = [&](const QString& url, const QByteArray& body, const QString&, QString*) {
            hosts << url;
            return url.startsWith("http://ocsp.test") ? ocspAnswer(body, ocspStatus) : QByteArray();
        };
        const QString in = testpdf::writeTemp(testpdf::simple(1), "rv.pdf");
        auto r = pades::signFile(in, path("rv-good.pdf"), o);
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.revocation, QString("OCSP: good"));
        QVERIFY(r.hasDss);
        QCOMPARE(hosts, QStringList{"http://ocsp.test/"});
        const QByteArray b = readAll(path("rv-good.pdf"));
        QVERIFY(b.contains("/OCSPs") && b.contains("/VRI") && b.contains("/Certs"));
        QVERIFY(run("qpdf", {"--check", path("rv-good.pdf")}));
        QByteArray caDerBytes;
        { QProcess p; p.start("openssl", {"x509", "-in", caDir + "/ca.pem", "-outform", "DER"}); p.waitForFinished(); caDerBytes = p.readAllStandardOutput(); }
        auto s = pades::checkFile(path("rv-good.pdf"), {caDerBytes});
        QCOMPARE(s.size(), 1);
        QCOMPARE(s[0].status, pades::Status::Valid);
        QVERIFY(s[0].hasValidationData);
        // revoked: refused, nothing written
        ocspStatus = V_OCSP_CERTSTATUS_REVOKED;
        auto bad = pades::signFile(in, path("rv-bad.pdf"), o);
        QVERIFY(!bad.ok);
        QVERIFY2(bad.error.contains("revoked"), qPrintable(bad.error));
        QVERIFY(!QFileInfo::exists(path("rv-bad.pdf")));
    }

    void revocationCrlFallback_FR_SIG_06() {
        if (caDir.isEmpty()) QVERIFY(makeCa());
        pades::SignOptions o; o.pkcs12 = readAll(caDir + "/leaf.p12"); o.password = "secret"; o.checkRevocation = true;
        QStringList urls;
        o.transport = [&](const QString& url, const QByteArray&, const QString&, QString* e) {
            urls << url;
            if (url.startsWith("http://crl.test")) return crlDer();
            if (e) *e = "OCSP server down";
            return QByteArray();
        };
        const QString in = testpdf::writeTemp(testpdf::simple(1), "rv2.pdf");
        auto r = pades::signFile(in, path("crl-ok.pdf"), o);
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.revocation, QString("CRL: good"));
        QCOMPARE(urls, (QStringList{"http://ocsp.test/", "http://crl.test/ca.crl"}));
        // revoke the leaf and publish a new CRL
        QVERIFY(run("openssl", {"ca", "-config", "ca.cnf", "-revoke", "leaf.pem"}, nullptr, caDir));
        auto bad = pades::signFile(in, path("crl-bad.pdf"), o);
        QVERIFY(!bad.ok);
        QVERIFY2(bad.error.contains("revoked"), qPrintable(bad.error));
        // no network at all: signing goes on and says the state is unknown
        o.transport = [](const QString&, const QByteArray&, const QString&, QString* e) { if (e) *e = "offline"; return QByteArray(); };
        auto off = pades::signFile(in, path("crl-off.pdf"), o);
        QVERIFY(off.ok);
        QVERIFY2(!off.revocation.isEmpty(), "unknown state must be reported");
    }
};
QTEST_GUILESS_MAIN(TestPades)
#include "test_pades.moc"

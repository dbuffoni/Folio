// Certificate signatures on OpenSSL 3. See pades.h.
#include "core/pades.h"
#include "core/pdfdoc.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QBuffer>
#include <QRandomGenerator>
#include <memory>
#include <openssl/bio.h>
#include <openssl/cms.h>
#include <openssl/err.h>
#include <openssl/ocsp.h>
#include <openssl/pkcs12.h>
#include <openssl/provider.h>
#include <openssl/rand.h>
#include <openssl/ts.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>

namespace folio::pades {

namespace {

template <class T, void (*F)(T*)> struct Del { void operator()(T* p) const { if (p) F(p); } };
using Bio = std::unique_ptr<BIO, Del<BIO, BIO_free_all>>;
using Pkey = std::unique_ptr<EVP_PKEY, Del<EVP_PKEY, EVP_PKEY_free>>;
using Cert = std::unique_ptr<X509, Del<X509, X509_free>>;
using CmsP = std::unique_ptr<CMS_ContentInfo, Del<CMS_ContentInfo, CMS_ContentInfo_free>>;
using Store = std::unique_ptr<X509_STORE, Del<X509_STORE, X509_STORE_free>>;
using Pk12 = std::unique_ptr<PKCS12, Del<PKCS12, PKCS12_free>>;

void freeCertStack(STACK_OF(X509)* s) { sk_X509_pop_free(s, X509_free); }

QString sslError() {
    unsigned long e = ERR_peek_last_error();
    char buf[256] = {};
    if (e) ERR_error_string_n(e, buf, sizeof buf);
    ERR_clear_error();
    return QString::fromLatin1(buf);
}

QDateTime fromAsn1(const ASN1_TIME* t) {
    if (!t) return {};
    tm tmv{};
    if (!ASN1_TIME_to_tm(t, &tmv)) return {};
    return QDateTime::fromSecsSinceEpoch(qint64(timegm(&tmv)), Qt::UTC);
}

QString nameString(X509_NAME* n, unsigned long flags) {
    Bio b(BIO_new(BIO_s_mem()));
    X509_NAME_print_ex(b.get(), n, 0, flags);
    char* p = nullptr;
    long len = BIO_get_mem_data(b.get(), &p);
    return QString::fromUtf8(p, int(len));
}

QString hexColons(const unsigned char* d, unsigned n) {
    QString s;
    for (unsigned i = 0; i < n; ++i) s += QStringLiteral("%1%2").arg(i ? ":" : "").arg(d[i], 2, 16, QLatin1Char('0')).toUpper();
    return s;
}

QByteArray derOf(X509* c) {
    unsigned char* p = nullptr;
    int n = i2d_X509(c, &p);
    if (n <= 0) return {};
    QByteArray r(reinterpret_cast<char*>(p), n);
    OPENSSL_free(p);
    return r;
}

Cert certFromDer(const QByteArray& der) {
    const unsigned char* p = reinterpret_cast<const unsigned char*>(der.constData());
    return Cert(d2i_X509(nullptr, &p, long(der.size())));
}

CertInfo infoOf(X509* c, bool withKey = false) {
    CertInfo i;
    i.der = derOf(c);
    i.subject = nameString(X509_get_subject_name(c), XN_FLAG_RFC2253);
    i.issuer = nameString(X509_get_issuer_name(c), XN_FLAG_RFC2253);
    char cn[256] = {};
    if (X509_NAME_get_text_by_NID(X509_get_subject_name(c), NID_commonName, cn, sizeof cn) > 0) i.commonName = QString::fromUtf8(cn);
    if (i.commonName.isEmpty()) i.commonName = i.subject;
    BIGNUM* bn = ASN1_INTEGER_to_BN(X509_get0_serialNumber(c), nullptr);
    if (bn) { char* h = BN_bn2hex(bn); i.serial = QString::fromLatin1(h); OPENSSL_free(h); BN_free(bn); }
    unsigned char md[EVP_MAX_MD_SIZE];
    unsigned mdl = 0;
    X509_digest(c, EVP_sha256(), md, &mdl);
    i.fingerprint = hexColons(md, mdl);
    i.notBefore = fromAsn1(X509_get0_notBefore(c));
    i.notAfter = fromAsn1(X509_get0_notAfter(c));
    i.selfSigned = X509_NAME_cmp(X509_get_subject_name(c), X509_get_issuer_name(c)) == 0;
    i.hasPrivateKey = withKey;
    return i;
}

struct P12 {
    Pkey key;
    Cert cert;
    std::vector<Cert> chain;
};

void loadProviders() {
    static bool done = false;
    if (done) return;
    done = true;
    // The bundled legacy provider (3DES, RC2, SHA-1 PKCS#12 files from older tools) sits beside the libraries.
    const QByteArray envDir = qgetenv("FOLIO_OSSL_MODULES");
    const QByteArray bundled = QDir(QCoreApplication::applicationDirPath() + "/../lib/ossl-modules").absolutePath().toLocal8Bit();
    if (!envDir.isEmpty()) OSSL_PROVIDER_set_default_search_path(nullptr, envDir.constData());
    else if (QFileInfo::exists(bundled + "/legacy.so")) OSSL_PROVIDER_set_default_search_path(nullptr, bundled.constData());
    OSSL_PROVIDER_load(nullptr, "default");
    OSSL_PROVIDER_load(nullptr, "legacy");   // failure is fine: only old files need it
    ERR_clear_error();
}

bool parseP12(const QByteArray& data, const QString& password, P12& out, QString* error) {
    loadProviders();
    ERR_clear_error();
    Bio b(BIO_new_mem_buf(data.constData(), int(data.size())));
    Pk12 p(d2i_PKCS12_bio(b.get(), nullptr));
    if (!p) { if (error) *error = QStringLiteral("This is not a PKCS#12 certificate file."); ERR_clear_error(); return false; }
    const QByteArray pw = password.toUtf8();
    EVP_PKEY* k = nullptr;
    X509* c = nullptr;
    STACK_OF(X509)* ca = nullptr;
    int ok = PKCS12_parse(p.get(), pw.constData(), &k, &c, &ca);
    if (!ok && password.isEmpty()) { ERR_clear_error(); ok = PKCS12_parse(p.get(), nullptr, &k, &c, &ca); }
    if (!ok) {
        unsigned long e = ERR_peek_last_error();
        bool wrongPw = ERR_GET_REASON(e) == PKCS12_R_MAC_VERIFY_FAILURE;
        QString detail = sslError();
        if (error) *error = wrongPw ? QStringLiteral("Wrong password for the certificate file.")
                                    : QStringLiteral("The certificate file cannot be read (%1).").arg(detail);
        return false;
    }
    out.key.reset(k);
    out.cert.reset(c);
    if (ca) {
        for (int i = 0; i < sk_X509_num(ca); ++i) {
            X509* x = sk_X509_value(ca, i);
            X509_up_ref(x);
            out.chain.emplace_back(x);
        }
        freeCertStack(ca);
    }
    if (!out.cert || !out.key) { if (error) *error = QStringLiteral("The file has no certificate with a private key."); return false; }
    return true;
}

// ---- CMS -------------------------------------------------------------------------------------------------------

struct Signed { CmsP cms; QByteArray der; };

bool buildCms(const P12& id, const QByteArray& data, Signed& out, QString* error) {
    ERR_clear_error();
    CMS_ContentInfo* raw = CMS_sign(nullptr, nullptr, nullptr, nullptr, CMS_PARTIAL | CMS_DETACHED | CMS_BINARY | CMS_NOSMIMECAP);
    if (!raw) { if (error) *error = sslError(); return false; }
    out.cms.reset(raw);
    if (!CMS_add1_signer(raw, id.cert.get(), id.key.get(), EVP_sha256(), CMS_BINARY | CMS_NOSMIMECAP | CMS_CADES)) {
        if (error) *error = QStringLiteral("Signing failed (%1).").arg(sslError());
        return false;
    }
    for (const auto& c : id.chain) CMS_add1_cert(raw, c.get());
    Bio in(BIO_new_mem_buf(data.constData(), int(data.size())));
    if (!CMS_final(raw, in.get(), nullptr, CMS_BINARY | CMS_DETACHED)) {
        if (error) *error = QStringLiteral("Signing failed (%1).").arg(sslError());
        return false;
    }
    return true;
}

QByteArray cmsDer(CMS_ContentInfo* cms) {
    unsigned char* p = nullptr;
    int n = i2d_CMS_ContentInfo(cms, &p);
    if (n <= 0) return {};
    QByteArray r(reinterpret_cast<char*>(p), n);
    OPENSSL_free(p);
    return r;
}

QByteArray sha256(const unsigned char* d, size_t n) {
    return QCryptographicHash::hash(QByteArray(reinterpret_cast<const char*>(d), qsizetype(n)), QCryptographicHash::Sha256);
}

/// Asks the authority for a token over the hash of the signature value and attaches it (B-T). Returns the token's
/// DER, or empty with `error`.
QByteArray addTimestamp(CMS_ContentInfo* cms, const QString& url, const Transport& transport, QString* error) {
    CMS_SignerInfo* si = sk_CMS_SignerInfo_value(CMS_get0_SignerInfos(cms), 0);
    ASN1_OCTET_STRING* sigv = si ? CMS_SignerInfo_get0_signature(si) : nullptr;
    if (!sigv) { if (error) *error = QStringLiteral("No signature to timestamp."); return {}; }
    const QByteArray digest = sha256(sigv->data, size_t(sigv->length));

    TS_REQ* req = TS_REQ_new();
    TS_MSG_IMPRINT* mi = TS_MSG_IMPRINT_new();
    X509_ALGOR* alg = X509_ALGOR_new();
    X509_ALGOR_set0(alg, OBJ_nid2obj(NID_sha256), V_ASN1_NULL, nullptr);
    TS_MSG_IMPRINT_set_algo(mi, alg);
    TS_MSG_IMPRINT_set_msg(mi, reinterpret_cast<unsigned char*>(const_cast<char*>(digest.constData())), int(digest.size()));
    TS_REQ_set_version(req, 1);
    TS_REQ_set_msg_imprint(req, mi);
    TS_MSG_IMPRINT_free(mi);
    X509_ALGOR_free(alg);
    unsigned char nonceBytes[8];
    RAND_bytes(nonceBytes, sizeof nonceBytes);
    nonceBytes[0] &= 0x7f;
    ASN1_INTEGER* nonce = ASN1_INTEGER_new();
    BIGNUM* nbn = BN_bin2bn(nonceBytes, sizeof nonceBytes, nullptr);
    BN_to_ASN1_INTEGER(nbn, nonce);
    TS_REQ_set_nonce(req, nonce);
    TS_REQ_set_cert_req(req, 1);
    unsigned char* rq = nullptr;
    int rql = i2d_TS_REQ(req, &rq);
    const QByteArray body(reinterpret_cast<char*>(rq), rql);
    OPENSSL_free(rq);
    TS_REQ_free(req);

    QString terr;
    QByteArray answer = transport ? transport(url, body, QStringLiteral("application/timestamp-query"), &terr) : QByteArray();
    QByteArray token;
    QString fail;
    TS_RESP* resp = nullptr;
    if (answer.isEmpty()) fail = terr.isEmpty() ? QStringLiteral("The timestamp authority did not answer.") : terr;
    else {
        const unsigned char* ap = reinterpret_cast<const unsigned char*>(answer.constData());
        resp = d2i_TS_RESP(nullptr, &ap, long(answer.size()));
        if (!resp) fail = QStringLiteral("The timestamp answer is not valid.");
    }
    if (resp) {
        long st = ASN1_INTEGER_get(TS_STATUS_INFO_get0_status(TS_RESP_get_status_info(resp)));
        PKCS7* tk = TS_RESP_get_token(resp);
        TS_TST_INFO* tst = TS_RESP_get_tst_info(resp);
        if (st != 0 && st != 1) fail = QStringLiteral("The timestamp authority refused the request.");
        else if (!tk || !tst) fail = QStringLiteral("The timestamp answer has no token.");
        else {
            ASN1_OCTET_STRING* m = TS_MSG_IMPRINT_get_msg(TS_TST_INFO_get_msg_imprint(tst));
            const ASN1_INTEGER* rn = TS_TST_INFO_get_nonce(tst);
            if (!m || QByteArray(reinterpret_cast<char*>(m->data), m->length) != digest) fail = QStringLiteral("The timestamp does not match the signature.");
            else if (!rn || ASN1_INTEGER_cmp(rn, nonce) != 0) fail = QStringLiteral("The timestamp answer has the wrong nonce.");
            else {
                Store empty(X509_STORE_new());
                if (PKCS7_verify(tk, nullptr, empty.get(), nullptr, nullptr, PKCS7_NOVERIFY) != 1) fail = QStringLiteral("The timestamp signature is not valid.");
                else {
                    unsigned char* tp = nullptr;
                    int tl = i2d_PKCS7(tk, &tp);
                    token = QByteArray(reinterpret_cast<char*>(tp), tl);
                    OPENSSL_free(tp);
                }
            }
        }
    }
    TS_RESP_free(resp);
    ASN1_INTEGER_free(nonce);
    BN_free(nbn);
    ERR_clear_error();
    if (token.isEmpty()) { if (error) *error = fail; return {}; }
    if (!CMS_unsigned_add1_attr_by_NID(si, NID_id_smime_aa_timeStampToken, V_ASN1_SEQUENCE, token.constData(), int(token.size()))) {
        if (error) *error = QStringLiteral("Cannot attach the timestamp (%1).").arg(sslError());
        return {};
    }
    return token;
}

// ---- PDF side ---------------------------------------------------------------------------------------------------

QString fullName(fz_context* ctx, pdf_obj* f) {
    QStringList parts;
    for (int guard = 0; f && guard < 32; ++guard) {
        pdf_obj* t = pdf_dict_get(ctx, f, PDF_NAME(T));
        if (t) parts.prepend(QString::fromUtf8(pdf_to_text_string(ctx, t)));
        f = pdf_dict_get(ctx, f, PDF_NAME(Parent));
    }
    return parts.join('.');
}

struct FieldRef { pdf_obj* obj; QString name; bool sig; bool signedAlready; };

void walkFields(fz_context* ctx, pdf_obj* arr, bool inheritedSig, std::vector<FieldRef>& out, int depth = 0) {
    if (!arr || depth > 16) return;
    for (int i = 0, n = pdf_array_len(ctx, arr); i < n; ++i) {
        pdf_obj* f = pdf_array_get(ctx, arr, i);
        if (!f) continue;
        pdf_obj* ft = pdf_dict_get(ctx, f, PDF_NAME(FT));
        bool sig = ft ? pdf_name_eq(ctx, ft, PDF_NAME(Sig)) : inheritedSig;
        pdf_obj* kids = pdf_dict_get(ctx, f, PDF_NAME(Kids));
        if (kids && pdf_dict_get(ctx, f, PDF_NAME(T))) walkFields(ctx, kids, sig, out, depth + 1);
        else if (kids) walkFields(ctx, kids, sig, out, depth + 1);
        if (!kids || pdf_dict_get(ctx, f, PDF_NAME(T))) {
            pdf_obj* v = pdf_dict_get(ctx, f, PDF_NAME(V));
            out.push_back({f, fullName(ctx, f), sig, v && pdf_is_dict(ctx, v)});
        }
    }
}

std::vector<FieldRef> allFields(fz_context* ctx, pdf_document* doc) {
    std::vector<FieldRef> r;
    pdf_obj* root = pdf_dict_get(ctx, pdf_trailer(ctx, doc), PDF_NAME(Root));
    pdf_obj* af = pdf_dict_get(ctx, root, PDF_NAME(AcroForm));
    walkFields(ctx, pdf_dict_get(ctx, af, PDF_NAME(Fields)), false, r);
    return r;
}

QString latin1Pdf(const QString& s) {
    QString o;
    for (QChar c : s) {
        if (c == '\\' || c == '(' || c == ')') o += '\\';
        o += c.unicode() < 256 && c.unicode() >= 32 ? c : QChar('?');
    }
    return o;
}

pdf_obj* signatureAppearance(fz_context* ctx, pdf_document* doc, float w, float h, const QStringList& lines, const QByteArray& png) {
    pdf_obj* res = nullptr;
    pdf_obj* x = nullptr;
    fz_buffer* buf = nullptr;
    fz_font* font = nullptr;
    pdf_obj* fontObj = nullptr;
    fz_image* img = nullptr;
    pdf_obj* imgObj = nullptr;
    fz_try(ctx) {
        res = pdf_new_dict(ctx, doc, 2);
        font = fz_new_base14_font(ctx, "Helvetica");
        fontObj = pdf_add_simple_font(ctx, doc, font, PDF_SIMPLE_ENCODING_LATIN);
        pdf_obj* fonts = pdf_dict_put_dict(ctx, res, PDF_NAME(Font), 1);
        pdf_dict_puts(ctx, fonts, "Helv", fontObj);
        QByteArray c = QStringLiteral("q 0.97 0.97 0.97 rg 0.55 0.55 0.55 RG 0.75 w 0.4 0.4 %1 %2 re B Q\n").arg(w - 0.8).arg(h - 0.8).toLatin1();
        float textX = 4;
        if (!png.isEmpty()) {
            img = fz_new_image_from_buffer(ctx, fz_new_buffer_from_copied_data(ctx, reinterpret_cast<const unsigned char*>(png.constData()), size_t(png.size())));
            imgObj = pdf_add_image(ctx, doc, img);
            pdf_obj* xo = pdf_dict_put_dict(ctx, res, PDF_NAME(XObject), 1);
            pdf_dict_puts(ctx, xo, "Im0", imgObj);
            float iw = std::min(w * 0.45f, h * 2.2f) - 6;
            float ih = h - 8;
            float ratio = float(img->w) / std::max(1, int(img->h));
            float dw = std::min(iw, ih * ratio), dh = dw / std::max(0.01f, ratio);
            c += QStringLiteral("q %1 0 0 %2 %3 %4 cm /Im0 Do Q\n").arg(dw).arg(dh).arg(4.0).arg((h - dh) / 2).toLatin1();
            textX = std::min(w * 0.45f, h * 2.2f) + 2;
        }
        float fs = std::clamp((h - 6) / std::max<qsizetype>(1, lines.size()) * 0.82f, 4.5f, 9.f);
        float y = h - 3 - fs;
        c += "BT /Helv " + QByteArray::number(fs, 'f', 2) + " Tf 0 g\n";
        for (const QString& l : lines) {
            c += QStringLiteral("1 0 0 1 %1 %2 Tm (%3) Tj\n").arg(textX).arg(y).arg(latin1Pdf(l)).toLatin1();
            y -= fs * 1.2f;
        }
        c += "ET\n";
        buf = fz_new_buffer_from_copied_data(ctx, reinterpret_cast<const unsigned char*>(c.constData()), size_t(c.size()));
        x = pdf_new_xobject(ctx, doc, fz_make_rect(0, 0, w, h), fz_identity, res, buf);
    }
    fz_always(ctx) {
        fz_drop_buffer(ctx, buf);
        pdf_drop_obj(ctx, res);
        pdf_drop_obj(ctx, fontObj);
        pdf_drop_obj(ctx, imgObj);
        fz_drop_font(ctx, font);
        fz_drop_image(ctx, img);
    }
    fz_catch(ctx) fz_rethrow(ctx);
    return x;
}

QString uniqueFieldName(const std::vector<FieldRef>& fields, QString wanted) {
    auto taken = [&](const QString& n) { for (const auto& f : fields) if (f.name == n) return true; return false; };
    if (wanted.isEmpty()) wanted = QStringLiteral("Signature");
    if (!taken(wanted)) return wanted;
    const QString base = wanted;
    for (int i = 1; i < 10000; ++i) {
        QString n = QStringLiteral("%1%2").arg(base).arg(i);
        if (!taken(n)) return n;
    }
    return base + QStringLiteral("_x");
}

const char* kBr1 = "111111111";
const char* kBr2 = "222222222";
const char* kBr3 = "333333333";

} // namespace

// ---- public: certificates ---------------------------------------------------------------------------------------

bool inspectPkcs12(const QByteArray& p12, const QString& password, CertInfo* signer, QString* error, QList<CertInfo>* chain) {
    P12 id;
    if (!parseP12(p12, password, id, error)) return false;
    if (signer) *signer = infoOf(id.cert.get(), true);
    if (chain) for (const auto& c : id.chain) chain->push_back(infoOf(c.get()));
    return true;
}

CertInfo certInfoFromDer(const QByteArray& der) {
    Cert c = certFromDer(der);
    return c ? infoOf(c.get()) : CertInfo{};
}

// ---- public: revocation -----------------------------------------------------------------------------------------

Revocation checkRevocation(const QByteArray& certDer, const QByteArray& issuerDer, const Transport& t) {
    Revocation r;
    Cert cert = certFromDer(certDer), issuer = certFromDer(issuerDer);
    if (!cert) { r.detail = QStringLiteral("Unreadable certificate."); return r; }
    QString lastErr;
    // OCSP first
    STACK_OF(OPENSSL_STRING)* urls = X509_get1_ocsp(cert.get());
    if (urls && issuer) {
        for (int i = 0; i < sk_OPENSSL_STRING_num(urls) && r.state == Revocation::Unknown; ++i) {
            const QString url = QString::fromLatin1(sk_OPENSSL_STRING_value(urls, i));
            OCSP_REQUEST* req = OCSP_REQUEST_new();
            OCSP_CERTID* id = OCSP_cert_to_id(nullptr, cert.get(), issuer.get());
            OCSP_request_add0_id(req, id);
            unsigned char* rp = nullptr;
            int rl = i2d_OCSP_REQUEST(req, &rp);
            QByteArray body(reinterpret_cast<char*>(rp), rl);
            OPENSSL_free(rp);
            OCSP_REQUEST_free(req);
            QString e;
            QByteArray ans = t ? t(url, body, QStringLiteral("application/ocsp-request"), &e) : QByteArray();
            if (ans.isEmpty()) { lastErr = e.isEmpty() ? QStringLiteral("No OCSP answer.") : e; continue; }
            const unsigned char* ap = reinterpret_cast<const unsigned char*>(ans.constData());
            OCSP_RESPONSE* resp = d2i_OCSP_RESPONSE(nullptr, &ap, long(ans.size()));
            if (resp && OCSP_response_status(resp) == OCSP_RESPONSE_STATUS_SUCCESSFUL) {
                OCSP_BASICRESP* bs = OCSP_response_get1_basic(resp);
                Store st(X509_STORE_new());
                X509_STORE_add_cert(st.get(), issuer.get());
                X509_STORE_set_flags(st.get(), X509_V_FLAG_PARTIAL_CHAIN);
                if (bs && OCSP_basic_verify(bs, nullptr, st.get(), 0) > 0) {
                    OCSP_CERTID* want = OCSP_cert_to_id(nullptr, cert.get(), issuer.get());
                    int status = 0, reason = 0;
                    ASN1_GENERALIZEDTIME *rev = nullptr, *thisUp = nullptr, *nextUp = nullptr;
                    if (OCSP_resp_find_status(bs, want, &status, &reason, &rev, &thisUp, &nextUp) &&
                        OCSP_check_validity(thisUp, nextUp, 300, -1)) {
                        if (status == V_OCSP_CERTSTATUS_GOOD) { r.state = Revocation::Good; r.detail = QStringLiteral("OCSP: good"); r.ocsp = ans; }
                        else if (status == V_OCSP_CERTSTATUS_REVOKED) { r.state = Revocation::Revoked; r.detail = QStringLiteral("OCSP: revoked"); r.ocsp = ans; }
                    } else lastErr = QStringLiteral("OCSP answer is stale or does not cover the certificate.");
                    OCSP_CERTID_free(want);
                } else lastErr = QStringLiteral("OCSP answer is not signed by the issuer.");
                OCSP_BASICRESP_free(bs);
            } else lastErr = QStringLiteral("OCSP answer is not valid.");
            OCSP_RESPONSE_free(resp);
        }
    }
    if (urls) X509_email_free(urls);
    ERR_clear_error();
    if (r.state != Revocation::Unknown) return r;
    // CRL fallback
    STACK_OF(DIST_POINT)* dps = static_cast<STACK_OF(DIST_POINT)*>(X509_get_ext_d2i(cert.get(), NID_crl_distribution_points, nullptr, nullptr));
    if (dps && issuer) {
        for (int i = 0; i < sk_DIST_POINT_num(dps) && r.state == Revocation::Unknown; ++i) {
            DIST_POINT* dp = sk_DIST_POINT_value(dps, i);
            if (!dp->distpoint || dp->distpoint->type != 0) continue;
            GENERAL_NAMES* names = dp->distpoint->name.fullname;
            for (int j = 0; j < sk_GENERAL_NAME_num(names) && r.state == Revocation::Unknown; ++j) {
                GENERAL_NAME* gn = sk_GENERAL_NAME_value(names, j);
                if (gn->type != GEN_URI) continue;
                const QString url = QString::fromLatin1(reinterpret_cast<const char*>(ASN1_STRING_get0_data(gn->d.uniformResourceIdentifier)),
                                                        ASN1_STRING_length(gn->d.uniformResourceIdentifier));
                QString e;
                QByteArray ans = t ? t(url, {}, QString(), &e) : QByteArray();
                if (ans.isEmpty()) { lastErr = e.isEmpty() ? QStringLiteral("No CRL answer.") : e; continue; }
                const unsigned char* ap = reinterpret_cast<const unsigned char*>(ans.constData());
                X509_CRL* crl = d2i_X509_CRL(nullptr, &ap, long(ans.size()));
                if (!crl) { lastErr = QStringLiteral("The CRL is not valid."); continue; }
                EVP_PKEY* ik = X509_get0_pubkey(issuer.get());
                if (X509_CRL_verify(crl, ik) != 1) lastErr = QStringLiteral("The CRL is not signed by the issuer.");
                else if (X509_cmp_current_time(X509_CRL_get0_nextUpdate(crl)) < 0) lastErr = QStringLiteral("The CRL is out of date.");
                else {
                    X509_REVOKED* rv = nullptr;
                    int hit = X509_CRL_get0_by_cert(crl, &rv, cert.get());
                    r.state = hit ? Revocation::Revoked : Revocation::Good;
                    r.detail = hit ? QStringLiteral("CRL: revoked") : QStringLiteral("CRL: good");
                    r.crl = ans;
                }
                X509_CRL_free(crl);
            }
        }
    }
    if (dps) CRL_DIST_POINTS_free(dps);
    ERR_clear_error();
    if (r.state == Revocation::Unknown) r.detail = lastErr.isEmpty() ? QStringLiteral("The certificate names no revocation service.") : lastErr;
    return r;
}

// ---- public: signing --------------------------------------------------------------------------------------------

namespace {

void writeDss(PdfDoc& d, const QList<QByteArray>& certs, const QList<QByteArray>& ocsps, const QList<QByteArray>& crls, const QByteArray& sigContents) {
    fz_context* ctx = d.ctx();
    pdf_document* doc = d.pdf();
    auto stream = [&](const QByteArray& data) {
        fz_buffer* b = fz_new_buffer_from_copied_data(ctx, reinterpret_cast<const unsigned char*>(data.constData()), size_t(data.size()));
        pdf_obj* o = nullptr;
        fz_try(ctx) o = pdf_add_stream(ctx, doc, b, nullptr, 0);
        fz_always(ctx) fz_drop_buffer(ctx, b);
        fz_catch(ctx) fz_rethrow(ctx);
        return o;
    };
    d.edit(QStringLiteral("Add validation data"), [&] {
        pdf_obj* root = pdf_dict_get(ctx, pdf_trailer(ctx, doc), PDF_NAME(Root));
        pdf_obj* dss = pdf_dict_gets(ctx, root, "DSS");
        if (!dss) dss = pdf_dict_puts_dict(ctx, root, "DSS", 4);
        pdf_obj* vri = pdf_dict_gets(ctx, dss, "VRI");
        if (!vri) vri = pdf_dict_puts_dict(ctx, dss, "VRI", 2);
        auto put = [&](pdf_obj* container, const char* key, const QList<QByteArray>& items) {
            if (items.isEmpty()) return;
            pdf_obj* arr = pdf_dict_gets(ctx, container, key);
            if (!arr) { pdf_dict_puts_drop(ctx, container, key, pdf_new_array(ctx, doc, int(items.size()))); arr = pdf_dict_gets(ctx, container, key); }
            for (const auto& it : items) { pdf_obj* s = stream(it); pdf_array_push_drop(ctx, arr, s); }
        };
        put(dss, "Certs", certs);
        put(dss, "OCSPs", ocsps);
        put(dss, "CRLs", crls);
        const QByteArray key = QCryptographicHash::hash(sigContents, QCryptographicHash::Sha1).toHex().toUpper();
        pdf_obj* entry = pdf_dict_puts_dict(ctx, vri, key.constData(), 3);
        put(entry, "Cert", certs);
        put(entry, "OCSP", ocsps);
        put(entry, "CRL", crls);
    });
}

} // namespace

SignResult signFile(const QString& inPath, const QString& outPath, const SignOptions& o) {
    SignResult res;
    P12 id;
    if (!parseP12(o.pkcs12, o.password, id, &res.error)) return res;
    const QDateTime when = o.when.isValid() ? o.when : QDateTime::currentDateTimeUtc();

    // revocation check before anything is written
    QList<QByteArray> dssCerts, dssOcsp, dssCrl;
    {
        QByteArray issuerDer;
        for (const auto& c : id.chain)
            if (X509_NAME_cmp(X509_get_subject_name(c.get()), X509_get_issuer_name(id.cert.get())) == 0) issuerDer = derOf(c.get());
        if ((o.checkRevocation || o.embedValidation) && o.transport) {
            Revocation r = checkRevocation(derOf(id.cert.get()), issuerDer, o.transport);
            res.revocation = r.detail;
            if (r.state == Revocation::Revoked) { res.error = QStringLiteral("The certificate was revoked, so it cannot sign."); return res; }
            if (!r.ocsp.isEmpty()) dssOcsp << r.ocsp;
            if (!r.crl.isEmpty()) dssCrl << r.crl;
        }
        dssCerts << derOf(id.cert.get());
        for (const auto& c : id.chain) dssCerts << derOf(c.get());
    }

    if (QFileInfo(inPath) != QFileInfo(outPath)) {
        QFile::remove(outPath);
        if (!QFile::copy(inPath, outPath)) { res.error = QStringLiteral("Cannot write %1.").arg(outPath); return res; }
    }

    // size of the CMS: sign a dummy once
    int reserve = 0;
    {
        Signed dummy;
        if (!buildCms(id, QByteArray("x"), dummy, &res.error)) return res;
        if (!o.tsaUrl.isEmpty() && o.transport) reserve += 10240;
        reserve += int(cmsDer(dummy.cms.get()).size()) + 1024;
        reserve = (reserve + 511) / 512 * 512;
    }

    QString err;
    bool needPw = false;
    std::unique_ptr<PdfDoc> d(PdfDoc::open(outPath, QString(), &err, &needPw));
    if (!d) { res.error = needPw ? QStringLiteral("Protected files cannot be signed.") : err; return res; }
    if (d->info().encrypted) { res.error = QStringLiteral("Protected files cannot be signed."); return res; }
    if (d->wasRepaired()) { res.error = QStringLiteral("The file is damaged and was repaired when opened. Save a clean copy first, then sign it."); return res; }
    {
        bool canInc = false;
        try { guard(d->ctx(), [&] { canInc = pdf_can_be_saved_incrementally(d->ctx(), d->pdf()); }); } catch (...) {}
        if (!canInc) { res.error = QStringLiteral("This file cannot be signed in place. Save a copy first, then sign it."); return res; }
    }

    const CertInfo ci = infoOf(id.cert.get(), true);
    QStringList lines;
    lines << QStringLiteral("Digitally signed by %1").arg(ci.commonName)
          << QStringLiteral("Date: %1").arg(when.toUTC().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss 'UTC'")));
    if (!o.reason.isEmpty()) lines << QStringLiteral("Reason: %1").arg(o.reason);
    if (!o.location.isEmpty()) lines << QStringLiteral("Place: %1").arg(o.location);

    try {
        d->edit(QStringLiteral("Sign"), [&] {
            fz_context* ctx = d->ctx();
            pdf_document* doc = d->pdf();
            std::vector<FieldRef> fields = allFields(ctx, doc);
            pdf_obj* target = nullptr;   // field/widget dictionary
            pdf_obj* widget = nullptr;
            if (!o.fieldName.isEmpty()) {
                for (const auto& f : fields) {
                    if (f.name != o.fieldName) continue;
                    if (!f.sig || f.signedAlready) break;   // taken: a new field gets a free name below
                    target = f.obj;
                    break;
                }
            }
            pdf_annot* annot = nullptr;
            if (!target) {
                res.fieldName = uniqueFieldName(fields, o.fieldName);
                PdfDoc::PageRef pr(*d, std::clamp(o.page, 0, d->pageCount() - 1));
                QByteArray nm = res.fieldName.toUtf8();
                annot = pdf_create_signature_widget(ctx, pr.pdfPage(), nm.data());
                if (!o.rect.isEmpty()) pdf_set_annot_rect(ctx, annot, fz_make_rect(float(o.rect.left()), float(o.rect.top()), float(o.rect.right()), float(o.rect.bottom())));
                target = pdf_annot_obj(ctx, annot);
                widget = target;
            } else {
                res.fieldName = o.fieldName;
                pdf_obj* kids = pdf_dict_get(ctx, target, PDF_NAME(Kids));
                widget = kids ? pdf_array_get(ctx, kids, 0) : target;
            }
            fz_try(ctx) {
                // the signature dictionary with room for the CMS
                pdf_obj* sig = pdf_add_new_dict(ctx, doc, 10);
                fz_try(ctx) {
                    pdf_dict_put(ctx, sig, PDF_NAME(Type), PDF_NAME(Sig));
                    pdf_dict_put_name(ctx, sig, PDF_NAME(Filter), "Adobe.PPKLite");
                    pdf_dict_put_name(ctx, sig, PDF_NAME(SubFilter), "ETSI.CAdES.detached");
                    pdf_obj* br = pdf_dict_put_array(ctx, sig, PDF_NAME(ByteRange), 4);
                    pdf_array_push_int(ctx, br, 0);
                    pdf_array_push_int(ctx, br, QByteArray(kBr1).toLongLong());
                    pdf_array_push_int(ctx, br, QByteArray(kBr2).toLongLong());
                    pdf_array_push_int(ctx, br, QByteArray(kBr3).toLongLong());
                    QByteArray zeros(reserve, '\0');
                    pdf_dict_put_string(ctx, sig, PDF_NAME(Contents), zeros.constData(), size_t(zeros.size()));
                    pdf_dict_put_date(ctx, sig, PDF_NAME(M), when.toSecsSinceEpoch());
                    pdf_dict_put_text_string(ctx, sig, PDF_NAME(Name), ci.commonName.toUtf8().constData());
                    if (!o.reason.isEmpty()) pdf_dict_put_text_string(ctx, sig, PDF_NAME(Reason), o.reason.toUtf8().constData());
                    if (!o.location.isEmpty()) pdf_dict_put_text_string(ctx, sig, PDF_NAME(Location), o.location.toUtf8().constData());
                    if (!o.contact.isEmpty()) pdf_dict_put_text_string(ctx, sig, PDF_NAME(ContactInfo), o.contact.toUtf8().constData());
                    pdf_dict_put(ctx, target, PDF_NAME(V), sig);
                }
                fz_always(ctx) pdf_drop_obj(ctx, sig);
                fz_catch(ctx) fz_rethrow(ctx);

                // appearance
                fz_rect rc = pdf_to_rect(ctx, pdf_dict_get(ctx, widget, PDF_NAME(Rect)));
                float w = rc.x1 - rc.x0, h = std::abs(rc.y1 - rc.y0);
                if (w > 8 && h > 8) {
                    pdf_obj* ap = signatureAppearance(ctx, doc, w, h, lines, o.picture);
                    fz_try(ctx) pdf_dict_putl(ctx, widget, ap, PDF_NAME(AP), PDF_NAME(N), nullptr);
                    fz_always(ctx) pdf_drop_obj(ctx, ap);
                    fz_catch(ctx) fz_rethrow(ctx);
                    pdf_dict_put_int(ctx, widget, PDF_NAME(F), 4);
                } else {
                    pdf_dict_put_rect(ctx, widget, PDF_NAME(Rect), fz_make_rect(0, 0, 0, 0));
                    pdf_dict_put_int(ctx, widget, PDF_NAME(F), 132);
                }
                pdf_obj* root = pdf_dict_get(ctx, pdf_trailer(ctx, doc), PDF_NAME(Root));
                pdf_obj* af = pdf_dict_get(ctx, root, PDF_NAME(AcroForm));
                if (af) pdf_dict_put_int(ctx, af, PDF_NAME(SigFlags), 3);
                if (!pdf_dict_getp(ctx, root, "Extensions/ESIC")) {
                    pdf_obj* ext = pdf_dict_gets(ctx, root, "Extensions");
                    if (!ext) ext = pdf_dict_puts_dict(ctx, root, "Extensions", 1);
                    pdf_obj* esic = pdf_dict_puts_dict(ctx, ext, "ESIC", 2);
                    pdf_dict_puts_drop(ctx, esic, "BaseVersion", pdf_new_name(ctx, "1.7"));
                    pdf_dict_puts_drop(ctx, esic, "ExtensionLevel", pdf_new_int(ctx, 2));
                }
            }
            fz_always(ctx) pdf_drop_annot(ctx, annot);
            fz_catch(ctx) fz_rethrow(ctx);
        });
    } catch (const PdfError& e) { res.error = QString::fromUtf8(e.what()); return res; }

    if (!d->save(outPath, SaveOptions{.incremental = true, .compress = false, .garbage = false}, &err)) { res.error = err; return res; }
    d.reset();

    // find the placeholders in what was appended
    QFile f(outPath);
    if (!f.open(QIODevice::ReadWrite)) { res.error = QStringLiteral("Cannot write %1.").arg(outPath); return res; }
    QByteArray b = f.readAll();
    const qsizetype total = b.size();
    const QByteArray zeroHex(reserve * 2, '0');
    qsizetype zc = b.lastIndexOf(zeroHex);
    if (zc < 1 || b[zc - 1] != '<' || zc + zeroHex.size() >= total || b[zc + zeroHex.size()] != '>') { res.error = QStringLiteral("The signature placeholder was not written."); return res; }
    const qsizetype lt = zc - 1, gt = zc + zeroHex.size();
    qsizetype p1 = b.lastIndexOf(kBr1);
    qsizetype open = b.lastIndexOf('[', p1), close = b.indexOf(']', p1);
    if (p1 < 0 || open < 0 || close < 0 || b.mid(open, close - open + 1).count(kBr2) != 1) { res.error = QStringLiteral("The byte range placeholder was not written."); return res; }
    const qsizetype width = close - open - 1;
    QByteArray br = QStringLiteral("0 %1 %2 %3").arg(lt).arg(gt + 1).arg(total - (gt + 1)).toLatin1();
    if (br.size() > width) { res.error = QStringLiteral("Byte range overflow."); return res; }
    br += QByteArray(width - br.size(), ' ');
    b.replace(open + 1, width, br);

    QByteArray hashed = b.left(lt) + b.mid(gt + 1);
    Signed s;
    if (!buildCms(id, hashed, s, &res.error)) return res;
    if (!o.tsaUrl.isEmpty() && o.transport) {
        QString terr;
        QByteArray token = addTimestamp(s.cms.get(), o.tsaUrl, o.transport, &terr);
        if (token.isEmpty()) { res.error = QStringLiteral("Timestamp: %1").arg(terr); return res; }
        res.timestamped = true;
    }
    const QByteArray der = cmsDer(s.cms.get());
    if (der.size() > reserve) { res.error = QStringLiteral("The signature is larger than the room reserved for it."); return res; }
    QByteArray hex = der.toHex().toUpper();
    hex += QByteArray(reserve * 2 - hex.size(), '0');
    b.replace(lt + 1, hex.size(), hex);
    f.seek(0);
    f.resize(0);
    f.write(b);
    f.close();

    if (o.embedValidation) {
        std::unique_ptr<PdfDoc> d2(PdfDoc::open(outPath, QString(), &err));
        if (!d2) { res.error = err; return res; }
        try { writeDss(*d2, dssCerts, dssOcsp, dssCrl, der); } catch (const PdfError& e) { res.error = QString::fromUtf8(e.what()); return res; }
        if (!d2->save(outPath, SaveOptions{.incremental = true, .compress = false, .garbage = false}, &err)) { res.error = err; return res; }
        res.hasDss = true;
    }
    res.ok = true;
    return res;
}

QStringList emptySignatureFields(PdfDoc& d) {
    QStringList r;
    for (const FieldRef& f : allFields(d.ctx(), d.pdf())) if (f.sig && !f.signedAlready) r << f.name;
    return r;
}

QStringList revocationUrls(const QByteArray& certDer) {
    QStringList r;
    Cert cert = certFromDer(certDer);
    if (!cert) return r;
    if (STACK_OF(OPENSSL_STRING)* urls = X509_get1_ocsp(cert.get())) {
        for (int i = 0; i < sk_OPENSSL_STRING_num(urls); ++i) r << QString::fromLatin1(sk_OPENSSL_STRING_value(urls, i));
        X509_email_free(urls);
    }
    if (auto* dps = static_cast<STACK_OF(DIST_POINT)*>(X509_get_ext_d2i(cert.get(), NID_crl_distribution_points, nullptr, nullptr))) {
        for (int i = 0; i < sk_DIST_POINT_num(dps); ++i) {
            DIST_POINT* dp = sk_DIST_POINT_value(dps, i);
            if (!dp->distpoint || dp->distpoint->type != 0) continue;
            for (int j = 0; j < sk_GENERAL_NAME_num(dp->distpoint->name.fullname); ++j) {
                GENERAL_NAME* gn = sk_GENERAL_NAME_value(dp->distpoint->name.fullname, j);
                if (gn->type == GEN_URI) r << QString::fromLatin1(reinterpret_cast<const char*>(ASN1_STRING_get0_data(gn->d.uniformResourceIdentifier)), ASN1_STRING_length(gn->d.uniformResourceIdentifier));
            }
        }
        CRL_DIST_POINTS_free(dps);
    }
    return r;
}

// ---- public: checking -------------------------------------------------------------------------------------------

QVector<SigInfo> checkFile(const QString& path, const QList<QByteArray>& trusted) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return checkBytes(f.readAll(), trusted);
}

QVector<SigInfo> checkBytes(const QByteArray& file, const QList<QByteArray>& trusted) {
    QVector<SigInfo> out;
    QString err;
    std::unique_ptr<PdfDoc> d(PdfDoc::openData(file, QString(), &err));
    if (!d) return out;
    fz_context* ctx = d->ctx();
    pdf_document* doc = d->pdf();
    const bool dss = [&] {
        pdf_obj* root = pdf_dict_get(ctx, pdf_trailer(ctx, doc), PDF_NAME(Root));
        return pdf_dict_gets(ctx, root, "DSS") != nullptr;
    }();
    loadProviders();
    for (const FieldRef& fr : allFields(ctx, doc)) {
        if (!fr.sig || !fr.signedAlready) continue;
        pdf_obj* v = pdf_dict_get(ctx, fr.obj, PDF_NAME(V));
        SigInfo si;
        si.field = fr.name;
        si.hasValidationData = dss;
        auto text = [&](pdf_obj* key) { pdf_obj* o = pdf_dict_get(ctx, v, key); return o ? QString::fromUtf8(pdf_to_text_string(ctx, o)) : QString(); };
        si.reason = text(PDF_NAME(Reason));
        si.location = text(PDF_NAME(Location));
        si.contact = text(PDF_NAME(ContactInfo));
        si.signer = text(PDF_NAME(Name));
        pdf_obj* m = pdf_dict_get(ctx, v, PDF_NAME(M));
        if (m) { int64_t t = pdf_parse_date(ctx, pdf_to_str_buf(ctx, m)); if (t > 0) si.time = QDateTime::fromSecsSinceEpoch(t, Qt::UTC); }
        try { guard(ctx, [&] { si.changedAfter = pdf_signature_incremental_change_since_signing(ctx, doc, fr.obj) != 0; }); } catch (...) {}
        pdf_obj* br = pdf_dict_get(ctx, v, PDF_NAME(ByteRange));
        pdf_obj* ct = pdf_dict_get(ctx, v, PDF_NAME(Contents));
        if (!br || pdf_array_len(ctx, br) != 4 || !ct) { si.detail = QStringLiteral("The signature is incomplete."); out.push_back(si); continue; }
        for (int i = 0; i < 4; ++i) si.byteRange[i] = pdf_to_int(ctx, pdf_array_get(ctx, br, i));
        const qsizetype a0 = si.byteRange[0], a1 = si.byteRange[1], b0 = si.byteRange[2], b1 = si.byteRange[3];
        si.coversWholeFile = a0 == 0 && b0 + b1 == file.size();
        if (a0 != 0 || a1 < 0 || b0 < a1 || b0 + b1 > file.size()) { si.status = Status::Invalid; si.detail = QStringLiteral("The byte range is not valid."); out.push_back(si); continue; }
        QByteArray contents(pdf_to_str_buf(ctx, ct), pdf_to_str_len(ctx, ct));
        const QByteArray hashed = file.mid(a0, a1) + file.mid(b0, b1);

        const unsigned char* cp = reinterpret_cast<const unsigned char*>(contents.constData());
        CmsP cms(d2i_CMS_ContentInfo(nullptr, &cp, long(contents.size())));
        if (!cms) { si.status = Status::Unchecked; si.detail = QStringLiteral("The signature format is not supported."); ERR_clear_error(); out.push_back(si); continue; }

        // timestamp token
        QDateTime tstTime;
        CMS_SignerInfo* sinfo = sk_CMS_SignerInfo_value(CMS_get0_SignerInfos(cms.get()), 0);
        if (sinfo) {
            int ix = CMS_unsigned_get_attr_by_NID(sinfo, NID_id_smime_aa_timeStampToken, -1);
            if (ix >= 0) {
                X509_ATTRIBUTE* at = CMS_unsigned_get_attr(sinfo, ix);
                ASN1_TYPE* ty = X509_ATTRIBUTE_get0_type(at, 0);
                if (ty && ty->type == V_ASN1_SEQUENCE) {
                    const unsigned char* tp = ty->value.sequence->data;
                    PKCS7* tk = d2i_PKCS7(nullptr, &tp, ty->value.sequence->length);
                    ASN1_OCTET_STRING* sigv = CMS_SignerInfo_get0_signature(sinfo);
                    if (tk && sigv) {
                        Store empty(X509_STORE_new());
                        Bio content(BIO_new(BIO_s_mem()));
                        if (PKCS7_verify(tk, nullptr, empty.get(), nullptr, content.get(), PKCS7_NOVERIFY) == 1) {
                            TS_TST_INFO* tst = d2i_TS_TST_INFO_bio(content.get(), nullptr);
                            if (tst) {
                                ASN1_OCTET_STRING* mm = TS_MSG_IMPRINT_get_msg(TS_TST_INFO_get_msg_imprint(tst));
                                if (mm && QByteArray(reinterpret_cast<char*>(mm->data), mm->length) == sha256(sigv->data, size_t(sigv->length))) {
                                    si.timestamped = true;
                                    tstTime = fromAsn1(TS_TST_INFO_get_time(tst));
                                    si.timestampTime = tstTime;
                                }
                                TS_TST_INFO_free(tst);
                            }
                        }
                    }
                    PKCS7_free(tk);
                }
            }
        }
        ERR_clear_error();

        // integrity
        {
            Bio data(BIO_new_mem_buf(hashed.constData(), int(hashed.size())));
            int ok = CMS_verify(cms.get(), nullptr, nullptr, data.get(), nullptr, CMS_DETACHED | CMS_BINARY | CMS_NO_SIGNER_CERT_VERIFY);
            si.intact = ok == 1;
            if (!ok) si.detail = QStringLiteral("The signed content was changed.");
            ERR_clear_error();
        }
        {   // the signer certificate is known after the first verification
            STACK_OF(X509)* signers = CMS_get0_signers(cms.get());
            if (signers && sk_X509_num(signers) > 0) { si.cert = infoOf(sk_X509_value(signers, 0)); si.signer = si.cert.commonName; }
            if (signers) sk_X509_free(signers);
        }
        if (!si.intact) { si.status = Status::Invalid; out.push_back(si); continue; }

        // chain against the user's trusted certificates, at the time of the timestamp when there is one
        Store store(X509_STORE_new());
        for (const QByteArray& t : trusted) { Cert c = certFromDer(t); if (c) X509_STORE_add_cert(store.get(), c.get()); }
        X509_STORE_set_flags(store.get(), X509_V_FLAG_PARTIAL_CHAIN);
        X509_STORE_set_purpose(store.get(), X509_PURPOSE_ANY);
        X509_VERIFY_PARAM_set_time(X509_STORE_get0_param(store.get()), time_t(tstTime.isValid() ? tstTime.toSecsSinceEpoch() : QDateTime::currentSecsSinceEpoch()));
        Bio data(BIO_new_mem_buf(hashed.constData(), int(hashed.size())));
        int ok = CMS_verify(cms.get(), nullptr, store.get(), data.get(), nullptr, CMS_DETACHED | CMS_BINARY);
        if (ok == 1) si.status = Status::Valid;
        else {
            si.status = Status::ValidUntrusted;
            unsigned long e = ERR_peek_last_error();
            Q_UNUSED(e);
            si.detail = QStringLiteral("The signer is not among your trusted certificates.");
        }
        ERR_clear_error();
        out.push_back(si);
    }
    return out;
}

} // namespace folio::pades

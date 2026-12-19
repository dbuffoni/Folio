# Certificate signatures (PAdES)

Tools > *Sign with a certificate…*, *Check digital signatures…*, *Signing certificates…* (also in the command palette).

- **Format**: detached CMS (`ETSI.CAdES.detached`, SHA-256, signing-certificate-v2) over the exact `/ByteRange`, written as an incremental update, so earlier signatures stay valid. B-T adds an RFC 3161 token; B-LT adds `/DSS` and `/VRI` (certificates, OCSP answers, CRLs).
- **Certificates**: PKCS#12 (`.p12`, `.pfx`), including old 3DES/RC2/SHA-1 files (OpenSSL legacy provider, bundled in the AppImage). The file and its password go to the system keyring (Secret Service: GNOME Keyring, KWallet, KeePassXC); the database holds public data only. Without a keyring the certificate stays in memory until Folio closes.
- **Fields**: an empty signature field is signed in place; otherwise a new field is made. A name that is already taken gets a free one (`Signature`, `Signature1`, …).
- **Trust**: no authority list ships. A signature is "valid" only when its chain ends in a certificate you trust (*Trust this signer…* shows the fingerprint first).
- **Network** (timestamp, OCSP, CRL) is off by default; Folio asks once per host, sends no cookies or credentials, follows no redirects and caps answers at 4 MB. A revoked certificate is refused; an unreachable service only shows a note.
- **Not covered**: smart cards/PKCS#11, qualified (eIDAS) signatures, PAdES-LTA archive timestamps, certifying (DocMDP) signatures.

Tests: `test_pades` (qpdf and pdfsig as oracles, a local CA with OCSP/CRL, a fake timestamp authority), `test_secrets` (real keyring with `FOLIO_TEST_KEYRING=1`), `test_app_gui` (dialogs), `test_release032_shots` (screenshots).

# Third-party notices

Folio is licensed under GPL-3.0-or-later (see `LICENSE`; the combination with AGPL-3.0 code is explained in
`docs/LICENSING.md`). The native build uses the components below. Licences were checked against the Debian/Ubuntu 24.04
copyright files (`/usr/share/doc/<package>/copyright`) of the packages the AppImage bundles; versions are those of
Ubuntu 24.04 (noble). Add every new dependency here before it is merged.

## Linked libraries (dynamically linked from the system or bundled in the AppImage)

| Component | Version | Licence | Notes |
| --- | --- | --- | --- |
| Qt 6 (Core, Gui, Widgets, Svg, Sql, Network, PrintSupport, Concurrent, DBus, plugins) | 6.4.2 | LGPL-3.0-only (Qt also offers GPL-2.0/3.0 and commercial terms) | Dynamically linked, never modified. The AppImage ships the unmodified shared libraries so users can replace them; see "Replacing Qt" in `docs/LICENSING.md`. |
| MuPDF | 1.23.10 | AGPL-3.0-or-later | PDF engine, statically linked in the `folio` binary. Source: <https://mupdf.com/releases/>. The corresponding source of Folio is this repository. |
| FreeType | 2.13.2 | FTL or GPL-2.0-or-later (we use it under GPL-2.0-or-later) | Font rasteriser used by MuPDF. |
| HarfBuzz | 8.3.0 | MIT (Old MIT) | Text shaping used by MuPDF. |
| libjpeg-turbo | 2.1.5 | BSD-3-Clause, IJG licence, Zlib | JPEG codec. |
| OpenJPEG | 2.5.0 | BSD-2-Clause | JPEG 2000 codec. |
| jbig2dec | 0.20 | AGPL-3.0-or-later | JBIG2 decoder (Artifex). |
| zlib | 1.3.0 | Zlib | Deflate. |
| Gumbo | 0.12.0 | Apache-2.0 | HTML5 parser used by MuPDF for HTML/EPUB. |
| MuJS | 1.3.3 | ISC | JavaScript interpreter used by MuPDF (PDF forms). |
| SQLite | 3.45.1 | Public domain | Through the Qt `QSQLITE` driver. |
| libpng, ICU, libxkbcommon, xcb, X11, Wayland client, GLib, D-Bus | system | MIT / BSD / ICU / LGPL-2.1+ | Pulled in by Qt; bundled unmodified in the AppImage. |

## Bundled assets

| Component | Licence | Location |
| --- | --- | --- |
| Lucide icons (subset) | ISC (parts derived from Feather: MIT) | `resources/icons/` |
| Liberation fonts 2.1.5 (Sans, Serif, Mono) | SIL OFL 1.1 | `assets/fonts/liberation/` |
| Handwriting fonts: Allura, Caveat, Dancing Script, Great Vibes, Kalam, Pacifico, Parisienne, Sacramento | SIL OFL 1.1 | `assets/fonts/handwriting/` (licence texts next to each font) |
| Folio logo and icons | CC BY-SA 4.0 | `assets/branding/`, `packaging/icons/` |
| Fonts built into MuPDF (URW base-35 substitutes, Droid, Noto, Source Han as packaged by the distribution) | AGPL-3.0 with font exception, OFL-1.1, Apache-2.0 | Inside the MuPDF library |

## Build and test tools (not distributed)

CMake (BSD-3-Clause), Ninja (Apache-2.0), linuxdeploy and linuxdeploy-plugin-qt (MIT) for the AppImage,
qpdf (Apache-2.0), poppler-utils (GPL-2.0-or-later), mupdf-tools (AGPL-3.0-or-later), Xvfb (MIT/X11).
These are used as separate programs; their output is not subject to their licences.

## Licence texts

Full texts: `LICENSE` (GPL-3.0). The AppImage also carries the Debian copyright file of every bundled library in
`usr/share/doc/folio/third-party/` (copied by `packaging/build-appimage.sh`).

## Tesseract OCR and Leptonica (optional, linked when found at build time)
Tesseract: Apache License 2.0 (GPL-3.0-or-later compatible). Leptonica: BSD-2-Clause-style licence. Language data (eng, ita): Apache License 2.0.
Used by the OCR feature (src/core/opt_ocr.cpp); without them the OCR command reports that it is unavailable.

## OpenSSL 3 (certificate signatures, linked and bundled in the AppImage)
OpenSSL 3.x: Apache License 2.0 (GPL-3.0-or-later compatible). Used by `core/pades.cpp` for PKCS#12, CMS/PAdES signing, RFC 3161 timestamps, OCSP and CRL checks. The AppImage also carries OpenSSL's `legacy` provider so that old PKCS#12 files (3DES, RC2, SHA-1) can be opened.

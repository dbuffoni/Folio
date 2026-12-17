# Licensing

Folio is distributed under the **GNU General Public License, version 3 or (at your option) any later version**
(`LICENSE`). It links MuPDF and jbig2dec, which are **AGPL-3.0-or-later**, and Qt 6, which is **LGPL-3.0**. This page
records why that combination is allowed and what it obliges us to do.

## GPL-3.0 and AGPL-3.0

Section 13 of each licence lets a work licensed under one combine with a work licensed under the other: the GPLv3
text permits linking with AGPLv3 code, and the AGPLv3 text permits the combination, "the terms of this License will
continue to apply to the part which is the covered work", while the GPLv3 conditions apply to the combination as
a whole. In practice:

* Folio's own source is GPL-3.0-or-later. MuPDF's part stays AGPL-3.0-or-later. The binary as a whole must satisfy both,
  which means: complete corresponding source, same licence for recipients, no further restrictions.
* The AGPL's network clause (section 13) applies to the MuPDF part. Folio is a desktop program with no remote
  interaction, so the clause is not triggered; if Folio ever offered its functions over a network, the full source would
  have to be offered to those users. The upstream source URL is in the About dialog and in `THIRD-PARTY-NOTICES.md`.
* Source offer: every release is built from a tagged commit of this repository; the release page links it. Anyone
  receiving the AppImage can obtain the complete corresponding source from there, including the build scripts
  (`packaging/`), as AGPL-3.0 section 6 and GPL-3.0 section 6 require. MuPDF and jbig2dec themselves are taken unmodified
  from the distribution (source packages `mupdf` and `jbig2dec`, version recorded in `THIRD-PARTY-NOTICES.md`).
* **No dual licensing, no proprietary relicensing.** Because MuPDF is not licensed to us under a commercial licence,
  Folio cannot be relicensed under non-free terms, nor can code that is incompatible with AGPL-3.0 be added.
  Contributions are accepted under GPL-3.0-or-later.

## Qt (LGPL-3.0)

Qt is used unmodified and only through dynamic linking (shared libraries in the AppImage, system libraries in
distribution packages). The LGPL obliges us to let users replace it and to ship its licence text.

### Replacing Qt

An extracted AppImage (`./Folio-*.AppImage --appimage-extract`) puts every Qt library under `squashfs-root/usr/lib`. A
user may replace them with another build of Qt 6.4 (ABI compatible) and run `squashfs-root/AppRun`. Folio's source is
available to relink; since Folio is GPL-3.0-or-later itself, the LGPL's "work that uses the Library" provisions are
met a fortiori. Qt's own source is available from <https://download.qt.io/> and the Ubuntu `qt6-base` source package.

## Other components

* FreeType is dual-licensed (FTL or GPL-2.0-or-later); we take the GPL-2.0-or-later option, which the GPLv3 accepts.
* HarfBuzz (MIT), libjpeg-turbo (BSD-3 / IJG / Zlib), OpenJPEG (BSD-2), zlib, Gumbo (Apache-2.0, compatible with
  GPL-3.0 but not GPL-2.0-only, which is another reason Folio is GPL-3), MuJS (ISC), SQLite (public domain) are
  permissive; their notices are kept in `THIRD-PARTY-NOTICES.md` and in the AppImage.
* Fonts (Liberation, handwriting set) are SIL OFL 1.1: they may be bundled and redistributed with software; they are
  not sold on their own and keep their reserved font names.
* The logo and icons in `assets/branding` are CC BY-SA 4.0; the Folio name and logo identify the official project.

## Checklist when adding a dependency

1. Read the upstream licence and the Debian copyright file; the licence must be compatible with GPL-3.0-or-later and
   with AGPL-3.0 (no GPL-2.0-only, no "advertising clause", no field-of-use limits).
2. Add a row to `THIRD-PARTY-NOTICES.md`.
3. If it is bundled in the AppImage, make sure `packaging/build-appimage.sh` copies its licence text.

This document is an engineering summary, not legal advice.

#!/usr/bin/env bash
# Build the Folio AppImage: Release build, `cmake --install` into an AppDir, bundle Qt 6 + plugins + libraries with
# linuxdeploy and linuxdeploy-plugin-qt, then pack with appimagetool.
#
#   packaging/build-appimage.sh                 -> dist/Folio-<version>-x86_64.AppImage
#
# Environment:
#   FOLIO_TOOLS_DIR   where the downloaded tools are cached (default: <repo>/build/tools)
#   FOLIO_BUILD_DIR   CMake build dir for the Release build (default: <repo>/build-release)
#   JOBS              parallel build jobs (default: nproc, max 4)
#   FOLIO_VERSION     override the version (default: from CMakeLists.txt)
# The tools are AppImages themselves; APPIMAGE_EXTRACT_AND_RUN=1 makes them run without FUSE (containers, CI).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TOOLS="${FOLIO_TOOLS_DIR:-$ROOT/build/tools}"
BUILD="${FOLIO_BUILD_DIR:-$ROOT/build-release}"
APPDIR="$ROOT/build/AppDir"
DIST="$ROOT/dist"
ARCH="$(uname -m)"
JOBS="${JOBS:-$(nproc)}"; [ "$JOBS" -gt 4 ] && JOBS=4
VERSION="${FOLIO_VERSION:-$(sed -n 's/^project(Folio VERSION \([0-9][0-9.]*\).*/\1/p' "$ROOT/CMakeLists.txt")}"
[ -n "$VERSION" ] || { echo "cannot determine the version" >&2; exit 1; }
OUT="$DIST/Folio-$VERSION-$ARCH.AppImage"

export APPIMAGE_EXTRACT_AND_RUN=1      # no FUSE needed to run the helper tools
export NO_STRIP=1                      # linuxdeploy's bundled strip chokes on RELR sections of current distros
export ARCH
mkdir -p "$TOOLS" "$DIST"

fetch() { # name url
    local f="$TOOLS/$1"
    if [ ! -x "$f" ]; then
        echo "== downloading $1"
        curl -fsSL --retry 3 -o "$f.part" "$2" && mv "$f.part" "$f" && chmod +x "$f"
    fi
}
GH=https://github.com
fetch "linuxdeploy-$ARCH.AppImage" "$GH/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-$ARCH.AppImage"
fetch "linuxdeploy-plugin-qt-$ARCH.AppImage" "$GH/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-$ARCH.AppImage"
fetch "appimagetool-$ARCH.AppImage" "$GH/AppImage/appimagetool/releases/download/continuous/appimagetool-$ARCH.AppImage"
# linuxdeploy finds its plugins by the name `linuxdeploy-plugin-<name>` on PATH
ln -sf "$TOOLS/linuxdeploy-plugin-qt-$ARCH.AppImage" "$TOOLS/linuxdeploy-plugin-qt"
export PATH="$TOOLS:$PATH"

echo "== Release build ($BUILD)"
cmake -G Ninja -S "$ROOT" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
ninja -C "$BUILD" -j"$JOBS" folio

echo "== install into $APPDIR"
rm -rf "$APPDIR"
DESTDIR="$APPDIR" cmake --install "$BUILD" --strip

echo "== bundle Qt and libraries"
QMAKE_BIN="$(command -v qmake6 || command -v qmake)"
export QMAKE="$QMAKE_BIN"
export EXTRA_QT_PLUGINS="svg;sqldrivers;iconengines;imageformats;platforms;wayland-shell-integration;wayland-graphics-integration-client;wayland-decoration-client;platformthemes;xcbglintegrations;tls"
export EXTRA_PLATFORM_PLUGINS="libqoffscreen.so;libqwayland-generic.so;libqwayland-egl.so"
export LINUXDEPLOY_OUTPUT_VERSION="$VERSION"
# Qt Quick: let the Qt plugin tool scan our QML for imports so it bundles the matching qml/ modules
export QML_SOURCES_PATHS="$ROOT/qml"
export QT_QUICK_CONTROLS_STYLE=Basic
"$TOOLS/linuxdeploy-$ARCH.AppImage" --appdir "$APPDIR" \
    --executable "$APPDIR/usr/bin/folio" \
    --desktop-file "$APPDIR/usr/share/applications/folio.desktop" \
    --icon-file "$ROOT/packaging/icons/hicolor/256x256/apps/folio.png" --icon-filename folio \
    --plugin qt

# Safety net: the QML modules the UI imports must be in the bundle even if the scanner missed one
QMLDIR="$("$QMAKE_BIN" -query QT_INSTALL_QML)"
for m in QtQuick QtQml Qt/labs/qmlmodels Qt/labs/platform; do
    [ -d "$QMLDIR/$m" ] && [ ! -d "$APPDIR/usr/qml/$m" ] && { mkdir -p "$APPDIR/usr/qml/$(dirname "$m")"; cp -aL "$QMLDIR/$m" "$APPDIR/usr/qml/$(dirname "$m")/"; echo "   + qml $m"; }
done

# Qt plugins the Qt plugin tool does not pull in by itself: make sure the ones the smoke test relies on are present
QTPLUG="$("$QMAKE_BIN" -query QT_INSTALL_PLUGINS)"
copy_plugin() { # dir file
    local d="$APPDIR/usr/plugins/$1"
    [ -e "$d/$2" ] && return 0
    [ -e "$QTPLUG/$1/$2" ] || return 0
    mkdir -p "$d" && cp -L "$QTPLUG/$1/$2" "$d/" && echo "   + plugin $1/$2"
}
copy_plugin sqldrivers libqsqlite.so
copy_plugin imageformats libqsvg.so
copy_plugin imageformats libqjpeg.so
copy_plugin iconengines libqsvgicon.so
copy_plugin platforms libqxcb.so
copy_plugin platforms libqoffscreen.so
copy_plugin platforms libqwayland-generic.so
copy_plugin platforms libqwayland-egl.so
# Without the client buffer integration Qt reports "Available client buffer integrations: QList()" and Qt Quick aborts
# while creating its GL surface on Wayland (the Qt plugin tool does not copy this directory by itself).
for f in "$QTPLUG"/wayland-graphics-integration-client/*.so; do [ -e "$f" ] && copy_plugin wayland-graphics-integration-client "$(basename "$f")"; done
# Plugins are dlopen()ed: only their own RUNPATH finds the bundled Qt libraries (the binary's $ORIGIN/../lib does not apply).
# Plugins copied here by hand have none, which made libqt-plugin-wayland-egl.so fail with "libQt6WaylandEglClientHwIntegration.so.6:
# cannot open shared object file" and the app abort on Wayland. Give every bundled plugin the bundle's lib directory.
if command -v patchelf >/dev/null; then
    find "$APPDIR/usr/plugins" -name '*.so' | while read -r so; do
        rel="$(realpath --relative-to="$(dirname "$so")" "$APPDIR/usr/lib")"
        patchelf --set-rpath "\$ORIGIN/$rel" "$so" 2>/dev/null || true
    done
fi
# plugins copied late still need their library dependencies resolved
"$TOOLS/linuxdeploy-$ARCH.AppImage" --appdir "$APPDIR" $(find "$APPDIR/usr/plugins" -name '*.so' -newer "$APPDIR/usr/bin/folio" -printf '--library %p ' 2>/dev/null) >/dev/null 2>&1 || true

# The GLib family must come from the host, never from the bundle (card 321). linuxdeploy copies libglib/libgobject/libgio and the
# libproxy plugin stack from the build machine; on a distribution with a newer GLib two copies end up in one process
# (Qt's own libglib from the bundle, the host's one pulled in by the Wayland/GTK platform libraries) and the first network request
# crashes inside QNetworkAccessManager -> libproxy -> g_vfs_get_default (SIGSEGV in a worker thread, seen on Fedora 45).
# Qt then loads the host's libproxy and GLib, which every desktop that runs Qt apps already has.
echo "== GLib family comes from the host"
for f in libglib-2.0 libgobject-2.0 libgio-2.0 libgmodule-2.0 libgthread-2.0 libproxy libpxbackend-1.0; do
    for hit in "$APPDIR"/usr/lib/"$f".so* "$APPDIR"/usr/lib/"$f"; do [ -e "$hit" ] && { echo "   - $(basename "$hit")"; rm -rf "$hit"; }; done
done

# OCR language data (FR-OCR-02): English and Italian travel with the AppImage (Apache-2.0); other languages are added by the user
# to ~/.local/share/Folio/tessdata (see docs/OCR.md). Taken from the distribution's tesseract-ocr-<lang> packages, else downloaded.
echo "== OCR language data"
TESSOUT="$APPDIR/usr/share/tessdata"; mkdir -p "$TESSOUT"
for lang in eng ita osd; do
    src="$(ls /usr/share/tesseract-ocr/*/tessdata/$lang.traineddata /usr/share/tessdata/$lang.traineddata 2>/dev/null | head -1 || true)"
    if [ -n "$src" ]; then cp "$src" "$TESSOUT/"
    else curl -fsSL --retry 3 -o "$TESSOUT/$lang.traineddata" "https://raw.githubusercontent.com/tesseract-ocr/tessdata_fast/main/$lang.traineddata" || echo "   WARNING: no $lang data"; fi
done
ls -1 "$TESSOUT" | sed 's/^/   /'
if ldd "$APPDIR/usr/bin/folio" | grep -q tesseract; then
    [ -s "$TESSOUT/eng.traineddata" ] || { echo "ERROR: OCR is linked but eng.traineddata is missing from the bundle" >&2; exit 1; }
else
    echo "   WARNING: this build has no Tesseract (install libtesseract-dev libleptonica-dev): OCR will be unavailable"
fi

# OpenSSL 3 (Apache-2.0) signs and checks PDF signatures. Its "legacy" provider reads old PKCS#12 files (3DES, RC2, SHA-1) and is
# dlopen()ed from <appdir>/lib/ossl-modules (see core/pades.cpp); it needs the bundled libcrypto, so it gets a RUNPATH like any plugin.
echo "== OpenSSL legacy provider"
OSSLMOD="$(ls -d /usr/lib/*/ossl-modules /usr/lib64/ossl-modules /usr/lib/ossl-modules 2>/dev/null | head -1 || true)"
if [ -n "$OSSLMOD" ] && [ -e "$OSSLMOD/legacy.so" ]; then
    mkdir -p "$APPDIR/usr/lib/ossl-modules"
    cp "$OSSLMOD/legacy.so" "$APPDIR/usr/lib/ossl-modules/"
    command -v patchelf >/dev/null && patchelf --set-rpath '$ORIGIN/..' "$APPDIR/usr/lib/ossl-modules/legacy.so" || true
else
    echo "   WARNING: OpenSSL legacy provider not found: old-style .p12 certificate files will not open"
fi
ls "$APPDIR"/usr/lib/libcrypto.so.3 >/dev/null 2>&1 || { echo "ERROR: libcrypto is not bundled" >&2; exit 1; }

# Licence texts of every bundled library (LGPL/AGPL/BSD notices must travel with the binaries)
# every bundled plugin must resolve its Qt/Wayland libraries from the bundle alone (no LD_LIBRARY_PATH, as on a user's machine)
bad=""
for so in "$APPDIR"/usr/plugins/wayland-*/*.so "$APPDIR"/usr/plugins/platforms/*.so; do
    [ -e "$so" ] || continue
    miss="$(env -u LD_LIBRARY_PATH ldd "$so" 2>/dev/null | grep 'not found' | grep -E 'libQt6|libwayland|libxcb' || true)"
    [ -n "$miss" ] && bad="$bad\n$(basename "$so"): $miss"
done
[ -z "$bad" ] || { echo -e "ERROR: bundled plugins cannot find their libraries:$bad" >&2; exit 1; }

# the bundle must carry the Wayland GL buffer integration: fail the build instead of shipping an AppImage that aborts on Wayland
ls "$APPDIR"/usr/plugins/wayland-graphics-integration-client/*.so >/dev/null 2>&1 \
    || { echo "ERROR: wayland-graphics-integration-client plugins are missing from the AppDir (install qt6-wayland)" >&2; exit 1; }

echo "== third-party licence texts"
DOCDIR="$APPDIR/usr/share/doc/folio/third-party"
mkdir -p "$DOCDIR"
if command -v dpkg >/dev/null; then
    {
        find "$APPDIR/usr/lib" -maxdepth 2 -name '*.so*' -type f -printf '%f\n' 2>/dev/null | while read -r so; do
            for dir in /usr/lib/x86_64-linux-gnu /lib/x86_64-linux-gnu /usr/lib; do
                if [ -e "$dir/$so" ]; then dpkg -S "$(readlink -f "$dir/$so")" 2>/dev/null | head -1 | cut -d: -f1 || true; break; fi
            done
        done
        echo libmupdf-dev; echo libmujs3; echo libgumbo2; echo libjbig2dec0
    } | sort -u | while read -r pkg; do
        src="/usr/share/doc/$pkg/copyright"
        if [ -f "$src" ]; then cp "$src" "$DOCDIR/$pkg.copyright"; fi
    done
fi
cp "$ROOT/LICENSE" "$ROOT/THIRD-PARTY-NOTICES.md" "$ROOT/docs/LICENSING.md" "$APPDIR/usr/share/doc/folio/" 2>/dev/null || true
echo "   $(ls "$DOCDIR" | wc -l) copyright files"

echo "== pack $OUT"
rm -f "$OUT"
ARCH="$ARCH" "$TOOLS/appimagetool-$ARCH.AppImage" --no-appstream "$APPDIR" "$OUT"
chmod +x "$OUT"
( cd "$DIST" && sha256sum "$(basename "$OUT")" > "$(basename "$OUT").sha256" )
echo "== done: $OUT ($(du -h "$OUT" | cut -f1))"

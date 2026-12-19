# Building Folio

Ubuntu/Debian packages:

    sudo apt install build-essential cmake ninja-build qt6-base-dev qt6-svg-dev qt6-image-formats-plugins qt6-tools-dev libmupdf-dev qt6-declarative-dev qml6-module-qtquick qml6-module-qtquick-controls qml6-module-qtquick-layouts qml6-module-qtquick-window qml6-module-qtquick-templates qml6-module-qtquick-dialogs qml6-module-qt-labs-qmlmodels qml6-module-qt-labs-platform qml6-module-qtqml-models qml6-module-qtqml-workerscript qml6-module-qttest \
         libfreetype-dev libharfbuzz-dev libjpeg-dev libopenjp2-7-dev libjbig2dec0-dev libgumbo-dev libmujs-dev libssl-dev openssl poppler-utils \
         libgl1-mesa-dev libxkbcommon-dev libqt6sql6-sqlite qt6-wayland
    # test oracles
    sudo apt install qpdf poppler-utils mupdf-tools xvfb
    # AppImage (packaging/build-appimage.sh downloads linuxdeploy, its Qt plugin and appimagetool from GitHub)
    sudo apt install curl file patchelf desktop-file-utils libxcb-cursor0

Build and test:

    cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
    ninja -C build
    ctest --test-dir build --output-on-failure      # offscreen, no display needed
    xvfb-run -a build/folio some.pdf                # or just run build/folio

OCR needs `libtesseract-dev libleptonica-dev` (and `tesseract-ocr-eng tesseract-ocr-ita` for the data the AppImage bundles); see [OCR.md](OCR.md).

## Install from a build

    cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
    ninja -C build && DESTDIR=/tmp/pkg cmake --install build        # or: cmake --install build --prefix ~/.local

This installs `bin/folio`, `share/applications/folio.desktop` (opens `application/pdf`, `Exec=folio %F`),
`share/metainfo/io.github.dbuffoni.Folio.metainfo.xml`, the hicolor icons and the licence texts.
Opening a PDF while Folio runs hands it to the running window (single instance; `--new-instance` opts out).

## AppImage

    packaging/build-appimage.sh          # -> dist/Folio-<version>-x86_64.AppImage and .sha256
    packaging/smoke.sh                   # launches it under xvfb-run

The script builds Release in `build-release/`, installs into `build/AppDir`, and bundles Qt 6, its plugins (xcb,
wayland, offscreen, imageformats, svg icon engine, QSQLITE) and all non-system libraries with linuxdeploy and
linuxdeploy-plugin-qt, downloaded to `build/tools/` on first use (override with `FOLIO_TOOLS_DIR`). The copyright
file of every bundled library goes to `usr/share/doc/folio/third-party/` inside the image. The build host decides the
glibc baseline: build on the oldest distribution you want to support (CI uses Ubuntu 24.04).

`smoke.sh` runs the hidden `folio --selftest <pdf>` mode (opens the file, renders page 1, saves and reopens a copy,
checks the SVG/image/SQLite plugins and paints the main window; prints `SELFTEST OK`), then starts the GUI and checks
that a second launch forwards its file to the first. Without FUSE (containers, most CI) both scripts use
`APPIMAGE_EXTRACT_AND_RUN` / `--appimage-extract-and-run` automatically. Run the image yourself the same way:

    ./dist/Folio-*.AppImage --appimage-extract-and-run some.pdf

## Quality tests

`tests/gui/test_quality_layout.cpp` (screenshots at 800x600 / 1024x700 / 1360x860 / 1920x1080 into
`$FOLIO_SHOTS_DIR`, toolbar overflow, keyboard focus, command text/tooltips/shortcut conflicts, button names) and
`tests/gui/test_quality_perf.cpp` (600-page document: first paint, scroll/zoom/jump latency, RSS) run with the rest of
`ctest`. On a slow or heavily shared machine scale the latency budgets with `FOLIO_PERF_SCALE=2`.

## Release

1. Bump `project(Folio VERSION x.y.z)` in CMakeLists.txt and add the metainfo release entry; merge to `main` with CI green.
2. GitHub, Actions, **Release**, *Run workflow* on `main`, with the version number `X.Y.Z` (no `v`). Nobody creates the tag
   or the release by hand.
3. The workflow refuses to run unless the number is `X.Y.Z`, it is the version in CMakeLists.txt, it runs on `main` and
   the tag `vX.Y.Z` is not already released. It builds the AppImage, runs the smoke test, verifies the sha256, creates the
   tag `vX.Y.Z` on the built commit and prepares a **draft** release titled `vX.Y.Z` with the AppImage and its sha256
   and no description.
4. Write the description (release notes) and publish the draft.
5. If the run fails after the tag was created, run it again with the same number: the tag is reused, the draft is
   replaced, and there is never a second release for the same tag. To abandon a version, delete the draft and the tag.
6. `ci.yml` builds, tests and smoke-tests the AppImage on every push, without releasing.

Certificate signatures use OpenSSL 3 (`libssl-dev`); the tests also call the `openssl` command, `qpdf` and `pdfsig` (poppler-utils) as independent checkers. The keyring test runs only with a Secret Service, e.g. `FOLIO_TEST_KEYRING=1 dbus-run-session -- build/test_secrets` after unlocking GNOME Keyring.

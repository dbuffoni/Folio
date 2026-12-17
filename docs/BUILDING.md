# Building Folio

Ubuntu/Debian packages:

    sudo apt install build-essential cmake ninja-build qt6-base-dev qt6-svg-dev qt6-tools-dev libmupdf-dev \
         libfreetype-dev libharfbuzz-dev libjpeg-dev libopenjp2-7-dev libjbig2dec0-dev libgumbo-dev libmujs-dev \
         libgl1-mesa-dev libxkbcommon-dev
    # test oracles
    sudo apt install qpdf poppler-utils mupdf-tools xvfb

Build and test:

    cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
    ninja -C build
    ctest --test-dir build --output-on-failure      # offscreen, no display needed
    xvfb-run -a build/folio some.pdf                # or just run build/folio

MuPDF is AGPL-3.0; Qt 6 is LGPL-3.0; Folio itself is GPL-3.0-or-later (AGPL-3.0 code may be combined with GPL-3.0
code; the combined work is distributed under the AGPL's terms for MuPDF's part). See THIRD-PARTY-NOTICES.md.

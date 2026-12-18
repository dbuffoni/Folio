# Folio

Open-source everyday PDF editor (GPL-3.0-or-later), native Linux desktop: **C++20, Qt 6 Quick (QML UI), MuPDF, SQLite**.
The earlier web/Tauri implementation lives on branch `backup/web-0.1.12` (reference for behaviour only).
Qt Widgets UI backup: branch `backup/qt-widgets-0.2.1`; QML guide: [docs/QML-UI.md](docs/QML-UI.md).
Requirements: [SPEC.md](SPEC.md) (§6 functional requirements, §7 GUI). Architecture and rules: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Commands

| Command | Purpose |
|---|---|
| `cmake -G Ninja -B build && ninja -C build` | build (`build/folio`) |
| `ctest --test-dir build --output-on-failure` | all tests (Qt Test; GUI tests run offscreen) |
| `xvfb-run -a build/folio file.pdf` | run the app headless |

## Working agreement
- Read docs/ARCHITECTURE.md before touching code. Coordinates are page space; every change goes through `PdfDoc::edit`.
- `src/core` never includes QtWidgets. Features live in `src/features/` and register with `FOLIO_FEATURE`.
- Test first where practical; tag tests with requirement ids (FR-xxx). No binary fixtures: build PDFs with `tests/support/testpdf.h`.
- Responsiveness is the product goal: never block the GUI thread; add a latency assertion for new interactions.
- Verify written PDFs with independent oracles (`qpdf --check`, `mutool`, `pdftotext`, `pdftoppm`).
- Native look: system palette/style, `tr()` for every string, keyboard path for every action, Lucide icons via `icons::get`.
- No new dependency without a licence check (record in THIRD-PARTY-NOTICES.md).

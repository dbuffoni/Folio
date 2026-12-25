# Folio architecture (Qt6 / MuPDF)

Folio is a native Linux desktop application: **C++20, Qt 6 Quick (QML UI), MuPDF**, SQLite (QtSql) for signatures/profiles.

> **UI layer (0.3.0):** the UI is Qt Quick/QML (`qml/`, module `Folio.Ui`), driven by C++ models (`ActionList`, `DocumentPage`, `DocView` = painted item). The older sections below that mention `QWidget`, `QMenu` or `QSS` describe the Widgets UI kept on `backup/qt-widgets-0.2.1`; see [QML-UI.md](QML-UI.md) for the current porting guide and registration APIs.
The web/Tauri implementation (0.1.x) is preserved on branch `backup/web-0.1.12`; its TypeScript services are the
reference for *behaviour* (`git show backup/web-0.1.12:packages/services/src/<file>.ts`), SPEC.md for *requirements*.

## Layers

```
src/core/      libfolio_core   MuPDF wrapper + document services. No widgets. Unit-tested with Qt Test.
src/ui/        shell           MainWindow, DocumentPage, DocView (async tiles), overlays, icons, settings, perf meter.
src/features/  features        One file (or folder) per feature, self-registering through FOLIO_FEATURE(Class).
tests/unit     Qt Test, no GUI (QTEST_GUILESS_MAIN)           tests/gui   Qt Test with real widgets, QT_QPA_PLATFORM=offscreen
tests/support  PDF builders (testpdf.h) – fixtures are generated, never committed as binaries
```
`src/core` must not include any `QtWidgets` header. Feature code talks to the shell only through the public headers
(`ui/mainwindow.h`, `ui/documentpage.h`, `ui/docview.h`, `ui/feature.h`).

## Coordinates
Everything the UI sees is **page space**: points (1/72"), origin top-left, y down, page rotation already applied
(MuPDF's fz_page space). `PdfDoc::pageToPdf(i)/pdfToPage(i)` convert to/from PDF user space; use them whenever you
write a content stream, a `/Rect`, `/QuadPoints`, `/CropBox`... through the `pdf_*` API.

## Document model and undo
`PdfDoc` owns the `pdf_document`. **All mutations go through `PdfDoc::edit(label, fn, pagesTouched)`**:
it snapshots the file before `fn`, restores it if `fn` throws, pushes one undo step and emits `changed(pages)`
(empty list = structure changed). Undo/redo reopen the snapshot (MuPDF's own journal is unreliable for page-tree
changes, verified). Never keep `fz_page*`, `pdf_obj*` or `pdf_annot*` across an `edit()`/undo; re-fetch by index.
Use `guard(ctx, [&]{ ... })` around MuPDF calls: it turns MuPDF errors into `PdfError`.
Threading: `render()`, `pageSize()`, `thumbnail()` are safe from any thread (display lists; per-thread cloned
contexts). Everything else runs on the GUI thread. Long jobs (compress, OCR, export, merge) run in `QtConcurrent`
workers on their own `PdfDoc` copies/bytes and report progress with a cancel flag; the UI never blocks.

## Rendering and responsiveness
`DocView` paints from a tile cache (512 px tiles, `QThreadPool`), with a low-res page preview as placeholder, a
prefetch band, quantised scales while zooming and an exact re-render once zoom settles. Paint never waits for MuPDF.
`perf::LatencyMeter` records input-to-paint latency (`scroll`, `zoom`, `mouse`, `key`); GUI tests assert p95 budgets
(`tests/gui/test_shell.cpp::scrollLatency`). **Any new interaction must call `perf::LatencyMeter::instance().begin("<kind>")`
at the input handler** and keep handlers under ~8 ms: no MuPDF text extraction, file IO or SQLite on the paint path.

## Extension points
* `Feature::install(MainWindow&)` – menus (`menu("file"|"edit"|"view"|"tools"|"help")`), toolbars (`toolbar(Mode)`),
  commands (`addCommand(id, text, icon, shortcut, menu, needsDoc)` — every command appears in the command palette),
  home tiles (`addHomeTile`).
* `Feature::documentOpened(DocumentPage&)` – sidebar tabs (`addSidebarTab`), inspector panes (`addInspector`),
  overlays/tools on `view()`, a per-mode canvas (`addModeCanvas(Mode, QWidget*)`, e.g. the Organise grid),
  per-document controllers (`setData`).
* `Overlay` (ui/docview.h): paint and receive mouse/key input in page space. A *tool* is an overlay set with
  `DocView::setTool()`; it receives events first. `TextSelection` (ui/textselect.h) is installed on every document
  (`doc page->data<TextSelection>("text-selection")`).
* Icons: Lucide SVGs in `resources/icons` (add a file, re-run cmake; `icons::get("name")`). Colours follow the palette.

## UI rules
One look on every desktop: Fusion metrics plus Folio's own palette (`ui/theme.cpp`), light or dark. "System" follows the
platform's light/dark preference; `FOLIO_THEME=light|dark` overrides it (screenshots, tests). The application style sheet
is **generated from the active palette** (no colour literals in widgets): never call `setStyleSheet` with colours, use
`palette(...)` roles or the objectNames styled in `theme.cpp`. Layout: document tabs, then the mode bar (View / Organise /
Annotate / Fill & Sign / Edit document / Edit form, undo/redo, the one filled **Save** button), then the contextual toolbar, then canvas with
the sidebar rail on the left and the inspector on the right, and a slim status bar (page, zoom).
Toolbar buttons show **text labels**; when a bar is too narrow labels disappear one by one, least important first
(`QAction` property `labelPriority`, default 5; `iconOnly=true` never shows one). Toolbar label = `QAction::iconText`
(short form), menu text stays the full sentence. Every user-visible string is `tr()`; English only for now. Every action
has a keyboard path and a tooltip with the shortcut. Dialogs use `QDialogButtonBox`. Destructive actions are undoable or confirmed.
Icons: Lucide, stroke 1.75, painted in the text colour by `icons::get`.

## Tests (what "done" means for a feature)
1. Unit tests in `tests/unit/test_<area>.cpp` for the core logic (QTEST_GUILESS_MAIN), tag test names with requirement
   ids from SPEC.md in the function name or a comment (`FR-ORG-04`).
2. A GUI test in `tests/gui/test_<area>.cpp` driving the real `MainWindow` offscreen with QTest mouse/key events:
   user flow, undo, save + reopen. Verify saved PDFs with oracles where useful (`qpdf --check`, `mutool`, `pdftotext`).
3. Latency: any new per-event path gets a p95 assertion.
4. Screenshots at 800x600 / 1024x700 / 1360x860 / 1920x1080, light and dark, via `QWidget::grab()` for the main screens of the feature
   (`FOLIO_THEME=dark FOLIO_SHOTS_DIR=/tmp/shots build/test_quality_layout screensAtAllSizes`).

## Build
See docs/BUILDING.md. `cmake -G Ninja -B build && ninja -C build && ctest --test-dir build --output-on-failure`.

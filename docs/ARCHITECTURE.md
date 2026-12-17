# Folio architecture (Qt6 / MuPDF)

Folio is a native Linux desktop application: **C++20, Qt 6 Widgets, MuPDF**, SQLite (QtSql) for signatures/profiles.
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
Native widgets and the system style/palette: no stylesheets that hard-code colours, no custom title bar. Light/dark
come from the platform. Every user-visible string is `tr()`; English only for now. Every action has a keyboard path and
a tooltip with the shortcut. Dialogs use `QDialogButtonBox`. Destructive actions are undoable or confirmed.

## Tests (what "done" means for a feature)
1. Unit tests in `tests/unit/test_<area>.cpp` for the core logic (QTEST_GUILESS_MAIN), tag test names with requirement
   ids from SPEC.md in the function name or a comment (`FR-ORG-04`).
2. A GUI test in `tests/gui/test_<area>.cpp` driving the real `MainWindow` offscreen with QTest mouse/key events:
   user flow, undo, save + reopen. Verify saved PDFs with oracles where useful (`qpdf --check`, `mutool`, `pdftotext`).
3. Latency: any new per-event path gets a p95 assertion.
4. Screenshots at 800x600 / 1024x700 / 1360x860 / 1920x1080 via `QWidget::grab()` for the main screens of the feature.

## Build
See docs/BUILDING.md. `cmake -G Ninja -B build && ninja -C build && ctest --test-dir build --output-on-failure`.

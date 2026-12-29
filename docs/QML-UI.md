# Folio UI: Qt Quick (QML) porting guide

The UI is **Qt Quick** (QML, Qt 6.4.2 on Ubuntu 24.04 — no Qt ≥ 6.5 APIs) over the unchanged C++ core (`src/core`). The
Widgets implementation is preserved on branch `backup/qt-widgets-0.2.1` (and still in the tree until each area is ported).
`QApplication` is kept (QFileDialog, QPrintDialog and the clipboard are Widgets-based), but **no QWidget may appear in the main
window or in feature UI**: everything visible is QML.

## Layers
```
qml/                 module Folio.Ui — every qml/**/*.qml is a type named after its file (Theme.qml is the singleton).
src/ui/              shell: MainWindow (QObject, owns the engine; `shell` in QML), DocumentPage (QObject), DocView (QQuickPaintedItem),
                     ActionList (menus/toolbars), IconProvider (image://icon/<lucide>?color=), ThemeState, dialogs/toasts.
src/features/        features: C++ controllers + registration (FOLIO_FEATURE). Each area's QML lives in qml/<area>/.
cmake/features.cmake the list of compiled feature files, one section per area (add files as you port them).
```
Look: `qml/Theme.qml` tokens (light/dark, Folio blue accent `#2563eb` / `#6b9bff`), Lucide icons via `Icon { name: "eye" }`.
Use the shared controls (`FButton FTextField FCheckBox FRadioButton FSwitch FComboBox FSpinBox FSlider FSection FField FPanel FEmpty
FDialog`) — never raw `Button`/`TextField` (default Qt style) — so every panel looks the same. Never hard-code colours: `Theme.*`.
Spacing `Theme.s1..s6` (4/8/12/16/24/32), radius `Theme.radius`, text `Theme.fontSize` (13), small 12, large 15.
`on…` is reserved: don't name properties `onSomething`. A QML file cannot instantiate itself (use a Loader).

## C++ API for features (same names as the Widgets port wherever possible)
* `Feature::install(MainWindow&)` / `documentOpened(DocumentPage&)` / `documentClosing` — unchanged.
* **Commands**: `w.addCommand(id, text, lucideIcon, QKeySequence, ActionList* menu, needsDoc)` returns a `QAction*` (connect `triggered`/`toggled`
  as before). Shortcuts are window-wide and run through QML `Shortcut` (no single-letter shortcuts that collide with typing are needed;
  text fields win automatically). Every command appears in the command palette (Ctrl+K).
* **Menus/toolbars**: `ActionList* w.menu("file"|"edit"|"view"|"tools"|"help")`, `w.toolbar(Mode::X)`, `w.modeBar()` (right side of the
  mode bar). `ActionList::addAction(QAction*)`, `addSeparator()`, `addMenu(title, icon)` (submenu in menus, **dropdown button** in toolbars),
  `addCustom(id, qmlUrl, controller)` for an inline QML widget (zoom box, colour swatch...), `aboutToShow` signal to fill lazily.
  QAction properties: `iconName` (set by addCommand), `labelPriority` (int, lower loses its text label first when the bar is narrow),
  `iconOnly`, `primary`, `tooltip`. Toolbar text = `QAction::iconText` if set, else the text without `&`, `…`, `(note)`.
  Toolbars collapse labels, then overflow into a "More" menu automatically (qml/ActionBar.qml).
* **Panels**: `page.addSidebarTab(id, title, lucideIcon, qmlUrl("area/Panel"), controllerQObject)`, `page.addInspector(id, title, url, ctrl)` +
  `showInspector(id)`/`hideInspector()`, `page.addModeCanvas(Mode, url, ctrl)` (replaces the canvas, e.g. the Organise grid),
  `page.addCanvasItem(id, url, ctrl, modes)` (QML floated over the canvas: inline editors, handles, popovers; gets `view`, `page`, `controller`).
  A panel's root item declares `property var controller` and `property var page`; both are set after loading. Root should be an `FPanel`
  or an Item filling its parent. Controllers are QObjects with Q_PROPERTYs/Q_INVOKABLEs and `QAbstractListModel`s; keep logic in C++
  (testable), QML only presents. `qmlUrl("area/Name")` → `qrc:/qt/qml/Folio/Ui/area/Name.qml`.
* **Canvas**: `DocView` is now a QQuickItem (`QQuickPaintedItem`) with the same page-space API (`toViewport`, `hitTest(QPointF)`, `goToPage`,
  `ensureVisible`, `Overlay` tools painting with QPainter in page space, mouse/key events). Differences: no `viewport()`/scroll bars
  (`scrollX/scrollY`, `contentWidth/Height`); `Overlay::contextMenu(DocView&, hit, QPointF viewportPos)` builds an `ActionList` and calls
  `v.showContextMenu(list, pos)` (QML pops it up); coordinates are `QPointF`; cursor via `v.setCursorShape()`.
* **Dialogs** (all QML, modal, nested event loop so the caller keeps straight-line code):
  `w.execDialog("area/MyDialog", {props...}, controller)` → `QVariantMap` (`accepted`, plus whatever the dialog's `result` holds).
  A dialog is `FDialog { title; acceptText; result: ({...}); content }` — its properties are filled from the props map; `controller` too.
  Helpers: `w.message(title,text,buttons,default,icon,details)`, `w.confirm`, `w.inputText`, `w.error`, `w.openFileName(s)`, `w.saveFileName`,
  `w.directoryName` (QFileDialog underneath), `w.beginProgress(title,text,cancellable)` → `ProgressTask*` (setValue/setText/cancelled) +
  `w.endProgress(t)` for long jobs (run the job in QtConcurrent; never block the GUI thread), `w.toast(text, undoFn)`.
  Tests answer dialogs with `MainWindow::setDialogHook(fn(name, props, result&) -> bool)` and `setFileHook(...)`; always use these seams
  instead of timers poking at windows.
* Notes: `MainWindow` is not a QWidget — pass `nullptr` as parent to remaining QDialog code; avoid QDialog/QMessageBox/QMenu entirely.

## How to port a widget feature (recipe)
1. Keep the logic classes (controllers, models, overlays/tools, core calls). Strip QWidget parents; turn widget state into Q_PROPERTYs.
2. Replace `QMenu`/`QToolBar` with `ActionList`; `QToolButton` with menu → `addMenu`; `addWidget(...)` → `addCustom` or actions.
3. Replace each QWidget panel/dialog with a QML file in `qml/<area>/` + a controller. Use `FPanel`/`FDialog`/`FSection`/`FField`.
4. Add the C++ file(s) to your section in `cmake/features.cmake` (CMake globs `qml/**` automatically; re-run `cmake -B build`).
5. Port the matching `tests/gui/test_<area>*.cpp` to drive `MainWindow` + QML (see below) and add it to `FOLIO_GUI_TESTS`; add
   `tests/qml/tst_<area>.qml` for QML-only behaviour (components receive a fake controller object). Delete the old Widgets files you replaced.

## Tests
* Qt Test GUI tests: `tests/support/uishots.h` has `uishots::shoot` (grab the window), `uitest::find(w, objectName)`, `uitest::click`.
  Give every interactive QML item an `objectName`. Click with `QTest::mouseClick(w.window(), ...)`, keys with `QTest::keyClick(w.window(), ...)`,
  or trigger commands (`w.action("id")->trigger()`), and assert on document state and saved-PDF oracles (`qpdf --check`, `mutool`, `pdftotext`).
  Run with `QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software` (CTest sets both).
* Qt Quick Test: `tests/qml/tst_*.qml`, `import Folio.Ui`, `TestCase { }`; run `build/test_qml -input tests/qml` (one binary).
* Latency: new interactions keep the `perf::LatencyMeter` assertions.
* **Visual verification is mandatory**: add the area's screens to a screenshot test (`FOLIO_SHOTS_DIR=/tmp/x build/test_<area>`), at
  800x600, 1024x700, 1360x860, 1920x1080, light and dark (`ThemeState::instance().setDark(bool)`), then LOOK at the PNGs with the Read tool
  and fix whatever is cramped, clipped, misaligned, low-contrast or ugly. Iterate until you would be happy to ship it.

## Build hints (4 cores shared by several agents)
```
export CCACHE_BASEDIR=/home/user CCACHE_NOHASHDIR=1
cmake -G Ninja -B build -DCMAKE_CXX_COMPILER_LAUNCHER=ccache && ninja -C build -j3 <target>   # build only the targets you need
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software FOLIO_DATA_DIR=/tmp/<you>-data xvfb-run -a build/folio /tmp/x.pdf   # run the app
```
Sample PDFs: `tests/support/testpdf.h` (`testpdf::simple(pages, lines)`), or `python3 /tmp/work/mkpdf.py out.pdf N`.

## Detect fields and Auto-fill (0.3.6)
Both panels follow "local first, AI only on permission". `fill::aiReasonForAreas` / `aiReasonForValues` (core/fill_detect) are the one decision; the reason text goes to
`FillSmartPreflight` (`reason`). `AuthorTool::detect()` shows the local proposals, then asks on the next event-loop turn (`findWithAi`); `AutofillCtl::scan()` runs when
`FillAutofillPanel` gets its controller and only sets `aiNotice`; the dialog opens from the notice button (`smartScan`). `AuthorTool::sizedProposal` is the single geometry
for the Field size preview and the created fields. Delete field is only in the panel (`author.delete` stays a palette command).

## 0.3.7: Cover and type, Detect fields, colours
Edit form has no Detect fields button on the toolbar (the panel section, `author.detect`, the D key and the Fill & Sign banner remain). `AuthorTool::Op::Snap` is the
*Cover and type* tool (`author.snap`): `snapAt` (hover and click share it) uses `fill::boxAt` on a per-page cache that is filled on the next event-loop turn, never in a
mouse handler; `snapClick` creates one text field (`fill::createFields`, one undo step) or selects whatever already holds the spot. There is no orange or yellow in the
UI: the `Theme.warning` token is gone; use `FNote` (neutral text plus an icon) for notes that need attention and `Theme.danger` for real problems.

## Modes (0.3.5)
Six modes: View, Organise, Annotate, Fill & Sign, Edit document, Edit form (`Mode` in `ui/documentpage.h`, Alt+1..6). Add a mode in `kModes`
(`ui/mainwindow.cpp`), `kModeKeys` and the shortcut table in `features/shell_view.cpp`; `qml/TopBar.qml` is driven by `shell.modeCount`, and
below 900 px the modes collapse into one menu button. Field authoring (`AuthorTool`, `FormOverlay::authoring`) exists exactly while the mode is Edit form
(`FillController::syncMode`); the Fill & Sign pointer is the Annotate select tool restricted to placed items (`AnnotTool::setPlacedOnly`), and
Add text / Check mark / Cross mark release after one placement unless Shift is held (`CoverTool::placed`).


## Release 0.3.8: pipeline, banner, Cover and type
* `src/features/fill_pipeline.{h,cpp}`: `AreaCache` (one per document, per page and generation; use `cached()`/`warm()` in mouse and paint handlers, `get()` elsewhere), `fieldSpec()` (area to real field), the AI service (`aiAuthorize` = ONE dialog and ONE cost for a list of `AiStep`s, `aiLocate`, `aiReadText`, `AiOffer`), `PipeState`.
* The one banner is `GuideController` (objectName `fill-guide`, `qml/fillsign/FillGuideBanner.qml`) in every mode; the old `fill-banner` and `ocr-banner` are gone. Kinds: `fillable`, `flat`, `scanned`, `ai`, `blocked`, `scan` (other modes).
* Auto-fill: `AutofillCtl::run()` (OCR if needed, detect, match), `scan()` (local detect + match), `runAi(steps)`; the panel never scans by itself.
* Cover and type in Fill & Sign: action `fill.cover.snap`, `AuthorTool::Op::Snap`; in Fill & Sign `snapClick` opens the new field's editor instead of selecting it.

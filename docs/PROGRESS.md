# Progress

Status of the delivery phases of SPEC §16.6. Update this file at the end of each phase gate.

| Phase | State | Evidence |
|---|---|---|
| P0 Foundations | done | workspace, `CLAUDE.md`, `.claude/` skills, agents, commands, hooks; walking-skeleton AppImage |
| P1 Test infrastructure | done | `packages/testkit`: 25 fixture builders, oracle wrappers (qpdf, pdfcpu, poppler, mupdf), matchers, golden tools, fakes |
| P2 Engine core + spikes | done | `packages/engine-pdfium`; conformance suite (56 tests, also through the worker RPC); ADR 0001–0003 |
| P3 Structure services | done | page, document, merge, split, images-to-PDF, export, recovery, history |
| P4 Content services | done | text, render, navigation, annotations, signatures, stamps, forms, text edit, images, whiteout |
| P5 Persistence + intelligence | done | migrations and repositories on two SQLite drivers; OpenAI provider; Smart Fill (corpus accuracy ≥ 85 %, injection fixtures) |
| P6 Application layer | done | `packages/app`; epics E1–E7 as headless scenarios |
| P7 Platform shell | done | web and Tauri adapters, Rust commands with tests, AppImage smoke test; `services-complete` gate passed 2026-10-11 |
| P8 User interface | done | Svelte screens bound to `packages/app`; Playwright on Chromium, Firefox and WebKit (epics E1–E7, screens, axe in both themes, no-network); visual baselines; AppImage ships the real UI |
| P9 Release hardening | done locally | interop, golden and performance suites; i18n lint; licence review and notices; bundle budget; CI and release workflows written; `tools/gate.sh P9` passed 2026-10-12 |
| P10 Incremental releases | in progress | releases built from the Notion plan (SPEC §16.10); 0.1.1 and 0.1.2 delivered; 0.1.3 (quality and protection, 13 cards) delivered; 0.1.4 (6 cards) delivered; 0.1.5 (5 cards) built on `release/0.1.5`, in review |

## Release 0.1.5

Five cards of the Folio Kanban (Notion), built on `release/0.1.5`. The card *Open with* (#171) is not part of it: it was
already implemented and the owner considers it obsolete. Assumptions taken: see the end of this section.

| Card | Requirements | Where |
|---|---|---|
| #168 Backup | FR-APP-04 | `keepBackup` default off and `backupFolder` (`core/settings.ts`); `DocumentService.save` (`?? false`, `backupFailed`); `files.rs` (`Backup`, `backup_path`, `short_path_hash`, a failed backup never fails the save), `scope.rs` (`set_backup_folder`, persisted grant of that one folder), `AppModel.chooseBackupFolder`, General pane |
| #170 Update check | FR-APP-16 | `core/updates.ts` (semver, `newerRelease`), `app/updates.ts` (`checkUpdates`, daily limit), `AppModel.checkForUpdates`, `http.rs` `latest_release` (fixed URL, no argument), `UpdateBanner.svelte`, Privacy pane, ADR 0008 |
| #169 Tutorial | FR-APP-17 | `UiState.tutorial` (replaces the coach marks), `AppModel.endTutorial`/`tutorialToSettings`, `Tutorial.svelte`, Help ▸ Tutorial (`help.tutorial`); Settings already opened on a given pane (`UiState.openSettings`) |
| #172 Needs-a-profile popover | FR-AIF-03 | `SmartFillModel.needProfile`, `NeedProfilePopover.svelte` (anchored, Esc closes and returns focus), `epics.test.ts` |
| #173 Alt+letter tool shortcuts | FR-APP-18 | `keymap.ts` (`code` of the event), `registry.ts`, SPEC Appendix A, Toolbar/Organise hints |

Verification: `pnpm test` 711, `test:conformance` 175, `test:interop` 32, `cargo test` 38, `test:e2e` (chromium, firefox, webkit)
296 passed and 13 skipped as before, `pnpm lint`, `pnpm check` and `pnpm trace` clean. New tests: `core/updates.test.ts`,
`app/updates.test.ts`, `app/tutorial.test.ts`, the backup-folder and shortcut cases in `app/app.test.ts`, Rust unit tests in
`files.rs`, `scope.rs` and `http.rs`, and `apps/web/tests/release-0-1-5.spec.ts`. Screenshots (two themes, four window sizes)
in `docs/screenshots/0.1.5`: tutorial slides, popover, shortcuts list.

### Release 0.1.9, menus, toolbars and one right panel (cards #213 and six more)

Built from `ui-reorg` proposal decisions of 2026-12-13 (Notion Folio Kanban, release 0.1.9). One home per action; the rest are shortcuts.

| Card | Requirements | Where |
|---|---|---|
| Menus: Save of 5 items, Tools block | NFR-11 | `saveMenu` in `toolbar-menus.ts` (Save, Save as, Save a copy, Flattened copy, Print); main menu has a Tools heading over the tasks, digital signature and its check |
| Toolbars of View, Organise, Annotate, Edit | NFR-11, FR-ANN-01, FR-ORG-01 | View: Select, Snapshot, Table, Layout and page colours; Organise: Insert and Extract menus; Annotate: Highlight menu (four markers, Alt+H keeps working), Note, Text box, Shape; Edit: Image menu |
| Fill & Sign toolbar | FR-FRM-01, FR-STM-05 | Sign, Date, Add (Cover & type, check, cross, image, stamps), Finish (flatten, certificate signing and its check); fields are always highlighted |
| Right panel in every mode | NFR-11 | Inspector shows tool options (colours, whiteout, as page content) as an alternative view with Back; below 1100 px it is the drawer opened with F5 or the status bar |
| Fill & Sign panel: document type and steps | FR-FRM-15, FR-AIF-03 | `FillPanel.svelte`: Form, Flat PDF, Scan or XFA is declared; steps OCR, Detect fields (preview in the editor panel), Auto-fill (profile choice and review in `SmartFillPanel`), Sign and finish |
| Field list and Edit fields | FR-FRM-08 | the Fill & Sign panel holds the whole field experience (0.1.10): Add field menu, Detect fields, one list with rename, edit properties and delete per row, candidates with inline rename and a distinct highlight on the page; the toolbar has no field tools |
| Panel usability | FR-FRM-08, FR-FRM-15, FR-AIF-01 | 0.1.11: an "Editing fields" strip (in the panel, or above the page when the panel is closed) with Done; Esc and leaving Fill & Sign end editing; the document type is guessed and confirmed with one click; collapsible panel sections that remember their state, compact field rows; Add field is the primary control; the Auto-fill profile is chosen next to the action and remembered; the narrow drawer closes after a field type is chosen so the page stays free |
| Fill & Sign toolbar and responsiveness | FR-FRM-02, FR-FRM-08, FR-STM-05, FR-STM-06, FR-AIF-12, NFR-02 | 0.1.12: the bar reads Cover & type, Check mark, Cross mark, Image, Date, Sign, Stamp (the last three menus; Stamp holds Manage stamps), Form data (Export, Import, Reset), Finish; "Done editing fields" sits below the field list; fields made from dotted or underscore leaders keep 3 pt clear of the text; one click on a field of the field editor leaves editing and fills it; Tab commits and moves on (also after Cover & type) and the focus is put back if a redraw drops it; one busy indicator for every AI request; the suggestions of a field read the profile once per stay in the field instead of on every key; `tests/perf/latency` (probe, WebKitGTK runner) and `apps/web/tests/responsiveness.spec.ts` keep a latency budget for every mode, menu and field |
| Auto-fill and profiles, Form data | FR-AIF-03 | Auto-fill is the panel step; the review panel offers the profile and "Manage profiles"; Export, Import and Reset form data are in the panel |

Removed: Fill fields, Highlight fields, Auto-fill, Edit form, More and group captions in the Fill & Sign toolbar; Print, zoom and Dark pages in the View toolbar;
Comments, Flatten annotations and colour swatches in the Annotate toolbar; the form banner and, in Fill & Sign, the scan banner; the signature library list
in the panel (saved signatures stay in the Sign menu, each with a small X to delete it). Flatten annotations is in the Finish menu next to Flatten form, and in the command palette.
Placing a signature, a date or a stamp shows its details in the panel (chosen signature, date format with a choice of formats, chosen stamp) as the alternative view with Back. Text (Fill & Sign), Text box (Annotate)
and Add text (Edit) stay three tools with tooltips that say how they differ. Tests: `release-0-1-9.spec.ts`, `toolbar-menus.test.ts`, `screen-matrix.spec.ts`
(all five modes and a flat PDF in Fill & Sign, four sizes, two themes).

### Release 0.1.5, Fill & Sign follow-up (cards #174 to #180)

| Card | Requirements | Where |
|---|---|---|
| #174 Tab does not move between fields | FR-FRM-02 | `Canvas.svelte` hands the keyboard to the document when Fill & Sign is entered on a form, so the first Tab reaches the first field |
| #175 One name for auto-fill | FR-AIF-03 | one label, "Auto-fill", for the toolbar button, the banner, the panel and its title; the tooltip says it also fills signature and date; "Smart Fill" stays only as the Settings section |
| #178 Names for Fill and Edit form | FR-FRM-01, FR-FRM-08 | "Fill fields", "Create or edit fields" and "Done editing fields" (since 0.1.10 the editing starts from the panel: Add field, Detect fields, Edit properties) |
| #179 Toolbar grouped by task | NFR-11 | groups Fill, On flat PDFs, Sign, Finish with captions down to 1180 px, icons only below it (the toolbar still wraps instead of hiding controls) |
| #176 Certificate signing apart | FR-SIG-01, FR-SIG-04 | Sign menu holds image signatures only; "Digital signature" menu in Finish (also in the command palette and File) |
| #177 One place for the date | FR-STM-05 | Date button with a formats arrow; the Sign and Stamp menus no longer repeat it |
| #180 Signatures in the side panel | FR-STM-01, FR-STM-05 | signature library in the Fill & Sign Inspector: place, delete, create, with the note on how it relates to Auto-fill |

GearLever and other AppImage managers read `X-AppImage-Version` from the desktop entry, which Tauri does not write. The entry now
comes from `apps/desktop/src-tauri/folio.desktop` (`bundle.linux.deb.desktopTemplate`, which the AppImage bundler uses too) and
`tools/set-version.ts` keeps the key equal to the release tag. Checked in the built AppImage (`usr/share/applications/Folio.desktop`).
Tests: `apps/web/tests/fill-sign-toolbar.spec.ts` and the set-version unit tests. Screenshots (two themes, four window sizes) in
`docs/screenshots/0.1.5-fill-sign`. The overflow "More" menu of card #179 is not built: the toolbar wraps onto a second row.

Assumptions: *Check now* works even while the automatic check is off (an explicit click is consent); a manual check ignores the
daily limit and the skipped version; a failing backup (also the one beside the file) no longer fails the save and shows a
warning; the backup folder must have been chosen with the folder picker in this or an earlier session, else the backup is
reported as not made; closing the tutorial by any route (Skip, Esc, a link) counts as seen; the tutorial switches for backup
and update check appear on the desktop app only; the web build shows neither the backup folder nor the update check.

Known limits: the desktop-only parts (update banner, backup-folder row, tutorial switches) were not screenshotted because the
web build cannot show them; the real route to GitHub and the native folder picker were not exercised here (no network call is
made in tests); the AppImage was not rebuilt for this branch.

## Release 0.1.4

Six cards of the Folio Kanban (Notion), built on `release/0.1.4`. Assumptions taken (owner): the window restores the
remembered size and position; every non-form change counts as invalidating a signature (DocMDP is not read).

| Card | Requirements | Where |
|---|---|---|
| Use OCR to locate properly the forms | FR-FRM-15, FR-AIF-14 | `services/src/scan-ocr.ts` (OCR as a text layer, printed lines as leaders), `scan-fields.ts` (comb dividers, `blankShapes`), `FieldDetectionService.detectScanOcr`, `SmartFillService.collect`, `FormAuthoringModel.detect` (progress, cancel, "Improve with AI" merges); golden test with real Tesseract in `ocr-tesseract/src/scan-fields.test.ts` |
| Fix releases filename | FR-APP-15 | `tools/set-version.ts` (+ test), version step in `release.yml`, asset-name check, `__APP_VERSION__` from `package.json` |
| Assert the release is still a draft fails | FR-APP-15 | the guard finds the release by tag in the release list and logs it (`release.yml`); only a real tag run can prove it |
| Cycle through form fields using Tab | FR-FRM-02 | `FormModel.advance`, `tabOrder` (radio group = one stop), `Canvas.svelte` `focusStop`; e2e on a two-page form |
| Ensure protection of the signed document | FR-SEC-13, FR-APP-11 | `Command.keepsSignatures`, `DocumentSession.run` gate, `signatureStatus`, `AppModel.removeSignatures`, `PdfDocument.removeSignatures`, status-bar chip; per-feature prompts removed |
| Wrong size when opening in window | FR-APP-14 | `apps/desktop/src-tauri/src/lib.rs` (`initial_rect`, `fit_rect`, hidden-then-shown window), `apps/desktop/scripts/window-sizes.mjs` |

Verification: `test_module_pic.pdf` (the file of the card, supplied locally in `test_assets/`, not in the repository) gives
10 fields with labels, the same as the native `test_module.pdf`; the repository tests use a picture made from
`flatFormDoc` (`scanned-labelled-form`). Screenshots (two themes, four window sizes) in `docs/screenshots/0.1.4`, window
placement in the real AppImage under Xvfb at 1366×768, 1920×1080, 1280×720 and 1024×600 (`window-sizes.mjs`).

Known limits: turned (90/180/270°) scans are read by shape only (no OCR labels); the draft guard and the file names of
Windows and macOS installers are proven by a tag run, not here; the window sizing was not run on Windows or macOS.

## Release 0.1.3

Thirteen cards of the Folio Kanban (Notion): two features, three quality features and eight tasks. Built on a
branch (`release/0.1.3`) without questions; decisions are in the commit messages and the PR.

| Card | Requirements | Where |
|---|---|---|
| Remove metadata (hidden data) | FR-SEC-12, FR-SEC-04 | `engine-pdfium/src/hidden.ts`, `PdfDocument.inspectHiddenData/removeHiddenData`, `DocumentService`, `AppModel.removeHiddenData`, `HiddenDataDialog.svelte` |
| Respect protected files | FR-SEC-07 | `DocMeta.permissions`, `CommandRegistry` permission gate (`needs`), lock icon, Properties, `AppModel.unlockRestrictions` |
| Browser tests for remaining screens | various | `apps/web/tests/gaps.spec.ts` (stamp editor, drag reorder, print frame, paste, image resize, certificate password, hidden data, protected file) |
| Release pipeline checks | - | `release.yml` distro matrix, GPG signing, SBOM validation, `tools/validate-sbom.mjs`, `smoke-distro.sh`, `docs/BUILDING.md` |
| Usability and screen-reader pass | NFR-11 | partly: `docs/usability-0.1.3.md` (people, Orca, Acrobat and Preview are not available here) |
| Code review of 0.1.1 and 0.1.2 | - | `docs/review-0.1.3.md`: 19 findings, the blocker and serious ones fixed (signature validation, compress, tables) |
| Code and test consolidation | - | dead exports removed (jscpd finds 0.06 % duplication), duplicated `node:sqlite` driver rows removed, coverage of signing, certificates and AI raised to >= 90 % lines / 80 % branches |
| Zero warnings in tests / in build and deploy | - | warning guard in testkit setup and in the Playwright `app` fixture, Svelte a11y warnings fixed, clippy clean, workflows on current action majors |
| Visual polish pass | - | four-size, two-theme sweep (`tests/visual-sweep/run.mjs`), fixes in `app.css`, toolbar, dialogs |
| Performance pass | NFR-01, 03 | `tests/perf/ui/run-ui.mjs`, baseline in `docs/perf-0.1.3.md` (nothing needed speeding up) |
| Branding pass | - | real symbol in title bar, splash and About; `docs/branding/CHECKLIST.md` |
| Field templates removed (owner decision) | FR-FRM-20, FR-AIF-01 | `FieldTemplateRepo` and the template methods of `ProfilesModel` removed; migration 0008 drops `field_templates`; new profiles start from the static `PROFILE_PRESETS` (`ProfilesModel.presets`, `defaultPresets`) |

Known limits: the distro matrix, GPG signing and the draft release were never run (no containers or
GitHub here); the "failed to load ./ita.special-words" line printed by Tesseract's engine during OCR tests is
third-party stderr and remains; PKCS#12 files protected with 3DES/SHA-1 (common from Windows) are still
reported as a wrong password.

## Release 0.1.2

Five cards of the Folio Kanban (Notion), all in the digital-signature area (ADR 0007).

| Card | Requirements | Where |
|---|---|---|
| Certificate management | FR-CRT-01…04 | `signing/certs.ts`, `CertificateService`, migration 0004, `CertificatesModel`, Settings ▸ Certificates |
| Sign with a digital certificate | FR-SIG-01…03 | `signing/sign.ts`, `signing/incremental.ts`, `DigitalSignModel`, `DigitalSignDialog.svelte` |
| Visible digital signature appearance | FR-SIG-02 | appearance in `signPdf`, corner presets and picture in the dialog |
| Validate existing digital signatures | FR-SIG-04…06 | `signing/validate.ts`, `signing/revocation.ts`, `SignaturePanelModel`, `SignaturesDialog.svelte` |
| Signature timestamps | FR-SIG-07, 08 | `signing/timestamp.ts`, `signing/dss.ts`, Rust `binary_request`, `WebBinaryTransport` |

Screenshots of the new screens (light and dark) are in `docs/screenshots/0.1.2`.

Known limits: in the browser, timestamp and revocation requests need servers that allow CORS; on the web the
imported key lives for the session only; only RSA and ECDSA P-256/P-384 keys; no smart cards or qualified
signatures (§17.1). The Rust command was checked only as a unit test of its request filter (no GTK in the build environment).

## Release 0.1.1

Thirteen cards of the Folio Kanban (Notion), merged to main (PR #7). Every card has unit tests
(services, app view-models, db on both SQLite drivers), conformance tests where the engine changed, oracle
tests (qpdf, pdfcpu, poppler) where PDFs are written, and Playwright scenarios.

| Card | Requirements | Where |
|---|---|---|
| Local AI server presets | FR-AIF-12 | `packages/core/src/ai-endpoints.ts`, `packages/ai`, `packages/app/src/ai-settings.ts`, Rust `http.rs` |
| Model capability check | FR-AIF-13 | `OpenAiProvider.probeCapabilities`, `aiCapabilities` in settings |
| Bookmark editor | FR-EDT-11, FR-EDT-27 | `PdfDocument.editOutline`, `OutlineService`, `OutlineModel`, sidebar |
| Reduce file size | FR-OPT-01, 07, 09, 11 | `CompressService`, `engine-pdfium/src/compact.ts`, `CompressModel`, `folio-cli compress` |
| Create form fields, Edit existing fields | FR-FRM-08, 11, 15, 16, 17 | `engine-pdfium/src/fieldedit.ts`, `FormAuthoringService`, `FieldDetectionService`, Edit form mode |
| Smart Fill on scanned paper forms | FR-AIF-14 | `SmartFillService.plan/apply`, image-hash fingerprint |
| Field templates (removed in 0.1.3, owner decision) | FR-FRM-20 | migration 0002, `FieldTemplateRepo`, `ProfilesModel`, profiles editor |
| Make scanned pages searchable, Multi-language OCR, OCR language packs, Read difficult scans with AI | FR-OCR-01…04, 06, 09, 10 | `packages/ocr-tesseract`, `OcrService`, `OcrLanguageRepo`, `addOcrLayer`, Rust `download_file` |
| Extract tables | FR-OPT-12 | `core/src/tables.ts`, `TableService`, `TablesModel` |
| Bugs and small features 130, 132, 133, 134 | FR-APP-03, FR-FRM-20, FR-STM-01, FR-STM-05, FR-AIF-04 | `Home.svelte` menu, `ProfilesPane.svelte`, `SignModel.placeDate/dateChoices`, migration 0003, `SmartFillService.signFields` |

Known limits of this release: moved bookmarks keep page/position/zoom and web addresses but not named,
script or launch actions (PDFium cannot re-attach them); field authoring rewrites the file through pdf-lib
and refuses XFA and password-protected files; OCR tessdata for languages other than English and Italian
is downloaded from a pinned `tessdata_fast` release; the OCR run reads a page at 300 dpi and processes
one page at a time; table extraction is one page at a time and ignores rotated text.

Run `tools/gate.sh <phase>` to re-check a gate, `pnpm trace` for the requirement matrix (`docs/traceability.md`).

## Known gaps

Not implemented

- **Text selection from the keyboard**: there is no caret, so a piece of text can only be selected with the pointer. Keyboard-only users can place and move every annotation (Enter at the centre of the page, then arrows), and Enter highlights an existing selection, but cannot start a text-based markup on their own. Accepted limit for Release 1 (NFR-11 is met for placement, not for text markup).
- **Print scale** (part of FR-VIEW-09): the print dialog of Folio offers page range and copies; scale is chosen in the browser or system print dialog, which a print frame cannot preset. Folio-side scaling needs page scaling (Post-R1 machinery).
- **Merge option "unify page size"** (part of FR-MRG-02): needs page scaling (Post-R1 machinery).
- **FakePdfEngine**: services and view-models are tested against the real engine, which starts in ~20 ms in Node.
- **CJK fixture**: no CJK font is bundled or installed; Greek, Cyrillic, Hebrew and Polish text are covered.

Implemented but not verified where it matters

- **Distro matrix and signing.** `ci.yml` runs on every push and pull request and is green on main;
  v0.1.0 is published. The distro matrix (Fedora, Arch, older glibc), AppImage signing and the SBOM
  step are untested.
- **Screens without a browser test.** The e2e suite (33 scenarios on three browsers) covers the
  seven epics, every mode and tool group, the main dialogs and accessibility scans. Not driven in a
  browser: custom stamp editor, drag-and-drop reordering (keyboard and buttons are tested), printing,
  clipboard paste, the recovery prompt, Smart Fill with a real AI key, profile import/export, image
  resize handles. Their view-models are tested headlessly.
- **Desktop-only paths.** Native file dialogs, the keyring, drag-and-drop from the file manager and
  the single-instance hand-off are covered by Rust unit tests and the smoke test's IPC checks, not
  by a UI flow (WebDriver cannot operate native dialogs).
- **Performance in the real UI.** NFR-02/04/05 budgets are measured on the engine in Node; start-up
  time (NFR-01) was not measured in the AppImage. Scrolling (NFR-03) is tracked with the opt-in
  profiler (`?perf`, Ctrl+Alt+Shift+P in the AppImage), not by a gate.
- **AI debug window.** Ctrl+Alt+Shift+D opens a hidden window with the AI requests of the current
  session and their answers (images left out, no key), to select and copy, optionally with the full
  text of the open document. Memory only; nothing is stored or sent.
- **Visual baselines** are compared only on the machine that rendered them.
- **Smart Fill accuracy** (≥ 85 %) is measured on the generated forms corpus, not on real-world forms.

Needs people

- Usability tests (§7.9), a manual screen-reader pass, and opening output in Acrobat Reader and
  Preview (poppler, MuPDF, qpdf and pdfcpu are automated).

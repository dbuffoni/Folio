# Input latency (responsiveness) probe

`probe.js` drives the real DOM of the built web app (every mode, the panel, the Sign, Date, Stamp and Form data
menus, a text field, the page) with synthetic events and reports, per step, how long the reaction takes:

- `handler`: the synchronous part, what blocks the next click or key;
- `ms`: until two animation frames have been drawn after it, so the floor is two frame times (about 33 ms at 60 Hz,
  60 to 80 ms in WebKitGTK without a GPU).

Two runners use it:

- `apps/web/tests/responsiveness.spec.ts` (Chromium, part of `pnpm test:e2e`) fails when a step is over the budget
  (`handler` 100 ms, painted 250 ms, a typed character 150 ms; CI machines are about 3 times slower than a desktop). Set `FOLIO_LATENCY_OUT=dir` to keep the numbers.
- `run-webkitgtk.py` runs it in WebKitGTK, the engine of the AppImage. Same setup as `tests/perf/scroll`:

```sh
pnpm --filter ./apps/web build
cp fixtures/generated/acroform.pdf apps/web/build/        # a form, for the typing steps
(cd apps/web/build && python3 -m http.server 4180 --bind 127.0.0.1) &
WEBKIT_DISABLE_COMPOSITING_MODE=0 WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS=1 \
  xvfb-run -a -s "-screen 0 1360x900x24" /usr/bin/python3.12 tests/perf/latency/run-webkitgtk.py \
  http://127.0.0.1:4180 /acroform.pdf out.json
```

`PERF_CSS` injects a style rule before the run to compare CSS variants. Without a GPU (Xvfb) the numbers compare
variants with each other; for the real AppImage open its web view with `?perf` and run `probe.js` from the inspector.

## Findings, 2026-12-16 (card 233)

- Chromium: every step answers in two frames (33 ms) with 0 to 30 ms of handler time; nothing blocks.
- WebKitGTK without a GPU: handlers are 1 to 12 ms, but each reaction needs two frames of 30 to 40 ms, so a key
  press reaches the screen after 60 to 80 ms and entering Fill & Sign (first time, 300 pages) after 150 to 230 ms.
  `WEBKIT_DISABLE_COMPOSITING_MODE=1` changed the frame time for some steps and not for others.
- One real cost found in the app: every key typed in a form field read the whole default profile from the database
  (and decrypted its sensitive values) to offer suggestions. It is now read once per stay in a field.

#!/usr/bin/env bash
# Smoke test of the packaged AppImage: runs `folio --selftest <pdf>` under a virtual X server and checks that
#  1. the selftest prints SELFTEST OK (engine, Qt xcb plugin, SVG/SQLite plugins, main window paint all work),
#  2. the GUI starts with a file argument, stays alive, and a second launch forwards its file to the first (single instance),
#  3. --version works.
# Usage: packaging/smoke.sh [path/to/Folio-x.y.z-x86_64.AppImage]
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
APPIMAGE="${1:-$(ls -1t "$ROOT"/dist/Folio-*.AppImage 2>/dev/null | head -1)}"
[ -n "$APPIMAGE" ] && [ -x "$APPIMAGE" ] || { echo "no AppImage found (build it with packaging/build-appimage.sh)" >&2; exit 2; }
APPIMAGE="$(readlink -f "$APPIMAGE")"

WORK="$(mktemp -d)"
trap 'kill $(jobs -p) 2>/dev/null || true; rm -rf "$WORK"' EXIT
export FOLIO_DATA_DIR="$WORK/data"
export XDG_RUNTIME_DIR="$WORK/run"; mkdir -p "$XDG_RUNTIME_DIR"; chmod 700 "$XDG_RUNTIME_DIR"
export FOLIO_INSTANCE_KEY="smoke-$$"
export QT_QPA_PLATFORM=xcb
# no GPU under Xvfb: use the software scene graph so that the window can be grabbed
export QT_QUICK_BACKEND="${QT_QUICK_BACKEND:-software}"
# every step is bounded: a hang must fail with its output, not run until the job times out
T="timeout --kill-after=10 120"
unset WAYLAND_DISPLAY

# FUSE is missing in most containers: let the AppImage runtime extract itself instead of mounting.
RUN=("$APPIMAGE")
if [ ! -e /dev/fuse ] || ! command -v fusermount >/dev/null 2>&1; then
    echo "no FUSE: using --appimage-extract-and-run"
    RUN=("$APPIMAGE" --appimage-extract-and-run)
fi

# fixture: a one-page PDF made with mutool when available, otherwise a minimal hand-written one
PDF="$WORK/Smoke test.pdf"
if command -v mutool >/dev/null 2>&1; then
    printf '%%%%MediaBox 0 0 595 842\n%%%%Font F1 Helvetica\nBT /F1 24 Tf 72 760 Td (Folio smoke test) Tj ET\n' > "$WORK/content.txt"
    mutool create -o "$PDF" "$WORK/content.txt"
else
    printf '%%PDF-1.4\n1 0 obj<</Type/Catalog/Pages 2 0 R>>endobj\n2 0 obj<</Type/Pages/Kids[3 0 R]/Count 1>>endobj\n3 0 obj<</Type/Page/Parent 2 0 R/MediaBox[0 0 595 842]>>endobj\ntrailer<</Root 1 0 R/Size 4>>\n%%%%EOF\n' > "$PDF"
fi

echo "== --version"
$T xvfb-run -a -s "-screen 0 1280x1024x24" "${RUN[@]}" --version

echo "== selftest"
OUT="$($T xvfb-run -a -s "-screen 0 1280x1024x24" "${RUN[@]}" --selftest "$PDF" 2>&1)" || { echo "$OUT" | grep -v TypeError | tail -40; echo "SMOKE FAIL: selftest exit code or timeout" >&2; exit 1; }
echo "$OUT" | grep -E "SELFTEST OK" || { echo "$OUT"; echo "SMOKE FAIL: no SELFTEST OK line" >&2; exit 1; }

echo "== GUI start + single instance"
export PDF WORK
$T xvfb-run -a -s "-screen 0 1280x1024x24" bash -c '
    "$@" "$PDF" >"$WORK/gui.log" 2>&1 &
    GUI=$!
    sleep 6
    kill -0 $GUI 2>/dev/null || { echo "GUI exited early"; cat "$WORK/gui.log"; exit 1; }
    # second launch must return quickly after forwarding the file to the first process
    start=$(date +%s)
    "$@" "$PDF" >"$WORK/second.log" 2>&1 || { echo "second launch failed"; cat "$WORK/second.log"; kill $GUI; exit 1; }
    [ $(( $(date +%s) - start )) -le 15 ] || { echo "second launch did not exit promptly"; kill $GUI; exit 1; }
    kill -0 $GUI 2>/dev/null || { echo "first instance died"; exit 1; }
    kill $GUI; wait $GUI 2>/dev/null || true
    echo "single instance OK"
' _ "${RUN[@]}" || { echo "SMOKE FAIL: GUI" >&2; exit 1; }
echo "SMOKE OK: $(basename "$APPIMAGE") ($(du -h "$APPIMAGE" | cut -f1))"

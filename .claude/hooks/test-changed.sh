#!/usr/bin/env bash
# Stop: build and run the tests when C++/QML sources changed since HEAD. Opt-in (FOLIO_STOP_TESTS=1) because it is slow.
[ "${FOLIO_STOP_TESTS:-0}" = "1" ] || exit 0
root="${CLAUDE_PROJECT_DIR:-$(cd "$(dirname "$0")/../.." && pwd)}"
cd "$root" || exit 0
changed=$(git diff --name-only HEAD -- 'src/**' 'qml/**' 'tests/**' 'CMakeLists.txt' 2>/dev/null)
[ -z "$changed" ] && exit 0
[ -d build ] || exit 0
if ! out=$(ninja -C build 2>&1 && ctest --test-dir build --output-on-failure -j4 2>&1); then
  echo "$out" | tail -40 >&2
  exit 2
fi
exit 0

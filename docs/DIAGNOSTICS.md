# Diagnostics: log file and crash report

Folio writes a log and, if it dies of a signal (segmentation fault, abort...), a crash report. Code: `src/core/diag.*`, test: `tests/unit/test_diag.cpp`.

Folder: `~/.local/share/Folio/logs/` (Help ▸ Open log folder opens it).

| File | Content |
|---|---|
| `folio.log` | every Qt message (`qDebug`/`qWarning`/...) plus topic lines (`ai`, `ai-test`, `net`), with time and thread. Rotates at 1 MB to `folio.log.1`. |
| `crash-<unix time>.log` | version, Qt, OS, TLS set-up, signal, fault address, backtrace, the last 48 log lines. The newest 10 are kept. |

Secrets: the API key is registered with `diag::addSecret` as soon as it is read, and anything shaped like `Bearer ...`, `sk-...` or `api_key=...` is replaced by `***` before it is written. The headers of a request are never logged, only the host, path, sizes and status.

## Collecting a report (AppImage on Linux)

1. Close Folio. Start it from a terminal: `./Folio-*.AppImage`.
2. Do what crashes (for example Settings ▸ Smart Fill / AI ▸ Test connection).
3. Open Help ▸ Open log folder, or `ls ~/.local/share/Folio/logs`.
4. Send `folio.log` and the newest `crash-*.log` (read them first: they hold no key, but they do hold the server address and the file names you opened).

If there is no `crash-*.log` but Folio still closed, the end of `folio.log` shows the last step that ran; on Fedora `coredumpctl info folio` and `coredumpctl gdb folio` (then `bt full`) add the rest.

The backtrace names exported functions (the binary links with `-rdynamic`); other frames show `module(+offset)`, which can be resolved with `addr2line -f -C -e <binary> <offset>` against the same build.

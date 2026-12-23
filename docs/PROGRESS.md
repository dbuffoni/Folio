# Progress — Qt/MuPDF port

Started 2026-12-17. Web version frozen at `backup/web-0.1.12`.

| Area | State |
|---|---|
| Core (PdfDoc, tiles, text, links, outline, page ops, snapshot undo, save) | done, unit-tested |
| Shell (tabs, modes, async tile viewer, selection, icons, settings, latency meter) | done, GUI-tested |
| View (sidebar, find, links, reading modes, print, properties, palette, settings, recovery, tutorial) | done |
| Organise, merge, split, images to PDF, export images, snapshot | done |
| Annotate | done; eraser (own freehand strokes) and align/distribute since 0.3.4; no pressure |
| Fill & Sign (forms, cover&type, detect, authoring, signatures, stamps, profiles, local auto-fill) | done |
| Edit / optimise / security (text edit, images, watermark, header/footer, bookmarks, redaction, compress, tables, OCR) | done |
| Packaging | AppImage built and smoke-tested; CI workflows written, not yet run on GitHub |

Not ported: certificate (PAdES) signing and certificate management (MuPDF here has no OpenSSL), AI Smart Fill,
encrypted signature storage, signature library import/export, in-place password set (saves a copy), object streams.

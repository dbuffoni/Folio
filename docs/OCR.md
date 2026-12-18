# OCR language data

Text recognition (Tools ▸ Recognise text) uses Tesseract. Folio looks for `*.traineddata` files in this order:

1. `$TESSDATA_PREFIX` (and its `tessdata` subfolder), when set;
2. the folder for languages you add: `~/.local/share/Folio/tessdata` (or `$FOLIO_DATA_DIR/tessdata`);
3. the data bundled with the AppImage (`usr/share/tessdata`: English, Italian and `osd`);
4. the system folders (`/usr/share/tesseract-ocr/5/tessdata`, `/usr/share/tessdata`, …).

Languages from different folders can be combined in one run. The OCR dialog lists every language found.

## Adding a language

Nothing is downloaded by Folio (no network calls). Copy the file yourself, for example for German:

    mkdir -p ~/.local/share/Folio/tessdata
    curl -L -o ~/.local/share/Folio/tessdata/deu.traineddata \
        https://github.com/tesseract-ocr/tessdata_fast/raw/main/deu.traineddata

or install your distribution's package (`tesseract-ocr-deu`, `tesseract-langpack-deu`). The data is Apache-2.0 licensed
(see THIRD-PARTY-NOTICES.md).

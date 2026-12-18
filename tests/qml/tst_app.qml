import QtQuick
import QtTest
import Folio.Ui

// QML behaviour of the app-area dialogs against fake controllers (FR-APP-10/17, FR-OPT-01, FR-SEC-01, FR-OCR).
Item {
    id: host
    width: 900; height: 700

    QtObject { id: fakeShell; property int finished: 0; property bool lastAccepted: false; property var lastResult: ({})
        function finishDialog(id, ok, res) { finished++; lastAccepted = ok; lastResult = res } }

    Component { id: tutorial; AppTutorialDialog { } }
    Component { id: shortcuts; AppShortcutsDialog { } }
    Component { id: history; AppHistoryDialog { } }
    Component { id: password; AppPasswordDialog { } }
    Component { id: ocr; AppOcrDialog { } }
    Component { id: hidden; AppHiddenDialog { } }
    Component { id: redact; AppRedactDialog { } }
    Component { id: settings; AppSettingsDialog { } }

    TestCase {
        name: "AppDialogs"
        when: windowShown

        function slides() { var l = []; for (var i = 0; i < 6; ++i) l.push({ icon: "eye", title: "T" + i, body: "B" + i, tags: ["a", "b"] }); return l }

        // FR-APP-17: tutorial navigation
        function test_tutorial() {
            var d = createTemporaryObject(tutorial, host, { slides: slides(), parent: host })
            verify(d)
            compare(d.index, 0)
            compare(d.acceptText, "Next")
            d.back(); compare(d.index, 0)
            for (var i = 1; i < 6; ++i) { d.next(); compare(d.index, i) }
            verify(d.last)
            compare(d.acceptText, "Done")
            d.back(); compare(d.index, 4)
            compare(d.slide.title, "T4")
        }
        // FR-APP-17: shortcut filter
        function test_shortcuts_filter() {
            var rows = [{ text: "Open", shortcut: "Ctrl+O" }, { text: "Save", shortcut: "Ctrl+S" }, { text: "Keyboard shortcuts", shortcut: "F1" }]
            var d = createTemporaryObject(shortcuts, host, { rows: rows, parent: host })
            compare(d.shown.length, 3)
            var f = findChild(d.contentItem, "shortcuts-filter")
            verify(f)
            f.text = "ctrl+s"
            compare(d.shown.length, 1)
            compare(d.shown[0].text, "Save")
            f.text = "zzz"
            compare(d.shown.length, 0)
        }
        // FR-APP-05: the history dialog lists every step and only offers a jump to a different state
        function test_history_dialog() {
            var d = createTemporaryObject(history, host, { steps: ["Rotate pages", "Delete pages", "Add text"], position: 2, parent: host })
            verify(d)
            compare(d.rows.length, 4)
            compare(d.rows[0], "Original document")
            compare(d.target, 2)
            verify(!d.acceptEnabled)
            d.target = 0
            verify(d.acceptEnabled)
            compare(d.result.target, 0)
        }
        // FR-SEC-01: the password must be repeated
        function test_password_validation() {
            var d = createTemporaryObject(password, host, { parent: host })
            verify(!d.acceptEnabled)
            findChild(d.contentItem, "pw-user").text = "abc"
            verify(!d.acceptEnabled)
            findChild(d.contentItem, "pw-again").text = "abd"
            verify(d.mismatch); verify(!d.acceptEnabled)
            findChild(d.contentItem, "pw-again").text = "abc"
            verify(d.acceptEnabled)
            compare(d.result.user, "abc")
        }
        // FR-OCR-03: one to three languages
        function test_ocr_languages() {
            var langs = [{ code: "eng", label: "English", checked: true }, { code: "ita", label: "Italian", checked: false },
                         { code: "deu", label: "German", checked: false }, { code: "fra", label: "French", checked: false }]
            var d = createTemporaryObject(ocr, host, { languages: langs, parent: host })
            tryVerify(function () { return d.selected.length === 1 })
            verify(d.acceptEnabled)
            compare(d.result.langs[0], "eng")
            findChild(d.contentItem, "ocr-lang-ita").toggle(); findChild(d.contentItem, "ocr-lang-ita").toggled()
            findChild(d.contentItem, "ocr-lang-deu").toggle(); findChild(d.contentItem, "ocr-lang-deu").toggled()
            compare(d.selected.length, 3); verify(d.acceptEnabled)
            findChild(d.contentItem, "ocr-lang-fra").toggle(); findChild(d.contentItem, "ocr-lang-fra").toggled()
            compare(d.selected.length, 4); verify(!d.acceptEnabled)
            findChild(d.contentItem, "ocr-lang-eng").toggle(); findChild(d.contentItem, "ocr-lang-eng").toggled()
            findChild(d.contentItem, "ocr-lang-ita").toggle(); findChild(d.contentItem, "ocr-lang-ita").toggled()
            findChild(d.contentItem, "ocr-lang-deu").toggle(); findChild(d.contentItem, "ocr-lang-deu").toggled()
            findChild(d.contentItem, "ocr-lang-fra").toggle(); findChild(d.contentItem, "ocr-lang-fra").toggled()
            compare(d.selected.length, 0); verify(!d.acceptEnabled)
        }
        // FR-SEC-12: hidden data flags are the ticked items
        function test_hidden_flags() {
            var items = [{ flag: 1, text: "Attachments", checked: true }, { flag: 2, text: "Info", checked: true }, { flag: 4, text: "XMP", checked: true }]
            var d = createTemporaryObject(hidden, host, { items: items, parent: host })
            compare(d.result.flags, 7)
            var c = findChild(d.contentItem, "hidden-2")
            c.toggle(); c.toggled()
            compare(d.result.flags, 5)
            verify(d.acceptEnabled)
            d.items = []
            verify(!d.acceptEnabled)
        }
        // FR-SEC-03: vector method disables the resolution
        function test_redact_method() {
            var d = createTemporaryObject(redact, host, { summary: "3 areas", parent: host })
            compare(d.result.method, 0)
            verify(findChild(d.contentItem, "redact-dpi").enabled)
            var m = findChild(d.contentItem, "redact-method"); m.currentIndex = 1
            compare(d.result.method, 1)
            verify(!findChild(d.contentItem, "redact-dpi").enabled)
        }
        // FR-APP-10: the settings dialog reads and writes through its controller
        function test_settings_controller() {
            var ctl = Qt.createQmlObject('import QtQuick; QtObject { property string theme: "dark"; property string zoom: "page"; property string units: "in"; property string author: "Ada"; property int recovery: 45; property int reading: 2; property int resets: 0; function resetToDefaults() { resets++ } }', host)
            var d = createTemporaryObject(settings, host, { controller: ctl, parent: host })
            compare(findChild(d.contentItem, "set-theme").currentIndex, 2)
            compare(findChild(d.contentItem, "set-zoom").currentIndex, 1)
            compare(findChild(d.contentItem, "set-units").currentIndex, 1)
            compare(findChild(d.contentItem, "set-author").text, "Ada")
            compare(findChild(d.contentItem, "set-recovery").value, 45)
            compare(findChild(d.contentItem, "set-reading").currentIndex, 2)
            var th = findChild(d.contentItem, "set-theme")
            th.activated(1)
            compare(ctl.theme, "light")
            findChild(d.contentItem, "set-zoom").activated(5)
            compare(ctl.zoom, "100")
            findChild(d.contentItem, "set-reading").activated(3)
            compare(ctl.reading, 3)
            var a = findChild(d.contentItem, "set-author"); a.text = "Grace"; a.editingFinished()
            compare(ctl.author, "Grace")
        }
    }
}

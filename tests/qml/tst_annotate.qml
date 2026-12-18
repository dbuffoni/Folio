import QtQuick
import QtTest
import Folio.Ui

// FR-ANN-06: QML behaviour of the annotation inspector, mini bar and editors against fake controllers.
TestCase {
    id: tc
    name: "Annotate"
    when: windowShown
    width: 800; height: 700
    visible: true

    Component {
        id: fakeInspector
        QtObject {
            property string title: "Rectangle"
            property string info: "Author: Test"
            property bool hasSelection: true
            property bool showColour: true
            property bool showFill: true
            property bool showWidth: true
            property bool showDash: true
            property bool showOpacity: true
            property bool showFont: false
            property bool showText: true
            property bool showLink: false
            property color colour: "#ffd54a"
            property bool fillOn: false
            property color fill: "#ffffa0"
            property real width: 2
            property int opacityPct: 100
            property int dash: 0
            property string family: "Helvetica"
            property var families: ["Helvetica", "Times", "Courier"]
            property real fontSize: 14
            property bool bold: false
            property bool italic: false
            property int align: 0
            property bool border: false
            property string text: ""
            property int linkKind: 0
            property string uri: ""
            property int destPage: 1
            property int pageCount: 3
            property var palette: ["#ffd54a", "#7cde84", "#78beff", "#ff8fc4", "#ffaa50", "#be96ff"]
            property var calls: []
            function setColour(c) { calls.push(["colour", c.toString()]) }
            function chooseColour() { calls.push(["chooseColour"]) }
            function setFillOn(on) { calls.push(["fillOn", on]) }
            function setFill(c) { }
            function chooseFill() { calls.push(["chooseFill"]) }
            function setWidth(v) { calls.push(["width", v]) }
            function setOpacityPct(v) { calls.push(["opacity", v]) }
            function setDash(i) { calls.push(["dash", i]) }
            function setFamily(f) { }
            function setFontSize(v) { }
            function setBold(b) { }
            function setItalic(b) { }
            function setAlign(a) { }
            function setBorder(b) { }
            function setText(t) { calls.push(["text", t]) }
            function setLink(k, u, p) { }
            function deleteSelected() { calls.push(["delete"]) }
            function duplicateSelected() { calls.push(["duplicate"]) }
        }
    }
    Component { id: inspectorC; AnnotInspector { width: 300; height: 640 } }
    Component { id: swatchC; AnnotSwatch { swatch: "red" } }
    Component {
        id: fakeMini
        QtObject {
            property bool shown: true
            property rect firstLine: Qt.rect(100, 120, 200, 16)
            property rect lastLine: Qt.rect(100, 120, 200, 16)
            property var applied: []
            function apply(k) { applied.push(k) }
            function highlightAndComment() { applied.push("comment") }
        }
    }
    Component { id: miniC; AnnotMiniBar { width: 600; height: 500 } }
    Component {
        id: fakeEditors
        QtObject {
            property bool inlineActive: false
            property rect inlineRect: Qt.rect(50, 60, 220, 70)
            property string inlineText: ""
            property string inlineFamily: "Liberation Sans"
            property int inlinePixelSize: 16
            property bool inlineBold: false
            property bool inlineItalic: false
            property int inlineAlign: 0
            property color inlineColor: "black"
            property color inlineFill: "white"
            property bool noteActive: false
            property string noteHead: "Ana - today"
            property string noteText: ""
            property point notePos: Qt.point(100, 100)
            property var log: []
            signal inlineChanged()
            signal noteChanged()
            function commitInline(r) { log.push("commitInline"); inlineActive = false; inlineChanged() }
            function cancelInline(r) { log.push("cancelInline"); inlineActive = false; inlineChanged() }
            function commitNote(r) { log.push("commitNote:" + noteText); noteActive = false; noteChanged() }
            function deleteNote() { log.push("deleteNote"); noteActive = false; noteChanged() }
        }
    }
    Component { id: editorsC; AnnotEditors { width: 600; height: 500 } }

    function make(comp, props) { var o = createTemporaryObject(comp, tc, props); verify(o); return o }
    function findByName(root, name) {
        if (root.objectName === name) return root
        var kids = root.children
        for (var i = 0; i < kids.length; ++i) { var r = findByName(kids[i], name); if (r) return r }
        return null
    }
    function findAll(root, name, out) {
        if (root.objectName === name) out.push(root)
        for (var i = 0; i < root.children.length; ++i) findAll(root.children[i], name, out)
        return out
    }

    function test_swatch_click_and_current() {
        var s = make(swatchC, {})
        var clicks = 0
        s.clicked.connect(function () { clicks++ })
        mouseClick(s)
        compare(clicks, 1)
        s.current = true
        verify(s.current)
    }

    function test_inspector_swatches_apply_colour() {
        var c = make(fakeInspector, {})
        var insp = make(inspectorC, { controller: c })
        var sw = findAll(insp, "annot-swatch", [])
        compare(sw.length, 6)
        mouseClick(sw[2])
        compare(c.calls.length, 1)
        compare(c.calls[0][0], "colour")
        compare(c.calls[0][1], "#78beff")
    }

    function test_inspector_sections_follow_flags() {
        var c = make(fakeInspector, {})
        var insp = make(inspectorC, { controller: c })
        verify(findByName(insp, "annot-width").visible)
        verify(!findByName(insp, "annot-family").visible)
        c.showWidth = false
        verify(!findByName(insp, "annot-width").visible)
        c.showFont = true
        verify(findByName(insp, "annot-family").visible)
        c.showLink = true
        verify(findByName(insp, "annot-link-kind").visible)
    }

    function test_inspector_buttons_and_text() {
        var c = make(fakeInspector, {})
        var insp = make(inspectorC, { controller: c })
        mouseClick(findByName(insp, "annot-duplicate"))
        mouseClick(findByName(insp, "annot-delete"))
        compare(c.calls[0][0], "duplicate")
        compare(c.calls[1][0], "delete")
        var ta = findByName(insp, "annot-inspector-text")
        ta.forceActiveFocus()
        ta.text = "hello"
        compare(c.calls[2][0], "text")
        compare(c.calls[2][1], "hello")
        c.hasSelection = false
        verify(!findByName(insp, "annot-duplicate").visible)
    }

    function test_inspector_title_and_fill_switch() {
        var c = make(fakeInspector, {})
        var insp = make(inspectorC, { controller: c })
        compare(findByName(insp, "annot-inspector-title").text, "Rectangle")
        mouseClick(findByName(insp, "annot-fill-on"))
        compare(c.calls[0][0], "fillOn")
        compare(c.calls[0][1], true)
    }

    function test_minibar_shows_above_selection_and_applies() {
        var c = make(fakeMini, {})
        var m = make(miniC, { controller: c })
        var bar = findByName(m, "annot-minibar")
        verify(bar.visible)
        verify(bar.y < 120)                                  // above the first line
        compare(bar.x, 100)
        mouseClick(findByName(m, "mini-underline"))
        mouseClick(findByName(m, "mini-comment"))
        compare(c.applied[0], 1)
        compare(c.applied[1], "comment")
        c.shown = false
        verify(!bar.visible)
    }

    function test_minibar_flips_below_near_top() {
        var c = make(fakeMini, { firstLine: Qt.rect(100, 10, 200, 16), lastLine: Qt.rect(100, 40, 200, 16) })
        var m = make(miniC, { controller: c })
        var bar = findByName(m, "annot-minibar")
        verify(bar.y > 56)
    }

    function test_minibar_stays_inside_the_canvas() {
        var c = make(fakeMini, { firstLine: Qt.rect(590, 480, 200, 16), lastLine: Qt.rect(590, 480, 200, 16) })
        var m = make(miniC, { controller: c })
        var bar = findByName(m, "annot-minibar")
        verify(bar.x + bar.width <= 600)
        verify(bar.y + bar.height <= 500)
    }

    function test_inline_editor_commit_and_cancel() {
        var c = make(fakeEditors, {})
        var e = make(editorsC, { controller: c })
        var ed = findByName(e, "annot-inline-edit")
        verify(!findByName(e, "annot-inline-box").visible)
        c.inlineText = "start"
        c.inlineActive = true
        c.inlineChanged()
        verify(findByName(e, "annot-inline-box").visible)
        compare(ed.text, "start")
        verify(ed.activeFocus)
        ed.text = "typed"
        compare(c.inlineText, "typed")
        keyClick(Qt.Key_Return, Qt.ControlModifier)
        compare(c.log[c.log.length - 1], "commitInline")
        c.inlineActive = true
        c.inlineChanged()
        keyClick(Qt.Key_Escape)
        compare(c.log[c.log.length - 1], "cancelInline")
    }

    function test_note_popup_edit_and_save() {
        var c = make(fakeEditors, {})
        var e = make(editorsC, { controller: c })
        c.noteText = "old"
        c.noteActive = true
        c.noteChanged()
        var ed = null
        tryVerify(function () { ed = findByName(e.Overlay ? e.Overlay.overlay : tc.Window.window.contentItem, "annot-note-edit"); return ed !== null && ed.visible })
        compare(ed.text, "old")
        ed.text = "new text"
        compare(c.noteText, "new text")
        keyClick(Qt.Key_Return, Qt.ControlModifier)
        compare(c.log[c.log.length - 1], "commitNote:new text")
    }
}

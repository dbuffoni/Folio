import QtQuick
import QtTest
import Folio.Ui

// Component tests of the view area's QML with fake controllers (FR-VIEW-02 thumbnails, FR-VIEW-04 find bar, FR-VIEW-09 print options).
TestCase {
    id: tc
    name: "View"
    when: windowShown
    width: 400; height: 500
    visible: true

    QtObject {
        id: fakeFind
        property bool barVisible: true
        property string query: ""
        property bool caseSensitive: false
        property bool wholeWord: false
        property string status: ""
        property int hitCount: 0
        property bool searching: false
        property var log: []
        signal focusRequested()
        function typed(t) { query = t; log.push("typed:" + t) }
        function submit(back) { log.push(back ? "prev" : "enter") }
        function next() { log.push("next") }
        function previous() { log.push("prev") }
        function closeBar() { barVisible = false; log.push("close") }
    }
    Component { id: findComp; ViewFindBar { width: 400; height: 300; controller: fakeFind } }

    ListModel { id: fakeThumbs; Component.onCompleted: { for (var i = 0; i < 300; ++i) append({ number: i + 1, aspect: 1.414, source: "" }) } }
    QtObject {
        id: fakeThumbCtl
        property var model: fakeThumbs
        property int current: 0
        property var activated: []
        function activate(row) { activated.push(row); current = row }
        function step(d) { current = Math.max(0, Math.min(299, current + d)) }
    }
    Component { id: thumbComp; ViewThumbPanel { width: 200; height: 400; controller: fakeThumbCtl } }
    Component { id: printComp; ViewPrintDialog { } }

    function test_find_bar_actions() {   // FR-VIEW-04
        fakeFind.barVisible = true; fakeFind.log = []
        var bar = createTemporaryObject(findComp, tc)
        verify(bar)
        var next = findChild(bar, "find-next"); var prev = findChild(bar, "find-prev"); var close = findChild(bar, "find-close")
        verify(next && prev && close)
        mouseClick(next); mouseClick(prev)
        compare(fakeFind.log.slice(0, 2), ["next", "prev"])
        var input = findChild(bar, "find-input")
        input.forceActiveFocus()
        keyClick("a"); keyClick("b")
        compare(fakeFind.query, "ab")
        keyClick(Qt.Key_Return)
        verify(fakeFind.log.indexOf("enter") >= 0)
        keyClick(Qt.Key_Escape)
        compare(fakeFind.barVisible, false)
    }

    function test_thumbnails_virtualised() {   // FR-VIEW-02: only visible rows exist in a 300 page list
        var panel = createTemporaryObject(thumbComp, tc)
        verify(panel)
        var list = findChild(panel, "thumb-list")
        verify(list)
        verify(list.contentHeight > 300 * 150)
        verify(list.count === 300)
        var n = 0
        for (var i = 0; i < list.contentItem.children.length; ++i) if (list.contentItem.children[i].objectName.indexOf("thumb-") === 0) n++
        verify(n < 20, "rows instantiated: " + n)
    }

    function test_thumbnail_keyboard_and_click() {
        fakeThumbCtl.current = 0; fakeThumbCtl.activated = []
        var panel = createTemporaryObject(thumbComp, tc)
        var list = findChild(panel, "thumb-list")
        list.forceActiveFocus()
        keyClick(Qt.Key_Down); keyClick(Qt.Key_Down)
        compare(fakeThumbCtl.current, 2)
        keyClick(Qt.Key_Up)
        compare(fakeThumbCtl.current, 1)
        keyClick(Qt.Key_End)
        compare(fakeThumbCtl.current, 299)
        keyClick(Qt.Key_Home)
        compare(fakeThumbCtl.current, 0)
        mouseClick(list, 100, 120)
        compare(fakeThumbCtl.activated[fakeThumbCtl.activated.length - 1], 0)
    }

    function test_print_dialog_loads_and_reports_scale() {   // FR-VIEW-09 (regression: `scale` is a final Item property)
        var d = createTemporaryObject(printComp, tc, { scaling: "actual" })
        verify(d)
        compare(d.result.scale, "actual")
        var combo = findChild(d.contentItem, "print-scale")
        verify(combo)
        compare(combo.currentIndex, 1)
    }
}

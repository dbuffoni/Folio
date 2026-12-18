import QtQuick
import QtTest
import Folio.Ui

// Fill & Sign QML components with fake controllers (FR-STM-02 ink colour, FR-FRM-10 auto-fill panel, FR-FRM-20 profile dialog).
TestCase {
    id: tc
    name: "FillSign"
    when: windowShown
    width: 400; height: 600
    visible: true

    QtObject {
        id: fakeAuto
        property string status: "1 field(s) matched."
        property bool canApply: true
        property bool hasProfile: true
        property var calls: []
        function scan() { calls.push("scan") }
        function apply() { calls.push("apply") }
        function editProfile() { calls.push("profile") }
        function setUse(i, on) { calls.push("use" + i + on) }
        function setValue(i, v) { calls.push("value" + i + v) }
    }
    ListModel { id: rows; ListElement { use: true; field: "Your full name"; value: "Ada Lovelace"; confidence: "100%"; level: "high"; isCheck: false } }

    Component { id: ink; FillInkRow { } }
    Component { id: autofill; FillAutofillPanel { width: 300; height: 500 } }

    function test_ink_swatch_sets_colour() {
        var r = createTemporaryObject(ink, tc, { color: "#111111" })
        verify(r)
        var blue = null
        for (var i = 0; i < r.children.length; ++i) if (r.children[i].objectName === "sig-ink-blue") blue = r.children[i]
        verify(blue)
        mouseClick(blue)
        compare(r.color, "#0028a0")
    }
    function test_autofill_buttons_call_controller() {
        var p = createTemporaryObject(autofill, tc, { controller: fakeAuto })
        verify(p)
        var scan = findChild(p, "autofill-scan"), apply = findChild(p, "autofill-apply"), prof = findChild(p, "autofill-profile")
        verify(scan && apply && prof)
        mouseClick(scan); mouseClick(apply); mouseClick(prof)
        compare(fakeAuto.calls.join(","), "scan,apply,profile")
        fakeAuto.canApply = false
        verify(!apply.enabled)
        fakeAuto.canApply = true
    }
    function test_autofill_status_text() {
        var p = createTemporaryObject(autofill, tc, { controller: fakeAuto })
        compare(findChild(p, "autofill-status").text, "1 field(s) matched.")
    }
}

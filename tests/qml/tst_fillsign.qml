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
        property string source: "local"
        property string aiNotice: ""
        property bool aiReady: true
        property bool busy: false
        property var profileNames: ["Home"]
        property int profileIndex: 0
        property int useCount: 1
        property var calls: []
        property bool allPages: false
        property int pageCount: 3
        function run() { calls.push("run") }
        function scan() { calls.push("scan") }
        function smartScan() { calls.push("smart") }
        function aiSettings() { calls.push("aisettings") }
        function selectAll(on) { calls.push("all" + on) }
        function selectProfile(i) { calls.push("select" + i) }
        function reanalyse() { calls.push("reanalyse") }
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
    function test_autofill_runs_only_when_pressed_and_buttons_call_controller() {   // FR-AIF-xx cards 336/342: the local match starts on the Auto-fill press, never when the panel opens
        fakeAuto.calls = []
        var p = createTemporaryObject(autofill, tc, { controller: fakeAuto })
        verify(p)
        compare(fakeAuto.calls.join(","), "")
        verify(!findChild(p, "autofill-scan"))
        verify(findChild(p, "autofill-all-pages").visible)
        var apply = findChild(p, "autofill-apply"), edit = findChild(p, "autofill-edit-profile"), again = findChild(p, "autofill-again")
        verify(apply && edit && again)
        mouseClick(findChild(p, "autofill-run")); mouseClick(again); mouseClick(apply); mouseClick(edit)
        compare(fakeAuto.calls.join(","), "run,run,apply,profile")
        fakeAuto.useCount = 0
        verify(!apply.enabled)
        fakeAuto.useCount = 1
    }
    function test_autofill_ai_notice_only_when_poor() {
        fakeAuto.aiNotice = ""
        var p = createTemporaryObject(autofill, tc, { controller: fakeAuto })
        verify(!findChild(p, "autofill-ai-notice").visible)
        fakeAuto.aiNotice = "Few values found. An AI model can read the form and find more."
        var n = findChild(p, "autofill-ai-notice")
        verify(n.visible)
        fakeAuto.calls = []
        wait(100)
        mouseClick(findChild(p, "autofill-smart"))
        compare(fakeAuto.calls.join(","), "smart")
        fakeAuto.aiReady = false
        verify(findChild(p, "autofill-ai").visible)
        fakeAuto.aiReady = true; fakeAuto.aiNotice = ""
    }
    function test_autofill_no_profile_offers_only_create() {
        fakeAuto.hasProfile = false
        var p = createTemporaryObject(autofill, tc, { controller: fakeAuto })
        verify(findChild(p, "autofill-profile").visible)
        verify(!findChild(p, "autofill-apply").visible)
        fakeAuto.hasProfile = true
    }
    function test_autofill_status_text() {
        var p = createTemporaryObject(autofill, tc, { controller: fakeAuto })
        compare(findChild(p, "autofill-status").text, "1 field(s) matched.")
    }
}

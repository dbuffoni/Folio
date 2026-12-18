import QtQuick
import QtTest
import Folio.Ui

// Edit area components against fake controllers (FR-EDT-01..11).
TestCase {
    id: tc
    name: "Edit"
    when: windowShown
    width: 600; height: 500
    visible: true

    Component { id: colourC; EditColorField { width: 260 } }

    Component { id: fakeInspector; EditInspector { width: 300; height: 500; controller: QtObject { property int kind: 1; property int fontMode: 0; property bool bold: false; property bool italic: false; property double size: 0
        property color color: "#000000"; property bool colorSet: false; property bool addAsFreeText: false; property string badge: "Helvetica, 12.0 pt"; property bool hasImageSelection: false; property bool editorOverflow: false
        function resetColor() {} } } }

    function test_inspector_loads() {
        var c = Qt.createComponent("qrc:/qt/qml/Folio/Ui/edit/EditInspector.qml")
        console.log("status", c.status, c.errorString())
        verify(c.status === Component.Ready)
        var f = createTemporaryObject(fakeInspector, tc)
        verify(f)
    }
    function test_colour_field_hex_and_presets() {
        var f = createTemporaryObject(colourC, tc)
        verify(f)
        var picks = 0
        f.picked.connect(function () { picks++ })
        f.setHex("#ff0000")
        compare(f.value.toString(), "#ff0000")
        compare(picks, 1)
        f.setHex("nonsense")
        compare(f.value.toString(), "#ff0000")
        compare(picks, 1)
    }
}

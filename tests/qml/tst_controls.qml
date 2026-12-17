import QtQuick
import QtTest
import Folio.Ui

// Component-level tests of the shared controls. Panels of a feature get their own tst_<area>.qml next to this file.
TestCase {
    id: tc
    name: "Controls"
    when: windowShown
    width: 400; height: 300
    visible: true

    Component { id: btn; FButton { text: "Hello"; iconName: "eye" } }
    Component { id: primaryBtn; FButton { text: "Save"; primary: true } }

    function test_button_click() {
        var b = createTemporaryObject(btn, tc)
        verify(b)
        var clicks = 0
        b.clicked.connect(function () { clicks++ })
        mouseClick(b)
        compare(clicks, 1)
        b.enabled = false
        mouseClick(b)
        compare(clicks, 1)
    }
    function test_button_label_hides() {
        var b = createTemporaryObject(btn, tc)
        verify(b.hasLabel)
        b.showText = false
        verify(!b.hasLabel)
        verify(b.width < 60)
    }
    function test_primary_button_text_contrasts() {
        var b = createTemporaryObject(primaryBtn, tc)
        verify(b.fg.hslLightness > 0.9 || Theme.dark)
        verify(b.fg.toString() !== Theme.text.toString())
    }
}

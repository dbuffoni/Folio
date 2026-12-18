import QtQuick
import QtTest
import Folio.Ui

// FR-ORG-01/02: toolbar widgets of the Organise area against a fake controller.
TestCase {
    id: tc
    name: "Organise"
    when: windowShown
    width: 400; height: 200
    visible: true

    QtObject { id: fake; property string countText: "3 of 12 selected"; property int minThumb: 80; property int maxThumb: 320; property int thumbSize: 150 }
    Component { id: countC; OrganiseCount { controller: fake } }
    Component { id: zoomC; OrganiseZoom { controller: fake } }

    function test_count_text_follows_controller() {                // FR-ORG-02
        var c = createTemporaryObject(countC, tc)
        verify(c)
        var t = findChild(c, "organise-count")
        compare(t.text, "3 of 12 selected")
        fake.countText = "12 pages"
        compare(t.text, "12 pages")
        verify(c.implicitWidth > 20)
    }
    function test_zoom_slider_writes_thumb_size() {                // FR-ORG-01
        var z = createTemporaryObject(zoomC, tc)
        verify(z)
        var s = findChild(z, "organise-size")
        verify(s)
        compare(s.from, 80); compare(s.to, 320)
        compare(s.value, 150)
        mouseClick(s, s.width - 2, s.height / 2)
        verify(fake.thumbSize > 250)
        mouseClick(s, 2, s.height / 2)
        verify(fake.thumbSize < 120)
    }
}

import QtQuick
import QtQuick.Layouts
import Folio.Ui

// Help > Tutorial (also shown on first start): six slides with Back / Next / Skip. Prop: slides [{icon, title, body, tags}].
FDialog {
    id: root
    objectName: "tutorial"
    property var slides: []
    property int index: 0
    readonly property int count: slides.length
    readonly property bool last: index + 1 >= count
    readonly property var slide: slides.length ? slides[Math.min(index, slides.length - 1)] : ({ icon: "", title: "", body: "", tags: [] })
    function next() { if (last) accept(); else index++ }
    function back() { if (index > 0) index-- }
    title: ""
    dialogWidth: 560
    acceptText: last ? qsTr("Done") : qsTr("Next")
    showReject: false
    handleAccept: true                       // the accept button advances instead of closing until the last slide
    onAcceptRequested: next()
    Shortcut { sequence: "Right"; enabled: root.visible; onActivated: if (!root.last) root.index++ }
    Shortcut { sequence: "Left"; enabled: root.visible; onActivated: root.back() }

    footerExtra: [
        FButton { objectName: "tutorial-skip"; text: qsTr("Skip"); visible: !root.last; onClicked: root.reject() },
        FButton { objectName: "tutorial-back"; text: qsTr("Back"); outlined: true; enabled: root.index > 0; onClicked: root.back() }
    ]

    ColumnLayout {
        Layout.fillWidth: true; Layout.topMargin: Theme.s4; spacing: Theme.s3
        Rectangle {
            Layout.alignment: Qt.AlignHCenter; width: 96; height: 96; radius: 28; color: Theme.accentSoft
            Icon { anchors.centerIn: parent; name: root.slide.icon; size: 48; color: Theme.accent }
        }
        Text {
            objectName: "slide-title"
            Layout.fillWidth: true; Layout.topMargin: Theme.s3
            horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
            text: root.slide.title; color: Theme.text; font.pixelSize: Theme.fontTitle; font.weight: Font.DemiBold
        }
        Text {
            Layout.fillWidth: true; Layout.minimumHeight: 84
            horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
            text: root.slide.body; color: Theme.text; font.pixelSize: Theme.fontLarge - 1; lineHeight: 1.15
        }
        Flow {
            Layout.alignment: Qt.AlignHCenter; Layout.maximumWidth: parent.width; spacing: Theme.s2
            Repeater {
                model: root.slide.tags
                delegate: Rectangle {
                    required property string modelData
                    implicitWidth: tagText.implicitWidth + 20; implicitHeight: 24; radius: 12; color: Theme.surfaceAlt
                    Text { id: tagText; anchors.centerIn: parent; text: modelData; color: Theme.textMuted; font.pixelSize: Theme.fontSmall }
                }
            }
        }
        Row {
            objectName: "tutorial-dots"
            Layout.alignment: Qt.AlignHCenter; Layout.topMargin: Theme.s2; spacing: 8
            Accessible.name: qsTr("Slide %1 of %2").arg(root.index + 1).arg(root.count)
            Repeater {
                model: root.count
                delegate: Rectangle { required property int index; width: index === root.index ? 20 : 8; height: 8; radius: 4; color: index === root.index ? Theme.accent : Theme.borderStrong
                    Behavior on width { NumberAnimation { duration: 120 } } }
            }
        }
    }
}

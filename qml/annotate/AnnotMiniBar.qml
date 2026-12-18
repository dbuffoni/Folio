import QtQuick
import QtQuick.Layouts
import Folio.Ui

// Floating bar over a text selection: highlight / underline / strikethrough / squiggly / highlight and comment.
Item {
    id: root
    property var view
    property var page
    property var controller
    readonly property bool ready: controller !== null && controller !== undefined

    Rectangle {
        id: bar
        objectName: "annot-minibar"
        visible: root.ready && root.controller.shown
        width: row.implicitWidth + 2 * Theme.s1 + 2
        height: Theme.controlHeight + 2 * Theme.s1 + 2
        radius: Theme.radius
        color: Theme.surface
        border.width: 1; border.color: Theme.borderStrong
        readonly property rect first: root.ready ? root.controller.firstLine : Qt.rect(0, 0, 0, 0)
        readonly property rect last: root.ready ? root.controller.lastLine : Qt.rect(0, 0, 0, 0)
        readonly property bool above: first.y - height - 6 >= 4
        x: Math.max(4, Math.min(first.x, root.width - width - 4))
        y: Math.max(4, Math.min(above ? first.y - height - 6 : last.y + last.height + 6, root.height - height - 4))
        RowLayout {
            id: row
            anchors.centerIn: parent
            spacing: 2
            Repeater {
                model: [
                    { n: "mini-highlight", i: "highlighter", t: qsTr("Highlight") },
                    { n: "mini-underline", i: "underline", t: qsTr("Underline") },
                    { n: "mini-strike", i: "strikethrough", t: qsTr("Strikethrough") },
                    { n: "mini-squiggly", i: "waves", t: qsTr("Squiggly underline") }
                ]
                delegate: FButton {
                    required property var modelData
                    required property int index
                    objectName: modelData.n
                    iconName: modelData.i; text: modelData.t; showText: false; tip: modelData.t
                    onClicked: root.controller.apply(index)
                }
            }
            Rectangle { width: 1; Layout.preferredHeight: 20; color: Theme.border }
            FButton {
                objectName: "mini-comment"
                iconName: "message-square"; text: qsTr("Highlight and comment"); showText: false; tip: qsTr("Highlight and comment")
                onClicked: root.controller.highlightAndComment()
            }
        }
    }
}

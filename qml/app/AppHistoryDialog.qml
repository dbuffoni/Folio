import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Edit > History (FR-APP-05): every undo step of the document. Pick a state and "Go to this state" undoes or redoes up to it.
// Props: steps [string] (oldest first, undo steps then redo steps), position (number of steps currently applied).
FDialog {
    id: root
    objectName: "history-dialog"
    property var steps: []
    property int position: 0
    property int target: position
    title: qsTr("History")
    acceptText: qsTr("Go to this state")
    acceptEnabled: target !== position
    result: ({ "target": target })
    dialogWidth: 460
    readonly property var rows: [qsTr("Original document")].concat(steps)

    Text {
        Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.textMuted; font.pixelSize: Theme.fontSmall
        text: qsTr("Steps above the highlighted one were undone; choose any row to return to that state.")
    }
    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: Math.max(160, Math.min(360, (root.parent ? root.parent.height : 600) - 300))
        radius: Theme.radiusSmall; color: Theme.surface; border.width: 1; border.color: Theme.border; clip: true
        ListView {
            id: list
            objectName: "history-list"
            anchors.fill: parent; anchors.margins: 1
            clip: true
            model: root.rows
            currentIndex: root.target
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: FScrollBar { }
            Component.onCompleted: positionViewAtIndex(root.target, ListView.Contain)
            delegate: Rectangle {
                required property var modelData
                required property int index
                objectName: "history-row-" + index
                width: list.width; height: 34
                color: index === root.target ? Theme.accentSoft : (ma.containsMouse ? Theme.hover : "transparent")
                RowLayout {
                    anchors.fill: parent; anchors.leftMargin: Theme.s3; anchors.rightMargin: Theme.s3; spacing: Theme.s3
                    Icon { name: index === root.position ? "circle-check" : (index > root.position ? "redo-2" : "undo-2"); size: 14
                           color: index === root.position ? Theme.accent : Theme.textMuted }
                    Text { text: modelData; Layout.fillWidth: true; elide: Text.ElideRight; font.pixelSize: Theme.fontSize
                           color: index > root.position ? Theme.textMuted : Theme.text; font.italic: index > root.position }
                    Text { visible: index === root.position; text: qsTr("current"); color: Theme.textMuted; font.pixelSize: Theme.fontSmall }
                }
                MouseArea { id: ma; anchors.fill: parent; hoverEnabled: true; onClicked: root.target = index; onDoubleClicked: { root.target = index; root.activate() } }
            }
        }
    }
}

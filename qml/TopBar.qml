import QtQuick
import Folio.Ui

// The single top bar: mode switcher on the left (the active mode is expanded with its name, the others are
// icons), the active mode's tools right after it, then undo / redo / find / Save at the right edge.
Rectangle {
    id: root
    implicitHeight: Theme.modeBarHeight
    color: Theme.surface
    readonly property var tools: shell.toolbarFor(shell.mode)

    Row {
        id: modes
        x: Theme.s3
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2
        Repeater {
            model: 5
            delegate: FButton {
                required property int index
                objectName: "mode-" + ["view", "organise", "annotate", "fillsign", "edit"][index]
                text: shell.modeName(index); iconName: shell.modeIcon(index)
                checkable: true; checked: shell.mode === index
                showText: shell.mode === index
                readonly property bool blocked: index > 0 && shell.current !== null && shell.current !== undefined && !shell.current.editAllowed
                enabled: !blocked
                tip: blocked ? qsTr("The owner of this file does not allow changes")
                             : shell.modeName(index) + "  (Alt+" + (index + 1) + ")"
                onClicked: shell.mode = index
            }
        }
    }
    Rectangle {
        id: sep
        visible: root.tools !== null && root.tools.count > 0
        anchors.left: modes.right; anchors.leftMargin: Theme.s2
        anchors.verticalCenter: parent.verticalCenter
        width: 1; height: 24; color: Theme.border
    }
    ActionBar {
        id: tools
        objectName: "toolbar"
        bare: true
        leftPad: Theme.s2
        model: root.tools
        visible: sep.visible
        anchors.left: sep.right
        anchors.right: right.left; anchors.rightMargin: Theme.s2
        anchors.top: parent.top; anchors.bottom: parent.bottom
    }
    ActionBarRight {
        id: right
        anchors.right: parent.right; anchors.rightMargin: Theme.s3
        anchors.verticalCenter: parent.verticalCenter
        model: shell.modeBar
        compact: root.width < 1100
    }
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
}

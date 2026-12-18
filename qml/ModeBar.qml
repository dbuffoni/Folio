import QtQuick
import QtQuick.Controls
import Folio.Ui

// Mode switcher (View / Organise / Annotate / Fill & Sign / Edit) on the left; undo, redo and Save on the right.
Rectangle {
    id: root
    implicitHeight: Theme.modeBarHeight
    color: Theme.surface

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
                showText: root.width > 760
                readonly property bool blocked: index > 0 && shell.current !== null && shell.current !== undefined && !shell.current.editAllowed
                enabled: !blocked
                tip: blocked ? qsTr("The owner of this file does not allow changes") : shell.modeName(index)
                onClicked: shell.mode = index
            }
        }
    }
    ActionBarRight {
        anchors.right: parent.right; anchors.rightMargin: Theme.s3
        anchors.verticalCenter: parent.verticalCenter
        model: shell.modeBar
        compact: root.width < 900
    }
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
}

import QtQuick
import QtQuick.Controls
import Folio.Ui

// The single top bar: mode switcher on the left (the active mode is expanded with its name, the others are
// icons), the active mode's tools right after it, then undo / redo / find / Save at the right edge.
Rectangle {
    id: root
    implicitHeight: Theme.modeBarHeight
    color: Theme.surface
    readonly property var tools: shell.toolbarFor(shell.mode)
    // below 900 px only the active mode is shown, as one button that opens the list of modes (the tools get the room);
    // six modes with the active one expanded need about 600 px, and the tools of Fill & Sign and Edit form need the rest
    readonly property bool narrow: width < 900
    function modeBlocked(i) { return i > 0 && shell.current !== null && shell.current !== undefined && !shell.current.editAllowed }

    Row {
        id: modes
        x: Theme.s3
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2
        visible: !root.narrow
        Repeater {
            model: shell.modeCount
            delegate: FButton {
                required property int index
                objectName: "mode-" + shell.modeKey(index)
                text: shell.modeName(index); iconName: shell.modeIcon(index)
                checkable: true; checked: shell.mode === index
                showText: shell.mode === index
                readonly property bool blocked: index > 0 && shell.current !== null && shell.current !== undefined && !shell.current.editAllowed
                enabled: !blocked
                tip: blocked ? qsTr("The owner of this file does not allow changes")
                             : shell.modeName(index) + "  (Alt+" + (index + 1) + ")"
                // a checkable button flips `checked` itself on every click, which breaks the binding: the selected mode
                // went grey (or flashed) when it was clicked again. The state belongs to the shell, so put it back.
                onClicked: {
                    shell.mode = index
                    checked = Qt.binding(function () { return shell.mode === index })
                }
            }
        }
    }
    FButton {
        id: modeMenuButton
        objectName: "mode-menu"
        visible: root.narrow
        x: Theme.s3
        anchors.verticalCenter: parent.verticalCenter
        text: shell.modeName(shell.mode); iconName: shell.modeIcon(shell.mode)
        showText: true; hasMenu: true
        tip: qsTr("Switch mode")
        onClicked: modePopup.opened ? modePopup.close() : modePopup.open()
        Popup {
            id: modePopup
            objectName: "mode-popup"
            y: parent.height + 4
            padding: 6
            closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
            background: Rectangle { color: Theme.surface; border.color: Theme.border; radius: Theme.radius }
            contentItem: Column {
                Repeater {
                    model: shell.modeCount
                    delegate: MenuRow {
                        required property int index
                        objectName: "mode-menu-" + shell.modeKey(index)
                        width: 200
                        text: shell.modeName(index); iconName: shell.modeIcon(index)
                        shortcut: "Alt+" + (index + 1)
                        checkable: true; checked: shell.mode === index
                        enabled: !root.modeBlocked(index)
                        onActivated: {
                            shell.mode = index; modePopup.close()
                            checked = Qt.binding(function () { return shell.mode === index })
                        }
                    }
                }
            }
        }
    }
    Rectangle {
        id: sep
        visible: root.tools !== null && root.tools.count > 0
        anchors.left: root.narrow ? modeMenuButton.right : modes.right; anchors.leftMargin: Theme.s2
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

import QtQuick
import QtQuick.Controls
import Folio.Ui

// A round colour chip. `current` draws the accent ring; `none` draws the "no colour" slash.
AbstractButton {
    id: root
    property color swatch: "transparent"
    property bool current: false
    property bool none: false
    property int diameter: 24
    implicitWidth: diameter + 6
    implicitHeight: diameter + 6
    padding: 0
    hoverEnabled: true
    focusPolicy: Qt.TabFocus
    Accessible.name: text
    ToolTip.visible: hovered && text !== ""
    ToolTip.delay: 500
    ToolTip.text: text
    contentItem: Item {}
    background: Item {
        Rectangle {
            anchors.centerIn: parent
            width: root.diameter + 6; height: width; radius: width / 2
            color: "transparent"
            border.width: 2; border.color: Theme.accent
            visible: root.current || root.visualFocus
        }
        Rectangle {
            anchors.centerIn: parent
            width: root.diameter; height: width; radius: width / 2
            color: root.none ? Theme.surface : root.swatch
            border.width: 1; border.color: root.hovered ? Theme.textMuted : Theme.borderStrong
            Rectangle { visible: root.none; anchors.centerIn: parent; width: parent.width * 0.9; height: 2; rotation: -45; color: Theme.danger }
        }
    }
}

import QtQuick
import QtQuick.Controls
import Folio.Ui

AbstractButton {
    id: root
    property string iconName
    property string shortcut
    property bool submenu: false
    property bool itemVisible: true
    property bool current: false              // keyboard selection
    signal activated()
    visible: itemVisible
    height: itemVisible ? 32 : 0
    // natural width: icon + label + gap + shortcut/chevron + paddings, so a menu can size itself to its widest row
    implicitWidth: 8 + 18 + 10 + lbl.implicitWidth + 24 + (submenu ? 14 : sc.implicitWidth) + 8 + 10
    hoverEnabled: true
    onClicked: if (!submenu) activated(); else activated()
    background: Rectangle {
        radius: Theme.radiusSmall
        color: (root.hovered || root.current) && root.enabled ? Theme.hover : "transparent"
    }
    contentItem: Row {
        spacing: 10
        leftPadding: 8
        rightPadding: 8
        Item {
            width: 18; height: parent.height
            Icon { anchors.centerIn: parent; name: root.checkable && root.checked ? "check" : root.iconName; size: 16
                color: root.enabled ? (root.checked ? Theme.accent : Theme.text) : Theme.textDisabled }
        }
        Text {
            id: lbl
            anchors.verticalCenter: parent.verticalCenter
            width: root.width - 16 - 18 - 20 - sc.implicitWidth - 20
            text: root.text
            elide: Text.ElideRight
            font.pixelSize: Theme.fontSize
            color: root.enabled ? Theme.text : Theme.textDisabled
        }
        Text { id: sc; anchors.verticalCenter: parent.verticalCenter; text: root.shortcut; color: Theme.textMuted; font.pixelSize: Theme.fontSmall; visible: !root.submenu }
        Icon { anchors.verticalCenter: parent.verticalCenter; visible: root.submenu; name: "chevron-right"; size: 14; color: Theme.textMuted }
    }
}

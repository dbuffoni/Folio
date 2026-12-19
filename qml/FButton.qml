import QtQuick
import QtQuick.Controls
import Folio.Ui

// The one button. Variants: default (quiet), `primary` (filled accent), `outlined`. Optional icon, optional label.
AbstractButton {
    id: root
    property string iconName
    property bool primary: false
    property bool outlined: false
    property bool showText: true
    property bool danger: false
    property int iconSize: Theme.icon
    property string tip
    property bool tipEnabled: true            // false: never show the tooltip (e.g. while the button's own menu is open)
    property bool hasMenu: false
    readonly property bool hasLabel: showText && text !== ""
    implicitHeight: Theme.controlHeight
    implicitWidth: Math.max(hasLabel ? 0 : Theme.controlHeight, row.implicitWidth + (hasLabel ? 24 : 0))
    padding: 0
    hoverEnabled: true
    focusPolicy: Qt.TabFocus
    Accessible.name: text !== "" ? text : tip
    ToolTip.visible: tipEnabled && hovered && (tip !== "" ? true : (!hasLabel && text !== "")) && !pressed
    ToolTip.delay: 600
    ToolTip.text: tip !== "" ? tip : text

    readonly property color fg: !enabled ? Theme.textDisabled : primary ? Theme.accentText : danger ? Theme.danger : checked ? Theme.accent : Theme.text

    background: Rectangle {
        radius: Theme.radiusSmall
        color: !root.enabled ? (root.primary ? Theme.surfaceAlt : "transparent")
             : root.primary ? (root.down ? Theme.mix(Theme.accent, "black", 0.2) : root.hovered ? Theme.mix(Theme.accent, "black", 0.1) : Theme.accent)
             : root.checked ? Theme.accentSoft
             : root.down ? Theme.pressed : root.hovered ? Theme.hover : "transparent"
        border.width: root.outlined || root.visualFocus ? 1 : 0
        border.color: root.visualFocus ? Theme.accent : Theme.borderStrong
    }
    contentItem: Item {
      implicitWidth: row.implicitWidth; implicitHeight: row.implicitHeight
      Row {
        id: row
        spacing: 7
        anchors.centerIn: parent
        Icon { visible: root.iconName !== ""; name: root.iconName; color: root.fg; size: root.iconSize; anchors.verticalCenter: parent.verticalCenter }
        Text {
            visible: root.hasLabel
            text: root.text
            color: root.fg
            font.pixelSize: Theme.fontSize
            font.weight: root.primary ? Font.DemiBold : Font.Medium
            anchors.verticalCenter: parent.verticalCenter
            elide: Text.ElideRight
        }
        Icon { visible: root.hasMenu; name: "chevron-down"; color: root.fg; size: 14; anchors.verticalCenter: parent.verticalCenter }
      }
    }
}

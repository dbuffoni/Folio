import QtQuick
import QtQuick.Controls

TextField {
    id: root
    property bool invalid: false
    implicitHeight: Theme.controlHeight
    color: enabled ? Theme.text : Theme.textDisabled
    placeholderTextColor: Theme.textMuted
    selectionColor: Theme.accentSoft
    selectedTextColor: Theme.text
    font.pixelSize: Theme.fontSize
    selectByMouse: true
    leftPadding: 10; rightPadding: 10
    background: Rectangle {
        radius: Theme.radiusSmall
        color: root.activeFocus ? Theme.surface : Theme.surfaceAlt
        border.width: 1
        border.color: root.invalid ? Theme.danger : root.activeFocus ? Theme.accent : Theme.border
    }
}

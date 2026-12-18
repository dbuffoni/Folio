import QtQuick
import QtQuick.Controls

SpinBox {
    id: root
    implicitHeight: Theme.controlHeight
    implicitWidth: 110
    editable: true
    font.pixelSize: Theme.fontSize
    contentItem: TextInput {
        text: root.textFromValue(root.value, root.locale)
        font: root.font; color: Theme.text; selectByMouse: true
        horizontalAlignment: Qt.AlignHCenter; verticalAlignment: Qt.AlignVCenter
        readOnly: !root.editable; validator: root.validator; inputMethodHints: Qt.ImhFormattedNumbersOnly
    }
    up.indicator: Item { x: root.width - width; width: 30; height: root.height
        Icon { anchors.centerIn: parent; name: "plus"; size: 14; color: root.up.pressed ? Theme.accent : Theme.textMuted } }
    down.indicator: Item { x: 0; width: 30; height: root.height
        Icon { anchors.centerIn: parent; name: "minus"; size: 14; color: root.down.pressed ? Theme.accent : Theme.textMuted } }
    background: Rectangle { radius: Theme.radiusSmall; color: Theme.surface; border.width: 1; border.color: root.activeFocus ? Theme.accent : Theme.border }
}

import QtQuick
import QtQuick.Controls

RadioButton {
    id: root
    spacing: 8
    padding: 0
    implicitHeight: 28
    font.pixelSize: Theme.fontSize
    indicator: Rectangle {
        x: 0; y: (root.height - height) / 2
        width: 18; height: 18; radius: 9
        color: Theme.surface
        border.width: root.checked ? 5 : 1; border.color: root.checked ? Theme.accent : Theme.borderStrong
        opacity: root.enabled ? 1 : 0.5
    }
    contentItem: Text {
        leftPadding: 26
        text: root.text; font: root.font; color: root.enabled ? Theme.text : Theme.textDisabled
        verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight
    }
}

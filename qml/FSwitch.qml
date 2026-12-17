import QtQuick
import QtQuick.Controls

Switch {
    id: root
    padding: 0
    implicitHeight: 28
    font.pixelSize: Theme.fontSize
    indicator: Rectangle {
        x: 0; y: (root.height - height) / 2; width: 34; height: 20; radius: 10
        color: root.checked ? Theme.accent : Theme.borderStrong
        Rectangle { x: root.checked ? parent.width - width - 2 : 2; y: 2; width: 16; height: 16; radius: 8; color: root.checked ? Theme.accentText : Theme.surface
            Behavior on x { NumberAnimation { duration: 90 } } }
    }
    contentItem: Text { leftPadding: 44; text: root.text; font: root.font; color: root.enabled ? Theme.text : Theme.textDisabled; verticalAlignment: Text.AlignVCenter }
}

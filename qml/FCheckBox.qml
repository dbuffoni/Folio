import QtQuick
import QtQuick.Controls

CheckBox {
    id: root
    spacing: 8
    padding: 0
    implicitHeight: Math.max(28, contentItem.implicitHeight)
    implicitWidth: text === "" ? 18 : Math.min(360, contentItem.implicitWidth + 4)    // capped: a long label wraps instead of widening its dialog
    font.pixelSize: Theme.fontSize
    indicator: Rectangle {
        x: 0; y: (root.height - height) / 2
        width: 18; height: 18; radius: 5
        color: root.checked ? Theme.accent : Theme.surface
        border.width: 1; border.color: root.checked ? Theme.accent : (root.activeFocus ? Theme.accent : Theme.borderStrong)
        opacity: root.enabled ? 1 : 0.5
        Icon { anchors.centerIn: parent; visible: root.checked; name: "check"; size: 13; color: Theme.accentText; strokeWidth: 2.6 }
    }
    contentItem: Text {
        leftPadding: 26
        text: root.text; font: root.font; color: root.enabled ? Theme.text : Theme.textDisabled
        verticalAlignment: Text.AlignVCenter; wrapMode: Text.Wrap       // long labels wrap instead of widening the dialog
    }
}

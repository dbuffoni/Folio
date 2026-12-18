import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

FDialog {
    id: root
    property string label
    property string text
    property bool password: false
    result: ({ text: field.text })
    onOpened: { field.forceActiveFocus(); field.selectAll() }
    Text { text: root.label; Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.text; font.pixelSize: Theme.fontSize }
    TextField {
        id: field
        objectName: "input-field"
        Layout.fillWidth: true; Layout.preferredHeight: 36
        text: root.text
        echoMode: root.password ? TextInput.Password : TextInput.Normal
        color: Theme.text; font.pixelSize: Theme.fontSize; selectByMouse: true
        background: Rectangle { radius: Theme.radiusSmall; color: Theme.surfaceAlt; border.width: 1; border.color: field.activeFocus ? Theme.accent : Theme.border }
        onAccepted: root.accept()
    }
}

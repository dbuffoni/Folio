import QtQuick
import QtQuick.Layouts
import Folio.Ui

// A path field with a Browse… button. `kind`: "file" (open), "folder" or "save". `controller` provides the native pickers.
RowLayout {
    id: root
    property alias text: field.text
    property string title
    property string filter
    property string kind: "file"
    property var picker                  // a DialogCtl
    property string placeholder
    property bool invalid: false
    property alias field: field
    signal edited(string path)
    spacing: Theme.s2
    Layout.fillWidth: true
    FTextField {
        id: field
        Layout.fillWidth: true
        placeholderText: root.placeholder
        invalid: root.invalid
        onEditingFinished: root.edited(text)
        Accessible.name: root.title
    }
    FButton {
        text: qsTr("Browse…"); outlined: true
        objectName: "browse-" + root.kind
        onClicked: {
            if (!root.picker) return
            var p = root.kind === "folder" ? root.picker.pickFolder(root.title, field.text)
                  : root.kind === "save" ? root.picker.pickSave(root.title, field.text, root.filter)
                  : root.picker.pickFile(root.title, root.filter, field.text)
            if (p !== "") { field.text = p; root.edited(p) }
        }
    }
}

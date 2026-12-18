import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// New profile: a name and the field groups to start with.
FDialog {
    id: root
    objectName: "profile-new-dialog"
    property var presets: []
    title: qsTr("New profile")
    acceptText: qsTr("Create")
    dialogWidth: 400
    acceptEnabled: nameField.text.trim() !== ""
    function collectKeys() {
        var out = []
        for (var i = 0; i < rep.count; ++i) { var it = rep.itemAt(i); if (it && it.checked) out.push(it.key) }
        return out
    }
    result: ({ name: nameField.text, keys: collectKeys() })
    onOpened: nameField.forceActiveFocus()
    FField { label: qsTr("Name"); FTextField { id: nameField; objectName: "profile-new-name"; Layout.fillWidth: true; Accessible.name: qsTr("Profile name") } }
    FSection {
        title: qsTr("Start with")
        Repeater {
            id: rep
            model: root.presets
            delegate: FCheckBox { required property var modelData; property string key: modelData.key; text: modelData.name; checked: modelData.checked }
        }
    }
}

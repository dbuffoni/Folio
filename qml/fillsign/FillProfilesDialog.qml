import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Identity profiles used by auto-fill. `controller` is the C++ ProfilesEditor; edits are stored immediately.
FDialog {
    id: root
    objectName: "profiles-dialog"
    title: qsTr("Profiles")
    acceptText: qsTr("Close"); showReject: false
    dialogWidth: 780
    RowLayout {
        Layout.fillWidth: true
        Layout.preferredHeight: 330
        spacing: Theme.s4
        ColumnLayout {
            Layout.preferredWidth: 250; Layout.fillHeight: true
            spacing: Theme.s2
            ListView {
                id: plist
                objectName: "profile-list"
                Layout.fillWidth: true; Layout.fillHeight: true
                clip: true; spacing: 2
                model: root.controller ? root.controller.profileList : []
                currentIndex: root.controller ? root.controller.currentRow : -1
                Accessible.name: qsTr("Profiles")
                ScrollBar.vertical: FScrollBar { }
                delegate: ItemDelegate {
                    required property var modelData
                    required property int index
                    objectName: "profile-item-" + index
                    width: plist.width; height: 34
                    highlighted: ListView.isCurrentItem
                    onClicked: root.controller.currentRow = index
                    contentItem: Text { text: modelData.label; color: Theme.text; font.pixelSize: Theme.fontSize; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight }
                    background: Rectangle { radius: Theme.radiusSmall; color: parent.highlighted ? Theme.accentSoft : parent.hovered ? Theme.hover : "transparent" }
                }
                FEmpty { anchors.centerIn: parent; width: parent.width - 16; visible: plist.count === 0; icon: "id-card"; text: qsTr("No profiles yet."); hint: qsTr("Create one to auto-fill forms.") }
            }
            FButton { objectName: "profile-new"; Layout.fillWidth: true; text: qsTr("New profile\u2026"); iconName: "plus"; outlined: true; onClicked: root.controller.newProfile() }
            GridLayout {
                Layout.fillWidth: true; columns: 2; columnSpacing: Theme.s1; rowSpacing: Theme.s1
                FButton { objectName: "profile-rename"; Layout.fillWidth: true; outlined: true; text: qsTr("Rename\u2026"); enabled: root.controller && root.controller.hasCurrent; onClicked: root.controller.renameProfile() }
                FButton { objectName: "profile-delete"; Layout.fillWidth: true; outlined: true; text: qsTr("Delete"); danger: true; enabled: root.controller && root.controller.hasCurrent; onClicked: root.controller.deleteProfile() }
                FButton { objectName: "profile-default"; Layout.fillWidth: true; Layout.columnSpan: 2; outlined: true; text: qsTr("Make default"); enabled: root.controller && root.controller.hasCurrent; onClicked: root.controller.makeDefault() }
            }
        }
        Rectangle { Layout.fillHeight: true; width: 1; color: Theme.border }
        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true
            spacing: Theme.s2
            ListView {
                id: flist
                objectName: "profile-fields"
                Layout.fillWidth: true; Layout.fillHeight: true
                clip: true; spacing: 4
                model: root.controller ? root.controller.fieldList : []
                currentIndex: -1
                Accessible.name: qsTr("Profile fields")
                ScrollBar.vertical: FScrollBar { }
                delegate: RowLayout {
                    id: frow
                    required property var modelData
                    required property int index
                    width: flist.width - 10; height: 34
                    spacing: Theme.s2
                    FTextField {
                        objectName: "profile-label-" + index
                        Layout.preferredWidth: 190
                        text: modelData.label
                        onActiveFocusChanged: if (activeFocus) flist.currentIndex = index
                        onEditingFinished: root.controller.setLabel(index, text)
                        Accessible.name: qsTr("Label")
                        ToolTip.visible: hovered; ToolTip.text: qsTr("Edit to rename the label")
                    }
                    FTextField {
                        id: valueField
                        objectName: "profile-value-" + index
                        Layout.fillWidth: true
                        text: modelData.value
                        echoMode: modelData.sensitive ? TextInput.Password : TextInput.Normal
                        onActiveFocusChanged: if (activeFocus) flist.currentIndex = index
                        onTextEdited: invalid = root.controller.setValue(index, text) !== ""
                        Accessible.name: modelData.label
                        ToolTip.visible: modelData.sensitive && hovered; ToolTip.text: qsTr("Sensitive: never sent anywhere")
                    }
                }
            }
            Text {
                objectName: "profile-message"
                Layout.fillWidth: true
                visible: text !== ""
                text: root.controller ? root.controller.message : ""
                color: Theme.danger; font.pixelSize: Theme.fontSmall; wrapMode: Text.Wrap
            }
            RowLayout {
                Layout.fillWidth: true; spacing: Theme.s1
                FButton { objectName: "profile-add-field"; text: qsTr("Add field\u2026"); iconName: "plus"; outlined: true; enabled: root.controller && root.controller.hasCurrent; onClicked: root.controller.addField() }
                FButton { objectName: "profile-remove-field"; text: qsTr("Remove field"); iconName: "trash-2"; outlined: true; enabled: flist.currentIndex >= 0; onClicked: root.controller.removeField(flist.currentIndex) }
                Item { Layout.fillWidth: true }
                FButton { objectName: "profile-field-up"; iconName: "arrow-up"; tip: qsTr("Move up"); outlined: true; enabled: flist.currentIndex > 0; onClicked: flist.currentIndex = root.controller.moveField(flist.currentIndex, -1) }
                FButton { objectName: "profile-field-down"; iconName: "arrow-down"; tip: qsTr("Move down"); outlined: true; enabled: flist.currentIndex >= 0 && flist.currentIndex < flist.count - 1; onClicked: flist.currentIndex = root.controller.moveField(flist.currentIndex, 1) }
            }
        }
    }
}

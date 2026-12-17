import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Auto-fill from the default profile (local only): proposed values with confidence, applied as one undo step.
Item {
    id: root
    property var controller        // AutofillCtl (a list model)
    property var page

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: Theme.s4
        anchors.topMargin: Theme.s2
        spacing: Theme.s3
        Text {
            objectName: "autofill-status"
            Layout.fillWidth: true
            text: root.controller ? root.controller.status : ""
            color: Theme.textMuted; font.pixelSize: Theme.fontSize; wrapMode: Text.Wrap
        }
        ListView {
            id: list
            objectName: "autofill-table"
            Layout.fillWidth: true; Layout.fillHeight: true
            clip: true
            spacing: 4
            model: root.controller
            ScrollBar.vertical: ScrollBar { }
            delegate: Rectangle {
                required property int index
                required property bool use
                required property string field
                required property string value
                required property string confidence
                required property string level
                required property bool isCheck
                objectName: "autofill-row-" + index
                width: list.width - 8; height: 62
                radius: Theme.radiusSmall
                color: Theme.surfaceAlt
                RowLayout {
                    anchors.fill: parent; anchors.margins: Theme.s2
                    spacing: Theme.s2
                    FCheckBox { objectName: "autofill-use-" + index; checked: use; onToggled: root.controller.setUse(index, checked); Accessible.name: qsTr("Include this field") }
                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 2
                        RowLayout {
                            Layout.fillWidth: true
                            Text { Layout.fillWidth: true; text: field; color: Theme.textMuted; font.pixelSize: Theme.fontSmall; elide: Text.ElideRight }
                            Text {
                                text: confidence + " " + level
                                color: level === qsTr("high") ? Theme.success : level === qsTr("medium") ? Theme.warning : Theme.textMuted
                                font.pixelSize: 11; font.weight: Font.DemiBold
                            }
                        }
                        FTextField {
                            objectName: "autofill-value-" + index
                            Layout.fillWidth: true; implicitHeight: 28
                            text: value
                            readOnly: isCheck
                            onTextEdited: root.controller.setValue(index, text)
                        }
                    }
                }
            }
            FEmpty {
                anchors.centerIn: parent; width: parent.width - 16
                visible: list.count === 0
                icon: "sparkles"
                text: root.controller && !root.controller.hasProfile ? qsTr("No profile yet.") : qsTr("Nothing to fill yet.")
                hint: qsTr("Auto-fill matches your profile to the fields of this document.")
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.s2
            FButton { objectName: "autofill-scan"; text: qsTr("Scan"); iconName: "scan-search"; outlined: true; onClicked: root.controller.scan() }
            FButton { objectName: "autofill-apply"; text: qsTr("Apply selected"); primary: true; enabled: root.controller && root.controller.canApply; onClicked: root.controller.apply() }
            Item { Layout.fillWidth: true }
            FButton { objectName: "autofill-profile"; text: qsTr("Profile\u2026"); iconName: "id-card"; outlined: true; onClicked: root.controller.editProfile() }
        }
    }
}

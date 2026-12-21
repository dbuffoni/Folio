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
        // the profile is what Auto-fill reads, so it sits at the top where it is seen first (highlighted until one exists)
        FButton {
            objectName: "autofill-profile"; Layout.fillWidth: true
            text: root.controller && root.controller.hasProfile ? qsTr("Edit profile\u2026") : qsTr("Create your profile\u2026")
            iconName: "id-card"; outlined: root.controller && root.controller.hasProfile
            primary: root.controller && !root.controller.hasProfile
            onClicked: root.controller.editProfile()
        }
        Text {
            objectName: "autofill-status"
            Layout.fillWidth: true
            text: root.controller ? root.controller.status : ""
            color: Theme.textMuted; font.pixelSize: Theme.fontSize; wrapMode: Text.Wrap
        }
        Text {
            objectName: "autofill-source"
            visible: root.controller && root.controller.source !== ""
            Layout.fillWidth: true; wrapMode: Text.Wrap; font.pixelSize: Theme.fontSmall; color: Theme.accent
            text: !root.controller ? "" : root.controller.source === "ai" ? qsTr("Matched by the AI model")
                : root.controller.source === "remembered" ? qsTr("Remembered for this form: no request was made") : qsTr("Matched on this computer")
        }
        ListView {
            id: list
            objectName: "autofill-table"
            Layout.fillWidth: true; Layout.fillHeight: true
            clip: true
            spacing: 4
            model: root.controller
            ScrollBar.vertical: FScrollBar { }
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
        // fixed rows of equal-width buttons: the main action on top, then the two ways to look for matches, then settings
        FButton { objectName: "autofill-apply"; Layout.fillWidth: true; text: qsTr("Apply selected"); primary: true; enabled: root.controller && root.controller.canApply; onClicked: root.controller.apply() }
        GridLayout {
            Layout.fillWidth: true; Layout.preferredWidth: 0
            columns: 2; columnSpacing: Theme.s2; rowSpacing: Theme.s2
            FButton { objectName: "autofill-scan"; Layout.fillWidth: true; text: qsTr("Scan"); iconName: "scan-search"; outlined: true; enabled: !root.controller.busy; onClicked: root.controller.scan() }
            FButton {
                objectName: "autofill-smart"; Layout.fillWidth: true; text: qsTr("Smart Fill (AI)"); iconName: "sparkles"; outlined: true; enabled: !root.controller.busy
                ToolTip.visible: hovered; ToolTip.text: root.controller.aiReady ? qsTr("Ask the AI model to match the fields to your profile") : qsTr("Set up an AI service first")
                onClicked: root.controller.smartScan()
            }
            FButton { objectName: "autofill-reanalyse"; Layout.fillWidth: true; Layout.columnSpan: 2; visible: root.controller.source === "remembered"; text: qsTr("Re-analyse"); iconName: "refresh-cw"; outlined: true; onClicked: root.controller.reanalyse() }
            FButton { objectName: "autofill-ai"; Layout.fillWidth: true; text: qsTr("AI settings\u2026"); iconName: "settings"; outlined: true; onClicked: root.controller.aiSettings() }
        }
    }
}

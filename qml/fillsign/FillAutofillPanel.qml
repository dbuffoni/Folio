import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Auto-fill from the default profile: the local match runs only when Auto-fill is pressed (never on opening the panel); the AI is
// offered, never started, when the result is poor.
FPanel {
    id: root
    // controller: AutofillCtl (a list model)
    readonly property var ctl: controller

    FSection {
        title: qsTr("Profile")
        // no profile yet: one button, nothing else to decide
        FButton {
            objectName: "autofill-profile"; Layout.fillWidth: true
            visible: root.ctl && !root.ctl.hasProfile
            text: qsTr("Create your profile\u2026"); iconName: "id-card"; primary: true
            onClicked: root.ctl.editProfile()
        }
        RowLayout {
            visible: root.ctl && root.ctl.hasProfile
            Layout.fillWidth: true; spacing: Theme.s2
            FComboBox {
                objectName: "autofill-profile-select"
                Layout.fillWidth: true
                model: root.ctl ? root.ctl.profileNames : []
                currentIndex: root.ctl ? root.ctl.profileIndex : -1
                onActivated: (i) => root.ctl.selectProfile(i)
                Accessible.name: qsTr("Profile")
            }
            FButton {
                objectName: "autofill-edit-profile"
                iconName: "pencil"; outlined: true
                Accessible.name: qsTr("Edit profile\u2026")
                ToolTip.visible: hovered; ToolTip.text: qsTr("Edit profile\u2026")
                onClicked: root.ctl.editProfile()
            }
        }
        FCheckBox {
            objectName: "autofill-all-pages"
            visible: root.ctl && root.ctl.hasProfile && root.ctl.pageCount > 1
            text: qsTr("All %1 pages").arg(root.ctl ? root.ctl.pageCount : 0)
            checked: root.ctl && root.ctl.allPages
            onToggled: root.ctl.allPages = checked
        }
        FButton {
            objectName: "autofill-run"; Layout.fillWidth: true
            visible: root.ctl && root.ctl.hasProfile
            enabled: root.ctl && !root.ctl.busy
            text: qsTr("Auto-fill"); iconName: "sparkles"; primary: list.count === 0
            outlined: list.count > 0
            onClicked: root.ctl.run()
        }
        Text {
            objectName: "autofill-status"
            visible: root.ctl && root.ctl.hasProfile
            Layout.fillWidth: true
            text: root.ctl ? root.ctl.status : ""
            color: Theme.textMuted; font.pixelSize: Theme.fontSmall; wrapMode: Text.Wrap
        }
    }

    FSection {
        visible: root.ctl && root.ctl.hasProfile
        title: qsTr("Values found")
        RowLayout {
            Layout.fillWidth: true; spacing: Theme.s2
            Text {
                objectName: "autofill-source"
                Layout.fillWidth: true; wrapMode: Text.Wrap; font.pixelSize: Theme.fontSmall; color: Theme.accent
                visible: root.ctl && root.ctl.source !== ""
                text: !root.ctl ? "" : root.ctl.source === "ai" ? qsTr("Matched by the AI model")
                    : root.ctl.source === "remembered" ? qsTr("Remembered for this form: no request was made") : qsTr("Matched on this computer")
            }
            Item { Layout.fillWidth: true; visible: !root.ctl || root.ctl.source === "" }
            FCheckBox {
                objectName: "autofill-select-all"
                visible: list.count > 0
                text: qsTr("Select all")
                checked: root.ctl && root.ctl.useCount === list.count
                onToggled: root.ctl.selectAll(checked)
            }
            FButton {
                objectName: "autofill-again"
                iconName: "refresh-cw"; outlined: true
                enabled: root.ctl && !root.ctl.busy
                Accessible.name: qsTr("Auto-fill again")
                ToolTip.visible: hovered; ToolTip.text: qsTr("Auto-fill again")
                onClicked: root.ctl.run()
            }
        }
        FButton { objectName: "autofill-reanalyse"; Layout.fillWidth: true; visible: root.ctl && root.ctl.source === "remembered"; text: qsTr("Re-analyse"); iconName: "refresh-cw"; outlined: true; onClicked: root.ctl.reanalyse() }
        Rectangle {
            objectName: "autofill-ai-notice"
            visible: root.ctl && root.ctl.aiNotice !== ""
            Layout.fillWidth: true
            implicitHeight: noticeCol.implicitHeight + 2 * Theme.s2
            radius: Theme.radiusSmall; color: Theme.surfaceAlt; border.width: 1; border.color: Theme.border
            ColumnLayout {
                id: noticeCol
                anchors.fill: parent; anchors.margins: Theme.s2; spacing: Theme.s2
                FNote { Layout.fillWidth: true; text: root.ctl ? root.ctl.aiNotice : ""; pixelSize: Theme.fontSmall; iconName: "info" }
                FButton {
                    objectName: "autofill-smart"; Layout.fillWidth: true
                    text: qsTr("Auto-fill with AI\u2026"); iconName: "sparkles"; outlined: true
                    enabled: root.ctl && !root.ctl.busy
                    onClicked: root.ctl.smartScan()
                }
                FButton {
                    objectName: "autofill-ai"
                    visible: root.ctl && !root.ctl.aiReady
                    outlined: true
                    text: qsTr("AI settings\u2026"); iconName: "settings"
                    onClicked: root.ctl.aiSettings()
                }
            }
        }
        ListView {
            id: list
            objectName: "autofill-table"
            Layout.fillWidth: true
            Layout.preferredHeight: count === 0 ? 0 : contentHeight
            interactive: false
            spacing: 4
            model: root.ctl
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
                    FCheckBox { objectName: "autofill-use-" + index; checked: use; onToggled: root.ctl.setUse(index, checked); Accessible.name: qsTr("Include this field") }
                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 2
                        RowLayout {
                            Layout.fillWidth: true
                            Text { Layout.fillWidth: true; text: field; color: Theme.textMuted; font.pixelSize: Theme.fontSmall; elide: Text.ElideRight }
                            Text {
                                text: confidence + " " + level
                                color: level === qsTr("high") ? Theme.success : Theme.textMuted
                                font.pixelSize: 11; font.weight: Font.DemiBold
                            }
                        }
                        FTextField {
                            objectName: "autofill-value-" + index
                            Layout.fillWidth: true; implicitHeight: 28
                            text: value
                            readOnly: isCheck
                            onTextEdited: root.ctl.setValue(index, text)
                        }
                    }
                }
            }
        }
        Text {
            objectName: "autofill-empty"
            visible: list.count === 0
            Layout.fillWidth: true
            text: qsTr("Nothing to fill yet. Press Auto-fill to match your profile to the fields of this document.")
            color: Theme.textMuted; font.pixelSize: Theme.fontSmall; wrapMode: Text.Wrap
        }
        FButton {
            objectName: "autofill-apply"; Layout.fillWidth: true; primary: true
            text: root.ctl && root.ctl.useCount > 0 ? qsTr("Apply selected (%1)").arg(root.ctl.useCount) : qsTr("Apply selected")
            enabled: root.ctl && root.ctl.canApply && root.ctl.useCount > 0
            onClicked: root.ctl.apply()
        }
    }
}

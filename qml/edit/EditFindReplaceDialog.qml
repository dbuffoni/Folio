import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Find and replace in the whole document with a preview of every change (controller: ReplaceModel).
FDialog {
    id: dlg
    title: qsTr("Find and replace")
    acceptText: qsTr("Replace selected")
    dialogWidth: 680
    acceptEnabled: controller ? controller.checkedCount > 0 && !controller.busy : false
    result: ({ find: findField.text, with: withField.text, matchCase: caseBox.checked, wholeWords: wholeBox.checked })

    function runPreview() { if (findField.text !== "") controller.preview(findField.text, withField.text, caseBox.checked, wholeBox.checked) }
    function invalidate() { if (controller) controller.reset() }

    onOpened: findField.forceActiveFocus()

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.s3
        FField {
            label: qsTr("Find")
            FTextField {
                id: findField
                objectName: "edit-find"
                Layout.fillWidth: true
                Accessible.name: qsTr("Find")
                onTextChanged: dlg.invalidate()
                Keys.onReturnPressed: dlg.runPreview()
                Keys.onEnterPressed: dlg.runPreview()
            }
        }
        FField {
            label: qsTr("Replace with")
            FTextField {
                id: withField
                objectName: "edit-replace-with"
                Layout.fillWidth: true
                Accessible.name: qsTr("Replace with")
                onTextChanged: dlg.invalidate()
                Keys.onReturnPressed: dlg.runPreview()
                Keys.onEnterPressed: dlg.runPreview()
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.s4
        FCheckBox { id: caseBox; objectName: "edit-match-case"; text: qsTr("Match case"); onToggled: dlg.invalidate() }
        FCheckBox { id: wholeBox; objectName: "edit-whole-words"; text: qsTr("Whole words"); onToggled: dlg.invalidate() }
        Item { Layout.fillWidth: true }
        FButton {
            objectName: "edit-preview"
            text: qsTr("Preview"); iconName: "search"; primary: true
            enabled: findField.text !== "" && dlg.controller && !dlg.controller.busy
            onClicked: dlg.runPreview()
        }
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: 240
        radius: Theme.radiusSmall; color: Theme.surface
        border.width: 1; border.color: Theme.border
        clip: true
        ColumnLayout {
            anchors.fill: parent; spacing: 0
            // header
            Rectangle {
                Layout.fillWidth: true; height: 30; color: Theme.surfaceAlt
                RowLayout {
                    anchors.fill: parent; anchors.leftMargin: Theme.s3; anchors.rightMargin: Theme.s3; spacing: Theme.s2
                    Item { Layout.preferredWidth: 22 }
                    Text { text: qsTr("Page"); Layout.preferredWidth: 40; color: Theme.textMuted; font.pixelSize: Theme.fontSmall; font.weight: Font.Medium }
                    Text { text: qsTr("Before"); Layout.fillWidth: true; Layout.preferredWidth: 1; color: Theme.textMuted; font.pixelSize: Theme.fontSmall; font.weight: Font.Medium }
                    Text { text: qsTr("After"); Layout.fillWidth: true; Layout.preferredWidth: 1; color: Theme.textMuted; font.pixelSize: Theme.fontSmall; font.weight: Font.Medium }
                    Text { text: qsTr("Font"); Layout.preferredWidth: 72; color: Theme.textMuted; font.pixelSize: Theme.fontSmall; font.weight: Font.Medium }
                }
            }
            ListView {
                id: hits
                objectName: "edit-hits"
                Layout.fillWidth: true; Layout.fillHeight: true
                clip: true
                model: dlg.controller
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: FScrollBar { }
                Accessible.name: qsTr("Replacements preview")
                delegate: Rectangle {
                    required property int index
                    required property int page
                    required property string before
                    required property string after
                    required property string font
                    required property bool checked
                    width: ListView.view.width; height: 32
                    color: index % 2 ? Theme.surfaceAlt : "transparent"
                    opacity: checked ? 1 : 0.55
                    RowLayout {
                        anchors.fill: parent; anchors.leftMargin: Theme.s3; anchors.rightMargin: Theme.s3; spacing: Theme.s2
                        FCheckBox {
                            objectName: "edit-hit-" + index
                            Layout.preferredWidth: 22
                            checked: parent.parent.checked
                            Accessible.name: qsTr("Replace on page %1").arg(page)
                            onToggled: dlg.controller.setChecked(index, checked)
                        }
                        Text { text: page; Layout.preferredWidth: 40; color: Theme.text; font.pixelSize: Theme.fontSmall }
                        Text { text: before; Layout.fillWidth: true; Layout.preferredWidth: 1; elide: Text.ElideRight; color: Theme.text; font.pixelSize: Theme.fontSmall }
                        Text { text: after; Layout.fillWidth: true; Layout.preferredWidth: 1; elide: Text.ElideRight; color: Theme.accent; font.pixelSize: Theme.fontSmall; font.weight: Font.Medium }
                        Text { text: font; Layout.preferredWidth: 72; color: Theme.textMuted; font.pixelSize: Theme.fontSmall }
                    }
                }
            }
        }
        FEmpty {
            visible: dlg.controller && dlg.controller.count === 0
            anchors.centerIn: parent; anchors.verticalCenterOffset: 14
            width: parent.width - 2 * Theme.s5
            icon: dlg.controller && dlg.controller.busy ? "refresh-cw" : "replace"
            text: dlg.controller ? dlg.controller.status : ""
        }
    }
    Text {
        objectName: "edit-replace-status"
        Layout.fillWidth: true
        visible: dlg.controller && dlg.controller.count > 0
        text: dlg.controller ? dlg.controller.status : ""
        color: Theme.textMuted; font.pixelSize: Theme.fontSmall
    }
}

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Message with a set of buttons. Props: title, text, details, icon (info|error|help|warning), buttons [{id,text,role,default}].
Popup {
    id: root
    property string title
    property string text
    property string details
    property string icon: "info"
    property var buttons: []
    property int dialogId: 0
    property bool done: false
    property var controller
    function choose(b) { if (done) return; done = true; close(); shell.finishDialog(dialogId, b.role !== "reject", ({ button: b.id })) }
    parent: Overlay.overlay
    anchors.centerIn: parent
    modal: true; dim: true; focus: true; padding: 0
    width: Math.min(460, (parent ? parent.width : 600) - 32)
    closePolicy: Popup.CloseOnEscape
    Overlay.modal: Rectangle { color: Theme.scrim }
    onClosed: if (!done) { done = true; var rej = buttons.filter(function (b) { return b.role === "reject" }); shell.finishDialog(dialogId, false, ({ button: rej.length ? rej[rej.length - 1].id : 0 })) }
    background: Rectangle { radius: Theme.radius + 4; color: Theme.surface; border.width: 1; border.color: Theme.border }
    // Enter presses the default button (or the only one)
    function defaultButton() {
        for (var i = 0; i < buttons.length; ++i) if (buttons[i].default === true) return buttons[i]
        return buttons.length === 1 ? buttons[0] : null
    }
    contentItem: ColumnLayout {
        spacing: 0
        focus: true
        Keys.onReturnPressed: { var b = root.defaultButton(); if (b) root.choose(b) }
        Keys.onEnterPressed: { var b = root.defaultButton(); if (b) root.choose(b) }
        RowLayout {
            Layout.fillWidth: true; Layout.margins: Theme.s5; spacing: Theme.s4
            Rectangle {
                Layout.alignment: Qt.AlignTop; width: 36; height: 36; radius: 18
                color: root.icon === "error" || root.icon === "warning" ? Qt.rgba(Theme.danger.r, Theme.danger.g, Theme.danger.b, 0.14) : Theme.accentSoft
                Icon { anchors.centerIn: parent; size: 20
                    name: root.icon === "error" ? "triangle-alert" : root.icon === "warning" ? "triangle-alert" : root.icon === "help" ? "circle-help" : "info"
                    color: root.icon === "error" || root.icon === "warning" ? Theme.danger : Theme.accent }
            }
            ColumnLayout {
                Layout.fillWidth: true; spacing: Theme.s2
                Text { text: root.title; visible: text !== ""; Layout.fillWidth: true; wrapMode: Text.Wrap; font.pixelSize: Theme.fontLarge + 1; font.weight: Font.DemiBold; color: Theme.text }
                Text { text: root.text; Layout.fillWidth: true; wrapMode: Text.Wrap; font.pixelSize: Theme.fontSize; color: Theme.text; textFormat: Text.PlainText }
                TextArea {
                    visible: root.details !== ""; text: root.details; readOnly: true; Layout.fillWidth: true; Layout.preferredHeight: Math.min(120, implicitHeight)
                    font.pixelSize: Theme.fontSmall; color: Theme.textMuted; wrapMode: TextEdit.Wrap; selectByMouse: true
                    background: Rectangle { radius: Theme.radiusSmall; color: Theme.surfaceAlt }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true; Layout.margins: Theme.s5; Layout.topMargin: 0; spacing: Theme.s2
            Item { Layout.fillWidth: true }
            Repeater {
                model: root.buttons
                delegate: FButton {
                    required property var modelData
                    objectName: "msg-" + modelData.id
                    text: modelData.text
                    primary: modelData.default === true || (modelData.role === "accept" && root.buttons.length === 1)
                    outlined: !primary
                    danger: modelData.role === "destructive"
                    onClicked: root.choose(modelData)
                }
            }
        }
    }
}

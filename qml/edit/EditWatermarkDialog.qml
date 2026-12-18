import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Watermark (text or image) on all or selected pages. Controller: EditDialogHelper (Browse…).
FDialog {
    id: dlg
    title: qsTr("Add watermark")
    acceptText: qsTr("Add watermark")
    dialogWidth: 520
    property string defaultText: "CONFIDENTIAL"
    acceptEnabled: textField.text !== "" || imageField.text !== ""
    result: ({
        text: textField.text, image: imageField.text, font: font.currentIndex, bold: bold.checked,
        size: size.value, color: colour.value, opacity: opacity.value, rotation: rotation.value,
        position: position.currentIndex, pages: pagesField.text
    })
    Component.onCompleted: textField.text = defaultText
    onOpened: textField.forceActiveFocus()

    FField {
        label: qsTr("Text")
        FTextField { id: textField; objectName: "wm-text"; Layout.fillWidth: true; Accessible.name: qsTr("Watermark text"); enabled: imageField.text === "" }
    }
    FField {
        label: qsTr("Image (replaces the text)")
        RowLayout {
            Layout.fillWidth: true; spacing: Theme.s2
            FTextField { id: imageField; objectName: "wm-image"; Layout.fillWidth: true; Accessible.name: qsTr("Watermark image"); placeholderText: qsTr("Optional") }
            FButton {
                text: qsTr("Browse…"); outlined: true; iconName: "folder-open"
                onClicked: { var f = dlg.controller ? dlg.controller.pickImage() : ""; if (f !== "") imageField.text = f }
            }
            FButton { visible: imageField.text !== ""; iconName: "x"; text: qsTr("Clear image"); showText: false; onClicked: imageField.text = "" }
        }
    }
    GridLayout {
        Layout.fillWidth: true
        columns: 2; columnSpacing: Theme.s3; rowSpacing: Theme.s3
        FField {
            label: qsTr("Font")
            Layout.fillWidth: true; Layout.preferredWidth: 1
            FComboBox { id: font; objectName: "wm-font"; Layout.fillWidth: true; Accessible.name: qsTr("Font"); model: [qsTr("Sans"), qsTr("Serif"), qsTr("Monospace")]; enabled: imageField.text === "" }
        }
        FField {
            label: qsTr("Position")
            Layout.fillWidth: true; Layout.preferredWidth: 1
            FComboBox {
                id: position; objectName: "wm-position"; Layout.fillWidth: true; Accessible.name: qsTr("Position")
                model: [qsTr("Centre"), qsTr("Top left"), qsTr("Top centre"), qsTr("Top right"), qsTr("Bottom left"), qsTr("Bottom centre"), qsTr("Bottom right")]
            }
        }
        FField {
            label: qsTr("Size (pt)")
            Layout.fillWidth: true; Layout.preferredWidth: 1
            FSpinBox { id: size; objectName: "wm-size"; Layout.fillWidth: true; Accessible.name: qsTr("Size"); from: 6; to: 400; value: 64; enabled: imageField.text === "" }
        }
        FField {
            label: qsTr("Rotation (degrees)")
            Layout.fillWidth: true; Layout.preferredWidth: 1
            FSpinBox { id: rotation; objectName: "wm-rotation"; Layout.fillWidth: true; Accessible.name: qsTr("Rotation"); from: -180; to: 180; value: 45 }
        }
        FField {
            label: qsTr("Opacity (%)")
            Layout.fillWidth: true; Layout.preferredWidth: 1
            FSpinBox { id: opacity; objectName: "wm-opacity"; Layout.fillWidth: true; Accessible.name: qsTr("Opacity"); from: 1; to: 100; value: 30 }
        }
        FField {
            label: qsTr("Pages")
            Layout.fillWidth: true; Layout.preferredWidth: 1
            FTextField { id: pagesField; objectName: "wm-pages"; Layout.fillWidth: true; Accessible.name: qsTr("Pages"); placeholderText: qsTr("All pages (or e.g. 1-3, 5)") }
        }
    }
    FCheckBox { id: bold; objectName: "wm-bold"; text: qsTr("Bold"); enabled: imageField.text === "" }
    FField {
        label: qsTr("Colour")
        EditColorField { id: colour; objectName: "wm-colour"; value: "#808080"; accessibleLabel: qsTr("Colour"); enabled: imageField.text === "" }
    }
}

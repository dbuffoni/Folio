import QtQuick
import QtQuick.Layouts
import Folio.Ui

// Tools > Reduce file size. `controller` is a CompressController. Result: mode = copy | replace.
FDialog {
    id: root
    objectName: "opt-compress"
    title: qsTr("Reduce file size")
    acceptText: qsTr("Save compressed copy…")
    dialogWidth: 520
    result: ({ mode: "copy" })

    footerExtra: FButton {
        objectName: "compress-replace"
        text: qsTr("Replace original"); outlined: true
        enabled: root.controller && root.controller.canReplace
        onClicked: { root.result = ({ mode: "replace" }); root.accept() }
    }

    FField {
        label: qsTr("Preset")
        FComboBox {
            objectName: "compress-preset"; Layout.fillWidth: true
            model: [qsTr("Light (200 dpi)"), qsTr("Balanced (150 dpi)"), qsTr("Strong (96 dpi)"), qsTr("Custom")]
            currentIndex: root.controller.preset
            onActivated: (i) => root.controller.preset = i
        }
    }
    GridLayout {
        Layout.fillWidth: true; columns: 3; columnSpacing: Theme.s3; rowSpacing: Theme.s2
        FField { label: qsTr("Colour images"); Layout.fillWidth: true
            FSpinBox { objectName: "compress-colour"; Layout.fillWidth: true; from: 36; to: 600; stepSize: 10; value: root.controller.colour
                textFromValue: function (v) { return qsTr("%1 dpi").arg(v) }; valueFromText: function (t) { return parseInt(t) || 150 }
                onValueModified: root.controller.colour = value } }
        FField { label: qsTr("Greyscale images"); Layout.fillWidth: true
            FSpinBox { objectName: "compress-grey"; Layout.fillWidth: true; from: 36; to: 600; stepSize: 10; value: root.controller.grey
                textFromValue: function (v) { return qsTr("%1 dpi").arg(v) }; valueFromText: function (t) { return parseInt(t) || 150 }
                onValueModified: root.controller.grey = value } }
        FField { label: qsTr("JPEG quality"); Layout.fillWidth: true
            FSpinBox { objectName: "compress-quality"; Layout.fillWidth: true; from: 10; to: 95; stepSize: 5; value: root.controller.quality
                textFromValue: function (v) { return v + " %" }; valueFromText: function (t) { return parseInt(t) || 75 }
                onValueModified: root.controller.quality = value } }
    }
    Rectangle {
        Layout.fillWidth: true; Layout.topMargin: Theme.s1
        implicitHeight: sizes.implicitHeight + 2 * Theme.s3
        radius: Theme.radius; color: Theme.surfaceAlt
        RowLayout {
            id: sizes
            anchors.fill: parent; anchors.margins: Theme.s3; spacing: Theme.s5
            ColumnLayout { spacing: 2
                Text { text: qsTr("Current size"); color: Theme.textMuted; font.pixelSize: Theme.fontSmall }
                Text { objectName: "compress-current"; text: root.controller.currentSize; color: Theme.text; font.pixelSize: Theme.fontLarge; font.weight: Font.DemiBold } }
            Icon { name: "arrow-right"; size: 16; color: Theme.textMuted }
            ColumnLayout { Layout.fillWidth: true; spacing: 2
                Text { text: qsTr("Estimated size"); color: Theme.textMuted; font.pixelSize: Theme.fontSmall }
                Text { objectName: "opt-estimate"; text: root.controller.estimate; Layout.fillWidth: true; elide: Text.ElideRight
                    color: root.controller.estimating ? Theme.textMuted : Theme.success; font.pixelSize: Theme.fontLarge; font.weight: Font.DemiBold } }
        }
    }
    Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.textMuted; font.pixelSize: Theme.fontSmall
        text: qsTr("Text and vector graphics are never rasterised; only images are resampled.") }
    Text { visible: root.controller.signedDoc; Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.warning; font.pixelSize: Theme.fontSmall
        text: qsTr("This document is signed: it cannot be overwritten, only saved as a copy (the signature will not stay valid).") }
}

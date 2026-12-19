import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Custom colour chooser: hex field, RGB sliders and the annotation palette.
FDialog {
    id: root
    property color initial: "#ffd54a"
    property color picked: initial
    title: qsTr("Choose colour")
    acceptText: qsTr("Choose")
    dialogWidth: 360
    result: ({ color: root.picked })

    function setRgb(r, g, b) { picked = Qt.rgba(r / 255, g / 255, b / 255, 1) }
    function hex2(v) { var h = Math.round(v * 255).toString(16); return h.length < 2 ? "0" + h : h }
    onOpened: hexField.forceActiveFocus()

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.s3
        Rectangle {
            Layout.preferredWidth: 64; Layout.preferredHeight: 64; radius: Theme.radius
            color: root.picked; border.width: 1; border.color: Theme.borderStrong
        }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 4
            Text { text: qsTr("Hex"); color: Theme.textMuted; font.pixelSize: Theme.fontSmall }
            FTextField {
                id: hexField
                objectName: "annot-colour-hex"
                Layout.fillWidth: true
                text: "#" + root.hex2(root.initial.r) + root.hex2(root.initial.g) + root.hex2(root.initial.b)
                invalid: !/^#?[0-9a-fA-F]{6}$/.test(text)
                onTextEdited: { if (!invalid) root.picked = (text.charAt(0) === "#" ? text : "#" + text) }
                onAccepted: if (!invalid) root.accept()
            }
        }
    }
    Repeater {
        model: [{ n: qsTr("Red"), c: "r" }, { n: qsTr("Green"), c: "g" }, { n: qsTr("Blue"), c: "b" }]
        delegate: RowLayout {
            required property var modelData
            Layout.fillWidth: true
            spacing: Theme.s2
            Text { text: modelData.n; color: Theme.textMuted; font.pixelSize: Theme.fontSmall; Layout.preferredWidth: 44 }
            FSlider {
                Layout.fillWidth: true
                from: 0; to: 255; stepSize: 1
                value: Math.round(root.picked[modelData.c] * 255)
                onMoved: {
                    var r = Math.round(root.picked.r * 255), g = Math.round(root.picked.g * 255), b = Math.round(root.picked.b * 255)
                    if (modelData.c === "r") r = value; else if (modelData.c === "g") g = value; else b = value
                    root.setRgb(r, g, b)
                    hexField.text = "#" + root.hex2(root.picked.r) + root.hex2(root.picked.g) + root.hex2(root.picked.b)
                }
            }
            Text { text: Math.round(root.picked[modelData.c] * 255); color: Theme.text; font.pixelSize: Theme.fontSmall; Layout.preferredWidth: 28; horizontalAlignment: Text.AlignRight }
        }
    }
    GridLayout {
        Layout.fillWidth: true
        columns: 5; columnSpacing: 2; rowSpacing: 2
        Repeater {
            model: root.controller ? root.controller.palette : [ "#ffd54a", "#7cde84", "#78beff", "#ff8fc4", "#ffaa50", "#be96ff", "#d32f2f", "#1976d2", "#000000", "#ffffff" ]
            delegate: AnnotSwatch {
                required property var modelData
                swatch: modelData
                current: Qt.colorEqual(root.picked, modelData)
                text: modelData.toString()
                onClicked: { root.picked = modelData; hexField.text = "#" + root.hex2(root.picked.r) + root.hex2(root.picked.g) + root.hex2(root.picked.b) }
            }
        }
    }
}

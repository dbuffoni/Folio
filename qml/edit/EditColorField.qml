import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Colour picker for the edit panels and dialogs: a swatch + hex field and a row of preset colours.
// `value` is the chosen colour; with `allowOriginal` there is an extra "original" swatch (value stays valid, `original` = true).
ColumnLayout {
    id: root
    property color value: "#000000"
    property bool allowOriginal: false
    property bool original: false
    property string accessibleLabel: qsTr("Colour")
    signal picked()
    spacing: Theme.s2
    Layout.fillWidth: true

    readonly property var presets: ["#000000", "#ffffff", "#6b7280", "#dc2626", "#ea580c", "#ca8a04", "#16a34a", "#2563eb", "#7c3aed", "#db2777"]

    function validHex(h) { return /^#?([0-9a-fA-F]{3}|[0-9a-fA-F]{6}|[0-9a-fA-F]{8})$/.test(h) }
    function setHex(h) {
        if (!validHex(h)) return
        root.value = Qt.color(h.charAt(0) === "#" ? h : "#" + h)
        root.original = false
        root.picked()
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.s2
        Rectangle {
            width: Theme.controlHeight; height: Theme.controlHeight; radius: Theme.radiusSmall
            color: root.original ? "transparent" : root.value
            border.width: 1; border.color: Theme.borderStrong
            Icon { anchors.centerIn: parent; visible: root.original; name: "ban"; size: 16; color: Theme.textMuted }
        }
        FTextField {
            id: hex
            objectName: "edit-color-hex"
            Layout.fillWidth: true
            Accessible.name: root.accessibleLabel
            placeholderText: root.original ? qsTr("Original") : "#rrggbb"
            text: root.original ? "" : String(root.value).toUpperCase()
            maximumLength: 9
            invalid: text !== "" && !root.validHex(text)
            onEditingFinished: if (text !== "" && !invalid) root.setHex(text)
        }
        FButton {
            visible: root.allowOriginal
            text: qsTr("Original"); outlined: true; checked: root.original; checkable: true
            tip: qsTr("Keep the colour of the existing text")
            onClicked: { root.original = true; root.picked() }
        }
    }
    Flow {
        Layout.fillWidth: true
        spacing: 6
        Repeater {
            model: root.presets
            delegate: Rectangle {
                required property string modelData
                width: 22; height: 22; radius: 11
                color: modelData
                border.width: !root.original && Qt.colorEqual(root.value, modelData) ? 2 : 1
                border.color: !root.original && Qt.colorEqual(root.value, modelData) ? Theme.accent : Theme.borderStrong
                Accessible.name: modelData
                Accessible.role: Accessible.Button
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.setHex(parent.modelData) }
            }
        }
    }
}

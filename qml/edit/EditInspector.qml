import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Edit mode inspector: style of the next text edit (font, size, colour), hover info and the actions for the selected image.
// Kinds: 0 none, 1 edit text, 2 add text, 3 cover, 4 images, 5 redact, 6 table.
FPanel {
    id: root
    objectName: "edit-inspector"
    readonly property int kind: controller ? controller.kind : 0
    readonly property bool textKind: kind === 1 || kind === 2

    Text {
        Layout.fillWidth: true
        wrapMode: Text.Wrap
        color: Theme.textMuted; font.pixelSize: Theme.fontSmall
        text: {
            switch (root.kind) {
            case 1: return qsTr("Click a line of text to edit it in place.")
            case 2: return qsTr("Click anywhere on the page to type new text.")
            case 3: return qsTr("Drag over an area to cover it with the page colour. The content underneath is not removed.")
            case 4: return qsTr("Click an image to select it. Drag to move, use the corner handles to resize and the round handle to rotate.")
            case 5: return qsTr("Drag over text or images to mark them for redaction, then apply from the Tools menu.")
            case 6: return qsTr("Drag around a table to extract it.")
            default: return qsTr("Choose a tool in the toolbar to start editing.")
            }
        }
    }

    Rectangle {
        objectName: "edit-badge"
        visible: root.controller && root.controller.badge !== ""
        Layout.fillWidth: true
        implicitHeight: badgeText.implicitHeight + Theme.s3
        radius: Theme.radiusSmall
        color: root.controller && root.controller.editorOverflow ? Qt.rgba(Theme.warning.r, Theme.warning.g, Theme.warning.b, 0.18) : Theme.surfaceAlt
        border.width: 1; border.color: root.controller && root.controller.editorOverflow ? Theme.warning : Theme.border
        Text {
            id: badgeText
            x: Theme.s2; y: Theme.s2 - 2; width: parent.width - 2 * Theme.s2
            text: root.controller ? root.controller.badge : ""
            wrapMode: Text.Wrap; color: Theme.text; font.pixelSize: Theme.fontSmall
            Accessible.name: qsTr("Font information")
        }
    }

    FSection {
        title: qsTr("Text style")
        visible: root.textKind
        FField {
            label: qsTr("Font")
            FComboBox {
                objectName: "edit-font"
                Layout.fillWidth: true
                Accessible.name: qsTr("Font")
                model: [qsTr("Original font"), qsTr("Sans (Liberation Sans)"), qsTr("Serif (Liberation Serif)"), qsTr("Monospace (Liberation Mono)")]
                currentIndex: root.controller ? root.controller.fontMode : 0
                onActivated: (i) => root.controller.fontMode = i
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.s2
            FButton {
                objectName: "edit-bold"
                iconName: "bold"; text: qsTr("Bold"); outlined: true; checkable: true
                checked: root.controller ? root.controller.bold : false
                onToggled: root.controller.bold = checked
            }
            FButton {
                objectName: "edit-italic"
                iconName: "italic"; text: qsTr("Italic"); outlined: true; checkable: true
                checked: root.controller ? root.controller.italic : false
                onToggled: root.controller.italic = checked
            }
        }
        FField {
            label: qsTr("Size")
            FSpinBox {
                id: size
                objectName: "edit-size"
                Layout.fillWidth: true
                Accessible.name: qsTr("Font size")
                from: 0; to: 4000; stepSize: 10
                value: root.controller ? Math.round(root.controller.size * 10) : 0
                textFromValue: (v) => v === 0 ? qsTr("Original") : (v / 10).toFixed(1) + qsTr(" pt")
                valueFromText: (t) => { var n = parseFloat(t); return isNaN(n) ? 0 : Math.round(n * 10) }
                onValueModified: root.controller.size = value / 10
            }
        }
        FField {
            label: qsTr("Colour")
            EditColorField {
                objectName: "edit-colour"
                allowOriginal: root.kind === 1
                original: root.controller ? !root.controller.colorSet : true
                value: root.controller ? root.controller.color : "#000000"
                accessibleLabel: qsTr("Text colour")
                onPicked: { if (original) root.controller.resetColor(); else root.controller.color = value }
            }
        }
        FCheckBox {
            objectName: "edit-freetext"
            visible: root.kind === 2
            text: qsTr("Add as text box annotation")
            checked: root.controller ? root.controller.addAsFreeText : false
            onToggled: root.controller.addAsFreeText = checked
            ToolTip.visible: hovered; ToolTip.delay: 600
            ToolTip.text: qsTr("Off: new text becomes part of the page content. On: a FreeText annotation.")
        }
    }

    FSection {
        title: qsTr("Selected image")
        visible: root.kind === 4 && root.controller && root.controller.hasImageSelection
        FButton { objectName: "edit-replace-image"; Layout.fillWidth: true; iconName: "image-up"; text: qsTr("Replace image…"); outlined: true; onClicked: root.controller.replaceImage() }
        FButton { objectName: "edit-extract-image"; Layout.fillWidth: true; iconName: "image-down"; text: qsTr("Extract image…"); outlined: true; onClicked: root.controller.extractImage() }
        FButton { objectName: "edit-delete-image"; Layout.fillWidth: true; iconName: "trash-2"; text: qsTr("Delete image"); outlined: true; danger: true; onClicked: root.controller.deleteImage() }
        Text {
            Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.textMuted; font.pixelSize: Theme.fontSmall
            text: qsTr("Arrow keys nudge the image (Shift: 10 pt). Delete removes it.")
        }
    }
}

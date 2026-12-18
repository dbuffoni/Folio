import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Toolbar item: the colour of the active tool / selected annotation with a palette popup.
Item {
    id: root
    property var controller
    readonly property bool avail: controller ? controller.available : false
    implicitWidth: btn.implicitWidth
    implicitHeight: Theme.controlHeight
    enabled: avail
    opacity: avail ? 1 : 0.45

    AbstractButton {
        id: btn
        objectName: "annot-colour-button"
        anchors.verticalCenter: parent.verticalCenter
        text: qsTr("Colour")
        padding: 0
        hoverEnabled: true
        focusPolicy: Qt.TabFocus
        implicitHeight: Theme.controlHeight
        implicitWidth: 12 + 16 + 7 + label.implicitWidth + 7 + 14 + 10
        Accessible.name: qsTr("Annotation colour")
        ToolTip.visible: hovered && !pop.opened
        ToolTip.delay: 600
        ToolTip.text: qsTr("Colour of the selection or of the next annotation")
        onClicked: pop.opened ? pop.close() : pop.open()
        background: Rectangle {
            radius: Theme.radiusSmall
            color: btn.down || pop.opened ? Theme.pressed : btn.hovered ? Theme.hover : "transparent"
            border.width: btn.visualFocus ? 1 : 0; border.color: Theme.accent
        }
        contentItem: Item {
            Rectangle {
                x: 12; anchors.verticalCenter: parent.verticalCenter
                width: 16; height: 16; radius: 8
                color: root.controller ? root.controller.colour : "transparent"
                border.width: 1; border.color: Theme.borderStrong
            }
            Text {
                id: label
                x: 12 + 16 + 7; anchors.verticalCenter: parent.verticalCenter
                text: btn.text; color: Theme.text; font.pixelSize: Theme.fontSize; font.weight: Font.Medium
            }
            Icon { x: parent.width - 14 - 10; anchors.verticalCenter: parent.verticalCenter; name: "chevron-down"; size: 14; color: Theme.text }
        }
    }
    Popup {
        id: pop
        parent: btn
        x: 0; y: btn.height + 4
        padding: Theme.s3
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        background: Rectangle { radius: Theme.radius; color: Theme.surface; border.width: 1; border.color: Theme.border }
        contentItem: ColumnLayout {
            spacing: Theme.s2
            GridLayout {
                columns: 6; columnSpacing: 2; rowSpacing: 2
                Repeater {
                    model: root.controller ? root.controller.palette : []
                    delegate: AnnotSwatch {
                        required property var modelData
                        swatch: modelData
                        current: root.controller && Qt.colorEqual(root.controller.colour, modelData)
                        text: modelData.toString()
                        onClicked: { root.controller.pick(modelData); pop.close() }
                    }
                }
            }
            FButton {
                Layout.fillWidth: true
                text: qsTr("Custom colour…"); iconName: "palette"; outlined: true
                onClicked: { pop.close(); root.controller.custom() }
            }
        }
    }
}

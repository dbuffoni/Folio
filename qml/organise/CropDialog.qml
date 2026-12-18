import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Crop pages: draw a rectangle on the page preview or type the margins to remove. controller: CropController.
FDialog {
    id: root
    title: qsTr("Crop pages")
    acceptText: qsTr("Crop")
    dialogWidth: 780
    property bool removing: false
    result: ({ remove: removing })
    readonly property real previewH: Math.max(240, Math.min(420, (parent ? parent.height : 600) - 300))

    function sync() {
        if (!controller) return
        var f = [lf, tf, rf, bf]
        for (var i = 0; i < 4; ++i) if (!f[i].activeFocus) f[i].text = String(controller.display(i))
    }
    Connections { target: root.controller; function onChanged() { root.sync() } }
    onControllerChanged: sync()

    footerExtra: FButton { objectName: "crop-remove"; text: qsTr("Remove crop"); outlined: true; danger: true
        tip: qsTr("Show the whole page again (removes the CropBox of the pages)")
        onClicked: { root.removing = true; root.accept() } }

    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.s4
        Rectangle {
            id: frame
            Layout.preferredWidth: root.previewH * 0.75 + 16
            Layout.preferredHeight: root.previewH
            color: Theme.canvas; radius: Theme.radius
            Image {
                id: img
                objectName: "crop-preview"
                anchors.fill: parent; anchors.margins: 8
                source: root.controller ? root.controller.previewUrl : ""
                sourceSize: Qt.size(900, 900)
                fillMode: Image.PreserveAspectFit; smooth: true; asynchronous: true
                readonly property real px: (width - paintedWidth) / 2
                readonly property real py: (height - paintedHeight) / 2
                readonly property real scaleF: root.controller && paintedWidth > 0 ? paintedWidth / root.controller.pageSize.width : 1
                function rectOnScreen(r) { return Qt.rect(px + r.x * scaleF, py + r.y * scaleF, r.width * scaleF, r.height * scaleF) }
                Rectangle { x: img.px; y: img.py; width: img.paintedWidth; height: img.paintedHeight; color: "transparent"; border.width: 1; border.color: Theme.borderStrong }
                // dimmed area outside the crop rectangle
                Item {
                    id: dim
                    property rect cr: root.controller ? img.rectOnScreen(root.controller.cropRect) : Qt.rect(0, 0, 0, 0)
                    visible: img.status === Image.Ready
                    Rectangle { color: Theme.scrim; x: img.px; y: img.py; width: img.paintedWidth; height: Math.max(0, dim.cr.y - img.py) }
                    Rectangle { color: Theme.scrim; x: img.px; y: dim.cr.y + dim.cr.height; width: img.paintedWidth; height: Math.max(0, img.py + img.paintedHeight - dim.cr.y - dim.cr.height) }
                    Rectangle { color: Theme.scrim; x: img.px; y: dim.cr.y; width: Math.max(0, dim.cr.x - img.px); height: dim.cr.height }
                    Rectangle { color: Theme.scrim; x: dim.cr.x + dim.cr.width; y: dim.cr.y; width: Math.max(0, img.px + img.paintedWidth - dim.cr.x - dim.cr.width); height: dim.cr.height }
                    Rectangle { x: dim.cr.x; y: dim.cr.y; width: dim.cr.width; height: dim.cr.height; color: "transparent"; border.width: 2; border.color: Theme.accent }
                }
                MouseArea {
                    id: draw
                    objectName: "crop-draw"
                    anchors.fill: parent
                    cursorShape: Qt.CrossCursor
                    property point a
                    function toPage(m) { return Qt.point((m.x - img.px) / img.scaleF, (m.y - img.py) / img.scaleF) }
                    onPressed: (m) => { a = toPage(m) }
                    onPositionChanged: (m) => { var b = toPage(m); root.controller.drawRect(a.x, a.y, b.x, b.y) }
                }
            }
        }
        ColumnLayout {
            Layout.fillWidth: true; Layout.alignment: Qt.AlignTop
            spacing: Theme.s3
            Text { Layout.fillWidth: true; wrapMode: Text.Wrap; color: Theme.textMuted; font.pixelSize: Theme.fontSmall
                text: qsTr("Draw a rectangle on the page, or enter the margins to remove. The crop only hides the edges (CropBox); nothing is deleted.") }
            FField { label: qsTr("Units")
                FComboBox { objectName: "crop-unit"; Layout.fillWidth: true; model: root.controller ? root.controller.unitNames : []; currentIndex: root.controller ? root.controller.unit : 0
                    onActivated: root.controller.unit = currentIndex } }
            GridLayout {
                columns: 2; columnSpacing: Theme.s3; rowSpacing: Theme.s2; Layout.fillWidth: true
                FField { label: qsTr("Left"); FTextField { id: lf; objectName: "crop-left"; Layout.fillWidth: true; validator: DoubleValidator { bottom: 0 }
            onEditingFinished: root.controller.setDisplay(0, text) } }
                FField { label: qsTr("Top"); FTextField { id: tf; objectName: "crop-top"; Layout.fillWidth: true; validator: DoubleValidator { bottom: 0 }
            onEditingFinished: root.controller.setDisplay(1, text) } }
                FField { label: qsTr("Right"); FTextField { id: rf; objectName: "crop-right"; Layout.fillWidth: true; validator: DoubleValidator { bottom: 0 }
            onEditingFinished: root.controller.setDisplay(2, text) } }
                FField { label: qsTr("Bottom"); FTextField { id: bf; objectName: "crop-bottom"; Layout.fillWidth: true; validator: DoubleValidator { bottom: 0 }
            onEditingFinished: root.controller.setDisplay(3, text) } }
            }
            FField { label: qsTr("Apply to")
                FComboBox { objectName: "crop-scope"; Layout.fillWidth: true; model: root.controller ? root.controller.scopeNames : []; currentIndex: root.controller ? root.controller.scope : 0
                    onActivated: root.controller.scope = currentIndex } }
        }
    }
    Component.onCompleted: sync()
}

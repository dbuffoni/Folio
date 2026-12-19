import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Create a signature or initials: draw, type or import an image. `controller` is the C++ SignDialogCtl.
FDialog {
    id: root
    objectName: "sig-dialog"
    property bool initials: false
    property string defaultName
    property int tab: 0
    property string ink: "#111111"
    property var strokes: []
    property var live: []
    readonly property bool hasInk: tab === 0 ? strokes.length > 0 : tab === 1 ? typeText.text.trim() !== "" : (controller ? controller.hasImage : false)

    title: initials ? qsTr("Create initials") : qsTr("Create signature")
    acceptText: qsTr("Save")
    dialogWidth: 560
    acceptEnabled: hasInk && nameField.text.trim() !== ""
    result: ({ tab: tab, strokes: strokes, ink: ink, text: typeText.text, font: fontBox.currentText,
               imagePath: controller ? controller.imagePath : "", threshold: controller ? controller.threshold : 0,
               crop: controller ? controller.crop : true, name: nameField.text, makeDefault: defaultBox.checked })

    // tabs
    RowLayout {
        spacing: Theme.s1
        Repeater {
            model: [{ t: qsTr("Draw"), i: "pen-line", n: "sig-tab-draw" }, { t: qsTr("Type"), i: "type", n: "sig-tab-type" }, { t: qsTr("Image"), i: "image", n: "sig-tab-image" }]
            delegate: FButton {
                required property var modelData
                required property int index
                objectName: modelData.n
                text: modelData.t; iconName: modelData.i
                checkable: true; checked: root.tab === index
                onClicked: root.tab = index
            }
        }
    }

    // ---- draw ----
    ColumnLayout {
        visible: root.tab === 0
        Layout.fillWidth: true
        spacing: Theme.s2
        Rectangle {
            id: padBox
            Layout.fillWidth: true; Layout.preferredHeight: 170
            radius: Theme.radiusSmall; color: "#ffffff"
            border.width: 1; border.color: pad.activeFocus ? Theme.accent : Theme.borderStrong
            clip: true
            Rectangle { x: 12; width: parent.width - 24; y: parent.height - 38; height: 1; color: "#c9ced8" }
            Text { visible: root.strokes.length === 0 && root.live.length === 0; anchors.centerIn: parent; text: root.initials ? qsTr("Draw your initials here") : qsTr("Draw your signature here"); color: "#a4abb8"; font.pixelSize: Theme.fontLarge }
            Canvas {
                id: canvas
                anchors.fill: parent
                renderTarget: Canvas.Image
                onPaint: {
                    var ctx = getContext("2d")
                    ctx.reset()
                    ctx.strokeStyle = root.ink
                    ctx.fillStyle = root.ink
                    ctx.lineWidth = 2.4
                    ctx.lineCap = "round"; ctx.lineJoin = "round"
                    function draw(s) {
                        if (s.length === 1) { ctx.beginPath(); ctx.arc(s[0].x, s[0].y, 1.4, 0, 6.2832); ctx.fill(); return }
                        ctx.beginPath(); ctx.moveTo(s[0].x, s[0].y)
                        for (var i = 1; i < s.length - 1; ++i) {
                            var mx = (s[i].x + s[i + 1].x) / 2, my = (s[i].y + s[i + 1].y) / 2
                            ctx.quadraticCurveTo(s[i].x, s[i].y, mx, my)
                        }
                        ctx.lineTo(s[s.length - 1].x, s[s.length - 1].y)
                        ctx.stroke()
                    }
                    for (var k = 0; k < root.strokes.length; ++k) draw(root.strokes[k])
                    if (root.live.length > 0) draw(root.live)
                }
                Connections { target: root; function onInkChanged() { canvas.requestPaint() } function onStrokesChanged() { canvas.requestPaint() } }
            }
            MouseArea {
                id: pad
                objectName: "sig-pad"
                anchors.fill: parent
                cursorShape: Qt.CrossCursor
                acceptedButtons: Qt.LeftButton
                Accessible.name: qsTr("Signature drawing area")
                onPressed: (m) => { root.live = [{ x: m.x, y: m.y }]; canvas.requestPaint() }
                onPositionChanged: (m) => {
                    if (!pressed || root.live.length === 0) return
                    root.live.push({ x: m.x, y: m.y })
                    canvas.requestPaint()
                }
                onReleased: { if (root.live.length > 0) root.strokes = root.strokes.concat([root.live]); root.live = []; canvas.requestPaint() }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            FillInkRow { color: root.ink; onColorChanged: root.ink = color }
            Item { Layout.fillWidth: true }
            FButton { objectName: "sig-undo"; text: qsTr("Undo stroke"); iconName: "undo-2"; enabled: root.strokes.length > 0; onClicked: root.strokes = root.strokes.slice(0, -1) }
            FButton { objectName: "sig-clear"; text: qsTr("Clear"); iconName: "eraser"; enabled: root.strokes.length > 0; onClicked: root.strokes = [] }
        }
    }

    // ---- type ----
    ColumnLayout {
        visible: root.tab === 1
        Layout.fillWidth: true
        spacing: Theme.s2
        FField {
            label: qsTr("Text")
            FTextField { id: typeText; objectName: "sig-type-text"; Layout.fillWidth: true; placeholderText: root.initials ? qsTr("Your initials") : qsTr("Your name") }
        }
        FField {
            label: qsTr("Font")
            FComboBox { id: fontBox; objectName: "sig-font"; Layout.fillWidth: true; model: root.controller ? root.controller.fonts : [] }
        }
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: 100
            radius: Theme.radiusSmall; color: "#ffffff"; border.width: 1; border.color: Theme.borderStrong
            Image {
                objectName: "sig-type-preview"
                anchors.fill: parent; anchors.margins: 8
                fillMode: Image.PreserveAspectFit
                smooth: true
                source: root.tab === 1 && root.controller ? root.controller.typedPreview(typeText.text, fontBox.currentText, root.ink) : ""
            }
        }
        FillInkRow { color: root.ink; onColorChanged: root.ink = color }
    }

    // ---- image ----
    ColumnLayout {
        visible: root.tab === 2
        Layout.fillWidth: true
        spacing: Theme.s2
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.s2
            FTextField {
                objectName: "sig-image-path"
                Layout.fillWidth: true
                placeholderText: qsTr("PNG or JPG file")
                Accessible.name: qsTr("Image file")
                text: root.controller ? root.controller.imagePath : ""
                onTextEdited: root.controller.imagePath = text
            }
            FButton { objectName: "sig-image-browse"; text: qsTr("Choose image\u2026"); iconName: "image"; outlined: true; onClicked: root.controller.pickImage() }
        }
        FField {
            label: qsTr("Background removal (lighter pixels become transparent)")
            FSlider {
                objectName: "sig-threshold"
                Layout.fillWidth: true
                from: 0; to: 255; stepSize: 1
                value: root.controller ? root.controller.threshold : 0
                onMoved: root.controller.threshold = Math.round(value)
                Accessible.name: qsTr("Background removal threshold")
            }
        }
        FCheckBox { objectName: "sig-crop"; text: qsTr("Crop to content"); checked: root.controller ? root.controller.crop : true; onToggled: root.controller.crop = checked }
        Rectangle {
            Layout.fillWidth: true; Layout.preferredHeight: 130
            radius: Theme.radiusSmall; color: "#ffffff"; border.width: 1; border.color: Theme.borderStrong
            Image {
                objectName: "sig-image-preview"
                anchors.fill: parent; anchors.margins: 8
                fillMode: Image.PreserveAspectFit
                source: root.controller ? root.controller.imagePreview : ""
            }
        }
    }

    // ---- name ----
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.s3
        FField {
            label: qsTr("Name")
            FTextField { id: nameField; objectName: "sig-name"; Layout.fillWidth: true; text: root.defaultName; Accessible.name: qsTr("Name") }
        }
        FCheckBox { id: defaultBox; objectName: "sig-default"; Layout.alignment: Qt.AlignBottom; text: qsTr("Use as default") }
    }
}

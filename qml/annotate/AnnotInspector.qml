import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Tool options of the active tool, or the properties of the selected annotation(s).
FPanel {
    id: root
    objectName: "annot-inspector"
    readonly property var c: controller
    readonly property bool ready: c !== null && c !== undefined

    Text {
        objectName: "annot-inspector-title"
        Layout.fillWidth: true
        text: root.ready ? root.c.title : ""
        color: Theme.text; font.pixelSize: Theme.fontSize; font.weight: Font.DemiBold
        elide: Text.ElideRight
    }

    FSection {
        title: qsTr("Colour")
        visible: root.ready && root.c.showColour
        Flow {
            Layout.fillWidth: true
            spacing: 0
            Repeater {
                model: root.ready ? root.c.palette : []
                delegate: AnnotSwatch {
                    required property var modelData
                    objectName: "annot-swatch"
                    swatch: modelData
                    current: root.ready && Qt.colorEqual(root.c.colour, modelData)
                    text: qsTr("Colour %1").arg(modelData.toString())
                    onClicked: root.c.setColour(modelData)
                }
            }
            AnnotSwatch {
                objectName: "annot-swatch-custom"
                swatch: root.ready ? root.c.colour : "transparent"
                current: root.ready && !root.c.palette.some(function (p) { return Qt.colorEqual(p, root.c.colour) })
                text: qsTr("Custom colour…")
                onClicked: root.c.chooseColour()
                Icon { anchors.centerIn: parent; name: "palette"; size: 12; color: Theme.accentText; opacity: 0.9; visible: parent.hovered }
            }
        }
    }

    FSection {
        title: qsTr("Fill")
        visible: root.ready && root.c.showFill
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.s3
            FCheckBox {
                objectName: "annot-fill-on"
                text: qsTr("Fill")
                checked: root.ready && root.c.fillOn
                onToggled: root.c.setFillOn(checked)
            }
            AnnotSwatch {
                objectName: "annot-fill-colour"
                enabled: root.ready && root.c.fillOn
                swatch: root.ready ? root.c.fill : "transparent"
                diameter: 22
                text: qsTr("Fill colour…")
                onClicked: root.c.chooseFill()
            }
            Item { Layout.fillWidth: true }
        }
    }

    FSection {
        title: qsTr("Stroke")
        visible: root.ready && (root.c.showWidth || root.c.showDash)
        FField {
            label: qsTr("Width")
            visible: root.ready && root.c.showWidth
            RowLayout {
                Layout.fillWidth: true
                spacing: Theme.s2
                FSpinBox {
                    id: widthBox
                    objectName: "annot-width"
                    // quarter points: 1 = 0.25 pt
                    from: 1; to: 240; stepSize: 2
                    value: root.ready ? Math.round(root.c.width * 4) : 8
                    validator: DoubleValidator { bottom: 0.25; top: 60; decimals: 2; notation: DoubleValidator.StandardNotation }
                    textFromValue: function (v) { return String(parseFloat((v / 4).toFixed(2))) }
                    valueFromText: function (t) { return Math.round(parseFloat(t.replace(",", ".")) * 4) }
                    onValueModified: root.c.setWidth(value / 4)
                    Layout.preferredWidth: 130
                }
                Text { text: qsTr("pt"); color: Theme.textMuted; font.pixelSize: Theme.fontSize }
            }
        }
        FField {
            label: qsTr("Line style")
            visible: root.ready && root.c.showDash
            FComboBox {
                objectName: "annot-dash"
                Layout.fillWidth: true
                model: [qsTr("Solid"), qsTr("Dashed"), qsTr("Dotted")]
                currentIndex: root.ready ? root.c.dash : 0
                onActivated: (i) => root.c.setDash(i)
            }
        }
    }

    FSection {
        title: qsTr("Opacity")
        visible: root.ready && root.c.showOpacity
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.s2
            FSlider {
                id: opacity
                objectName: "annot-opacity"
                Layout.fillWidth: true
                from: 5; to: 100; stepSize: 1
                value: root.ready ? root.c.opacityPct : 100
                onMoved: root.c.setOpacityPct(Math.round(value))
            }
            Text { text: Math.round(opacity.value) + "%"; color: Theme.textMuted; font.pixelSize: Theme.fontSize; Layout.preferredWidth: 38; horizontalAlignment: Text.AlignRight }
        }
    }

    FSection {
        title: qsTr("Text")
        visible: root.ready && root.c.showFont
        FComboBox {
            objectName: "annot-family"
            Layout.fillWidth: true
            model: root.ready ? root.c.families : []
            currentIndex: root.ready ? Math.max(0, root.c.families.indexOf(root.c.family)) : 0
            onActivated: (i) => root.c.setFamily(root.c.families[i])
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.s2
            FSpinBox {
                objectName: "annot-fontsize"
                from: 4; to: 200
                value: root.ready ? Math.round(root.c.fontSize) : 14
                onValueModified: root.c.setFontSize(value)
                Layout.preferredWidth: 120
            }
            Text { text: qsTr("pt"); color: Theme.textMuted; font.pixelSize: Theme.fontSize }
            Item { Layout.fillWidth: true }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 2
            FButton { objectName: "annot-bold"; iconName: "bold"; text: qsTr("Bold"); showText: false; checkable: true; checked: root.ready && root.c.bold; onClicked: root.c.setBold(checked) }
            FButton { objectName: "annot-italic"; iconName: "italic"; text: qsTr("Italic"); showText: false; checkable: true; checked: root.ready && root.c.italic; onClicked: root.c.setItalic(checked) }
            Item { width: Theme.s2 }
            Repeater {
                model: [{ i: "align-left", t: qsTr("Align left") }, { i: "align-center", t: qsTr("Align centre") }, { i: "align-right", t: qsTr("Align right") }]
                delegate: FButton {
                    required property var modelData
                    required property int index
                    objectName: "annot-align-" + index
                    iconName: modelData.i; text: modelData.t; showText: false
                    checkable: true; checked: root.ready && root.c.align === index
                    onClicked: root.c.setAlign(index)
                }
            }
            Item { Layout.fillWidth: true }
        }
        FCheckBox { objectName: "annot-border"; text: qsTr("Border"); checked: root.ready && root.c.border; onToggled: root.c.setBorder(checked) }
    }

    FSection {
        title: qsTr("Link target")
        visible: root.ready && root.c.showLink
        FComboBox {
            id: linkKind
            objectName: "annot-link-kind"
            Layout.fillWidth: true
            model: [qsTr("Web address"), qsTr("Page in this document")]
            currentIndex: root.ready ? root.c.linkKind : 0
            onActivated: root.c.setLink(currentIndex, uriField.text, pageBox.value)
        }
        FTextField {
            id: uriField
            objectName: "annot-link-uri"
            Layout.fillWidth: true
            visible: linkKind.currentIndex === 0
            placeholderText: "https://"
            text: root.ready ? root.c.uri : ""
            onEditingFinished: root.c.setLink(0, text, pageBox.value)
        }
        FSpinBox {
            id: pageBox
            objectName: "annot-link-page"
            visible: linkKind.currentIndex === 1
            from: 1; to: root.ready ? root.c.pageCount : 1
            value: root.ready ? root.c.destPage : 1
            onValueModified: root.c.setLink(1, uriField.text, value)
        }
    }

    FSection {
        title: qsTr("Comment")
        visible: root.ready && root.c.showText
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 104
            radius: Theme.radiusSmall
            color: ta.activeFocus ? Theme.surface : Theme.surfaceAlt
            border.width: 1; border.color: ta.activeFocus ? Theme.accent : Theme.border
            ScrollView {
                anchors.fill: parent; anchors.margins: 2
                TextArea {
                    id: ta
                    objectName: "annot-inspector-text"
                    wrapMode: TextEdit.Wrap
                    color: Theme.text; font.pixelSize: Theme.fontSize
                    placeholderText: qsTr("Add a comment…")
                    placeholderTextColor: Theme.textMuted
                    selectByMouse: true
                    background: null
                    onTextChanged: if (activeFocus && root.ready) root.c.setText(text)
                    Binding { target: ta; property: "text"; value: root.ready ? root.c.text : ""; when: !ta.activeFocus }
                }
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        visible: root.ready && root.c.hasSelection
        spacing: Theme.s2
        FButton { objectName: "annot-duplicate"; text: qsTr("Duplicate"); iconName: "copy"; outlined: true; Layout.fillWidth: true; onClicked: root.c.duplicateSelected() }
        FButton { objectName: "annot-delete"; text: qsTr("Delete"); iconName: "trash-2"; outlined: true; danger: true; Layout.fillWidth: true; onClicked: root.c.deleteSelected() }
    }

    Text {
        Layout.fillWidth: true
        visible: root.ready && root.c.info !== ""
        text: root.ready ? root.c.info : ""
        wrapMode: Text.Wrap
        color: Theme.textMuted; font.pixelSize: Theme.fontSmall
    }
}

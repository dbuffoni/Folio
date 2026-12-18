import QtQuick
import QtQuick.Layouts
import Folio.Ui

// Ink / stamp colour: a few swatches and a hex field.
RowLayout {
    id: root
    property string color: "#000000"
    property var swatches: [{ n: "black", c: "#111111", t: qsTr("Black") }, { n: "blue", c: "#0028a0", t: qsTr("Blue") },
                            { n: "red", c: "#be1e1e", t: qsTr("Red") }, { n: "green", c: "#147828", t: qsTr("Green") }]
    property string prefix: "sig-ink-"
    spacing: Theme.s2
    Repeater {
        model: root.swatches
        delegate: Rectangle {
            required property var modelData
            objectName: root.prefix + modelData.n
            width: 28; height: 28; radius: 14
            color: modelData.c
            border.width: root.color.toLowerCase() === modelData.c ? 3 : 1
            border.color: root.color.toLowerCase() === modelData.c ? Theme.accent : Theme.borderStrong
            Accessible.name: modelData.t; Accessible.role: Accessible.Button
            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.color = modelData.c }
        }
    }
    FTextField {
        objectName: root.prefix + "hex"
        Layout.preferredWidth: 96
        text: root.color
        placeholderText: "#rrggbb"
        Accessible.name: qsTr("Custom colour")
        invalid: !/^#[0-9a-fA-F]{6}$/.test(text)
        onTextEdited: if (/^#[0-9a-fA-F]{6}$/.test(text)) root.color = text.toLowerCase()
    }
}

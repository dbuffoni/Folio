import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

// Document properties (FR-VIEW-11): General and Fonts. The controller scans sizes and fonts in a worker thread.
FDialog {
    id: root
    title: qsTr("Document properties")
    acceptText: qsTr("Close")
    showReject: false
    dialogWidth: 560
    property int tab: 0
    readonly property real bodyHeight: Math.max(240, Math.min(440, (parent ? parent.height : 600) - 220))

    RowLayout {
        spacing: 2
        Repeater {
            model: [qsTr("General"), qsTr("Fonts")]
            delegate: FButton {
                required property int index
                required property string modelData
                objectName: "props-tab-" + index
                text: modelData; checkable: true; checked: root.tab === index
                onClicked: root.tab = index
            }
        }
        Item { Layout.fillWidth: true }
        BusyIndicator { visible: root.controller && !root.controller.ready; running: visible; implicitWidth: 22; implicitHeight: 22 }
    }
    Rectangle { Layout.fillWidth: true; height: 1; color: Theme.border }

    // General
    ListView {
        id: general
        objectName: "props-general"
        visible: root.tab === 0
        Layout.fillWidth: true; Layout.preferredHeight: root.bodyHeight
        clip: true; spacing: 0
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: FScrollBar { }
        model: root.controller ? root.controller.rows : []
        delegate: Item {
            required property var modelData
            width: general.width - 12
            height: Math.max(28, valueText.implicitHeight + 10)
            Text {
                x: 0; y: 5; width: 132
                text: modelData.label; color: Theme.textMuted; font.pixelSize: Theme.fontSize
                elide: Text.ElideRight
            }
            TextEdit {
                id: valueText
                objectName: "prop-" + modelData.key
                x: 144; y: 5; width: parent.width - 144
                text: modelData.value
                readOnly: true; selectByMouse: true
                wrapMode: TextEdit.Wrap
                color: Theme.text; font.pixelSize: Theme.fontSize
                selectionColor: Theme.accentSoft; selectedTextColor: Theme.text
            }
        }
    }
    // Fonts
    ColumnLayout {
        visible: root.tab === 1
        Layout.fillWidth: true; Layout.preferredHeight: root.bodyHeight
        spacing: 0
        RowLayout {
            Layout.fillWidth: true; Layout.bottomMargin: Theme.s1
            Text { Layout.fillWidth: true; text: qsTr("Font"); color: Theme.textMuted; font.pixelSize: Theme.fontSmall; font.weight: Font.DemiBold }
            Text { Layout.preferredWidth: 120; text: qsTr("Type"); color: Theme.textMuted; font.pixelSize: Theme.fontSmall; font.weight: Font.DemiBold }
            Text { Layout.preferredWidth: 100; text: qsTr("Embedded"); color: Theme.textMuted; font.pixelSize: Theme.fontSmall; font.weight: Font.DemiBold }
        }
        ListView {
            id: fonts
            objectName: "props-fonts"
            Layout.fillWidth: true; Layout.fillHeight: true
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: FScrollBar { }
            model: root.controller ? root.controller.fonts : []
            delegate: Rectangle {
                required property int index
                required property var modelData
                width: fonts.width - 12; height: 28
                color: index % 2 ? "transparent" : Theme.surfaceAlt
                radius: 4
                RowLayout {
                    anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 6
                    Text { Layout.fillWidth: true; text: modelData.name; elide: Text.ElideRight; color: Theme.text; font.pixelSize: Theme.fontSize }
                    Text { Layout.preferredWidth: 120; text: modelData.type; elide: Text.ElideRight; color: Theme.text; font.pixelSize: Theme.fontSize }
                    Text { Layout.preferredWidth: 100; text: modelData.embedded; elide: Text.ElideRight; color: Theme.text; font.pixelSize: Theme.fontSize }
                }
            }
            FEmpty {
                visible: root.controller && root.controller.ready && fonts.count === 0
                anchors.centerIn: parent; width: parent.width - 2 * Theme.s4
                icon: "file-text"; text: qsTr("This document uses no fonts.")
            }
        }
    }
}

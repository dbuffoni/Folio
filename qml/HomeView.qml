import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Folio.Ui

Rectangle {
    id: root
    color: Theme.bg
    property string filter: ""
    readonly property real pad: width < 760 ? Theme.s4 : Theme.s6
    readonly property var recentFiltered: {
        var out = [], f = filter.toLowerCase()
        var r = shell.recent
        for (var i = 0; i < r.length; ++i) if (f === "" || r[i].name.toLowerCase().indexOf(f) >= 0 || r[i].dir.toLowerCase().indexOf(f) >= 0) out.push(r[i])
        return out
    }

    Flickable {
        id: flick
        anchors.fill: parent
        contentWidth: width
        contentHeight: col.implicitHeight + 2 * root.pad
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: FScrollBar { }

        ColumnLayout {
            id: col
            x: Math.max(root.pad, (flick.width - width) / 2)
            y: root.pad
            width: Math.min(980, flick.width - 2 * root.pad)
            spacing: Theme.s5

            RowLayout {
                spacing: Theme.s3
                Image { source: ThemeState.dark ? "qrc:/logo-dark.svg" : "qrc:/logo.svg"; sourceSize: Qt.size(88, 88); Layout.preferredWidth: 44; Layout.preferredHeight: 44; fillMode: Image.PreserveAspectFit }
                ColumnLayout {
                    spacing: 2
                    Text { text: qsTr("Folio"); font.pixelSize: Theme.fontHero; font.weight: Font.DemiBold; color: Theme.text }
                    Text { text: qsTr("Everyday PDF work, on your device."); font.pixelSize: Theme.fontLarge; color: Theme.textMuted }
                }
                Item { Layout.fillWidth: true }
                FButton { text: qsTr("Open PDF…"); iconName: "folder-open"; primary: true; objectName: "home-open"; onClicked: shell.triggerCommand("file.open"); Layout.alignment: Qt.AlignVCenter }
            }

            // task tiles
            Flow {
                id: tilesFlow
                Layout.fillWidth: true
                spacing: Theme.s3
                readonly property int maxCols: Math.max(2, Math.min(5, Math.floor((width + spacing) / 176)))
                readonly property int n: Math.max(1, shell.tiles.length)
                readonly property int cols: Math.min(maxCols, Math.ceil(n / Math.ceil(n / maxCols)))
                readonly property real tileW: (width - (cols - 1) * spacing) / cols
                Repeater {
                    model: shell.tiles
                    delegate: AbstractButton {
                        required property var modelData
                        objectName: "tile-" + modelData.id
                        width: tilesFlow.tileW; height: 84
                        hoverEnabled: true
                        text: modelData.title.replace(/&&/g, "&").replace(/&/g, "")
                        Accessible.name: text
                        onClicked: shell.runTile(modelData.id)
                        background: Rectangle {
                            radius: Theme.radius + 2
                            color: parent.down ? Theme.pressed : Theme.surface
                            border.width: 1
                            border.color: parent.hovered ? Theme.accent : Theme.border
                        }
                        contentItem: Column {
                            anchors.fill: parent; anchors.margins: Theme.s3
                            spacing: Theme.s2
                            Rectangle { width: 30; height: 30; radius: 8; color: Theme.accentSoft
                                Icon { anchors.centerIn: parent; name: modelData.icon; color: Theme.accent; size: 17 } }
                            Text { text: modelData.title.replace(/&&/g, "\u0001").replace(/&/g, "").replace(/\u0001/g, "&"); color: Theme.text; font.pixelSize: Theme.fontSize; font.weight: Font.Medium; elide: Text.ElideRight; width: parent.width }
                        }
                    }
                }
            }

            // recent files
            RowLayout {
                Layout.fillWidth: true
                Text { text: qsTr("Recent files"); font.pixelSize: Theme.fontLarge; font.weight: Font.DemiBold; color: Theme.text }
                Item { Layout.fillWidth: true }
                TextField {
                    id: search
                    objectName: "home-filter"
                    Layout.preferredWidth: 240; Layout.preferredHeight: 32
                    placeholderText: qsTr("Filter recent files")
                    color: Theme.text; placeholderTextColor: Theme.textMuted
                    font.pixelSize: Theme.fontSize
                    leftPadding: 32
                    onTextChanged: root.filter = text
                    background: Rectangle { radius: Theme.radiusSmall; color: Theme.surface; border.width: 1; border.color: search.activeFocus ? Theme.accent : Theme.border
                        Icon { x: 9; anchors.verticalCenter: parent.verticalCenter; name: "search"; size: 15; color: Theme.textMuted } }
                }
                FButton { text: qsTr("Clear list"); showText: true; visible: shell.recent.length > 0; onClicked: shell.clearRecent() }
            }
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: list.count > 0 ? list.contentHeight : 120
                radius: Theme.radius + 2
                color: Theme.surface; border.width: 1; border.color: Theme.border
                clip: true
                ListView {
                    id: list
                    objectName: "recent-list"
                    anchors.fill: parent
                    interactive: false
                    height: contentHeight
                    model: root.recentFiltered
                    delegate: AbstractButton {
                        required property var modelData
                        required property int index
                        width: list.width; height: 56
                        hoverEnabled: true
                        onClicked: shell.openRecent(modelData.path)
                        Accessible.name: modelData.name
                        background: Rectangle { color: parent.hovered ? Theme.hover : "transparent"
                            Rectangle { visible: index > 0; width: parent.width - 2 * Theme.s4; x: Theme.s4; height: 1; color: Theme.border } }
                        contentItem: RowLayout {
                            anchors.fill: parent; anchors.leftMargin: Theme.s4; anchors.rightMargin: Theme.s3; spacing: Theme.s3
                            Rectangle { width: 36; height: 46; radius: 5; color: Theme.surfaceAlt; Layout.alignment: Qt.AlignVCenter; clip: true
                                Icon { anchors.centerIn: parent; visible: thumb.status !== Image.Ready; name: "file-text"; color: modelData.exists ? Theme.accent : Theme.textDisabled; size: 17 }
                                Image { id: thumb; anchors.fill: parent; anchors.margins: 1; fillMode: Image.PreserveAspectCrop; asynchronous: true; cache: false
                                    source: modelData.exists ? "image://recentthumb" + modelData.path : "" }
                                Rectangle { anchors.fill: parent; radius: 5; color: "transparent"; border.width: 1; border.color: Theme.borderStrong } }
                            ColumnLayout { Layout.fillWidth: true; spacing: 1
                                Text { text: modelData.name; color: modelData.exists ? Theme.text : Theme.textDisabled; font.pixelSize: Theme.fontSize; font.weight: Font.Medium; elide: Text.ElideMiddle; Layout.fillWidth: true }
                                Text { text: modelData.dir; color: Theme.textMuted; font.pixelSize: Theme.fontSmall; elide: Text.ElideMiddle; Layout.fillWidth: true } }
                            FButton { iconName: "x"; iconSize: 14; implicitWidth: 28; implicitHeight: 28; text: qsTr("Remove from recent files"); showText: false; tip: qsTr("Remove from recent files"); onClicked: shell.removeRecent(modelData.path) }
                        }
                    }
                    Column {
                        anchors.centerIn: parent; spacing: Theme.s2; visible: list.count === 0
                        Icon { anchors.horizontalCenter: parent.horizontalCenter; name: "file-search"; size: 30; color: Theme.textDisabled; strokeWidth: 1.5 }
                        Text { anchors.horizontalCenter: parent.horizontalCenter; text: root.filter !== "" ? qsTr("No recent file matches “%1”").arg(root.filter) : qsTr("No recent files yet"); color: Theme.textMuted; font.pixelSize: Theme.fontSize }
                        Text { anchors.horizontalCenter: parent.horizontalCenter; text: qsTr("Open a PDF or drop one anywhere in this window."); color: Theme.textDisabled; font.pixelSize: Theme.fontSmall; visible: root.filter === "" }
                    }
                }
            }
        }
    }
}

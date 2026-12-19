import QtQuick
import QtQuick.Controls
import Folio.Ui

// App menu (top left), document tabs: Home, one tab per open PDF, "+", and the command palette (right).
Rectangle {
    id: root
    signal menuRequested(Item anchor)
    signal paletteRequested()
    property alias menuButton: menuBtn
    property bool menuOpen: false
    implicitHeight: Theme.tabBarHeight
    color: Theme.bg

    Row {
        id: tabs
        x: menuBtn.x + menuBtn.width + Theme.s3
        height: parent.height
        spacing: 2
        TabItem {
            iconName: "house"; title: qsTr("Home"); closable: false
            current: shell.currentIndex === 0
            onClicked: shell.currentIndex = 0
        }
        Repeater {
            model: shell.tabs
            delegate: TabItem {
                required property var modelData
                required property int index
                iconName: "file-text"; title: modelData.title; dirty: modelData.dirty; locked: modelData.locked; signedDoc: modelData.signed; tip: modelData.locked ? modelData.path + "\n" + modelData.lockText : modelData.path
                maxWidth: Math.max(110, Math.min(220, (root.width - 370) / Math.max(1, shell.tabs.length)))
                current: shell.currentIndex === index + 1
                onClicked: shell.currentIndex = index + 1
                onCloseRequested: shell.closeTab(index + 1)
            }
        }
        FButton {
            anchors.verticalCenter: parent.verticalCenter
            iconName: "plus"; tip: qsTr("Open a PDF (Ctrl+O)"); objectName: "new-tab"
            onClicked: shell.triggerCommand("file.open")
        }
    }
    Row {
        anchors.right: parent.right; anchors.rightMargin: Theme.s3
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2
        FButton { iconName: "search"; text: qsTr("Commands"); showText: false; tip: qsTr("Command palette (Ctrl+K)"); objectName: "palette-button"; onClicked: root.paletteRequested() }
    }
    FButton {
        id: menuBtn
        x: Theme.s3; anchors.verticalCenter: parent.verticalCenter
        iconName: "menu"; text: qsTr("Menu"); showText: false; tip: qsTr("Menu (F10)"); tipEnabled: !menuOpen; objectName: "app-menu-button"
        onClicked: root.menuRequested(menuBtn)
    }
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border; visible: false }
}
